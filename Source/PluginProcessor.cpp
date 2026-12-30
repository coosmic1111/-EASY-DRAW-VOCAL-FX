#include "PluginProcessor.h"
#include "PluginEditor.h"

static constexpr int ringSize = 1 << 17, captureSeconds = 300, workSize = 4096;

juce::AudioProcessorValueTreeState::ParameterLayout EasyDrawProcessor::layout()
{
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<F> (juce::ParameterID { "mix", 1 }, "Dry/Wet", 0.0f, 100.0f, 100.0f));
    l.add (std::make_unique<F> (juce::ParameterID { "gain", 1 }, "Salida (dB)", -24.0f, 12.0f, 0.0f));
    l.add (std::make_unique<B> (juce::ParameterID { "compare", 1 }, "Escuchar original", false));
    l.add (std::make_unique<B> (juce::ParameterID { "live", 1 }, "En vivo", false));
    l.add (std::make_unique<F> (juce::ParameterID { "bpm", 1 }, "Tempo (sin DAW)", 40.0f, 240.0f, 120.0f));
    for (int f = 0; f < kNumFx; ++f)
    {
        const juce::String id (fxInfo ((FxType) f).id), name (fxInfo ((FxType) f).name);
        l.add (std::make_unique<B> (juce::ParameterID { id + "_on", 1 }, name + " ON", true));
        l.add (std::make_unique<F> (juce::ParameterID { id + "_mix", 1 }, name + " cantidad", 0.0f, 100.0f, 100.0f));
    }
    return l;
}

EasyDrawProcessor::EasyDrawProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "PARAMS", layout())
{
    mixParam = params.getRawParameterValue ("mix");       gainParam = params.getRawParameterValue ("gain");
    compareParam = params.getRawParameterValue ("compare"); liveParam = params.getRawParameterValue ("live");
    bpmParam = params.getRawParameterValue ("bpm");
    for (int f = 0; f < kNumFx; ++f)
    {
        const juce::String id (fxInfo ((FxType) f).id);
        onParams[(size_t) f] = params.getRawParameterValue (id + "_on");
        fxMixParams[(size_t) f] = params.getRawParameterValue (id + "_mix");
    }
    // Dentro de un DAW arranca procesando la pista; la aplicacion independiente arranca en modo archivo.
    if (wrapperType == wrapperType_VST3 || wrapperType == wrapperType_AudioUnit)
        params.getParameter ("live")->setValueNotifyingHost (1.0f);
    work.setSize (2, workSize);
    dryRing.setSize (2, ringSize);
    dryRing.clear();
    engine.prepare (rate);
    rebuild();
    startTimerHz (5);
}
EasyDrawProcessor::~EasyDrawProcessor() { stopTimer(); }

bool EasyDrawProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
    const bool ok = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return ok && (in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo()));
}

void EasyDrawProcessor::prepareToPlay (double sampleRate, int)
{
    const juce::ScopedLock sl (modelLock);
    preview.stop();
    if (! juce::approximatelyEqual (sampleRate, rate) || engine.getSampleRate() != sampleRate)
    {
        rate = sampleRate;
        engine.prepare (rate);
        capture.reset();
        captureLength = 0;
        resampleSource();
    }
    dryRing.clear(); ringPos = 0; expected = -1; filePos = 0;
    mixSmooth = mixParam->load() * 0.01f;
    gainSmooth = juce::Decibels::decibelsToGain (gainParam->load());
    rebuild();
}

void EasyDrawProcessor::resampleSource()
{
    if (original.getNumSamples() == 0) { source.reset(); return; }
    const double ratio = originalRate / rate;
    const int n = (int) std::floor (original.getNumSamples() / ratio);
    auto out = std::make_shared<juce::AudioBuffer<float>> (2, n);
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto* in = original.getReadPointer (juce::jmin (ch, original.getNumChannels() - 1));
        if (juce::approximatelyEqual (ratio, 1.0)) out->copyFrom (ch, 0, in, n);
        else
        {
            juce::WindowedSincInterpolator interp;
            std::vector<float> padded (in, in + original.getNumSamples());
            padded.resize (padded.size() + 512, 0.0f);
            const int lat = juce::roundToInt (interp.getBaseLatency() / ratio);
            std::vector<float> tmp ((size_t) (n + lat));
            interp.process (ratio, padded.data(), tmp.data(), n + lat);
            out->copyFrom (ch, 0, tmp.data() + lat, n);
        }
    }
    source = out;
    ++sourceVersion;
}

void EasyDrawProcessor::setSource (const juce::AudioBuffer<float>& b, double sr, const juce::String& name)
{
    const juce::ScopedLock sl (modelLock);
    preview.stop(); preview.position = 0; preview.clearRange(); cursor = 0;
    original.makeCopyOf (b);
    originalRate = sr;
    sourceName = name;
    resampleSource();
    rebuild();
}

bool EasyDrawProcessor::loadFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    errorText = {};
    if (r == nullptr || r->lengthInSamples < 2) { errorText = "No se pudo leer " + f.getFileName(); return false; }
    if ((double) r->lengthInSamples / r->sampleRate > 600.0) { errorText = "Maximo 10 minutos de audio"; return false; }
    juce::AudioBuffer<float> b ((int) juce::jmin (2u, r->numChannels), (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    sourceFile = f;
    setSource (b, r->sampleRate, f.getFileName());
    return true;
}

std::shared_ptr<const juce::AudioBuffer<float>> EasyDrawProcessor::getDisplayBuffer() const
{
    if (isLive()) return capture;
    return source;
}
double EasyDrawProcessor::getSourceSeconds() const { return source != nullptr ? source->getNumSamples() / rate : 0.0; }
double EasyDrawProcessor::getDisplaySeconds() const
{
    return isLive() ? juce::jmax (8.0, (double) captureLength.load() / rate) : getSourceSeconds();
}

void EasyDrawProcessor::rebuild()
{
    const juce::ScopedLock sl (modelLock);
    if (isLive() && capture == nullptr)
    {
        capture = std::make_shared<juce::AudioBuffer<float>> (2, (int) (rate * captureSeconds));
        capture->clear();
    }
    builtBpm = getBpm(); builtCapture = captureWrites.load(); builtLive = isLive();
    auto snap = std::make_shared<Snapshot>();
    snap->source = source;
    snap->capture = capture;
    snap->plan = engine.build (model.getRegions(), isLive() ? capture.get() : source.get(), builtBpm,
                               isLive() ? 1000000 + builtCapture : sourceVersion);
    latency = snap->plan->latency;
    setLatencySamples (latency);
    {
        const juce::SpinLock::ScopedLockType l (swapLock);
        pending = snap;
    }
    retired.push_back (snap);
    // se liberan aqui (nunca en el hilo de audio) los planes que ya nadie usa
    retired.erase (std::remove_if (retired.begin(), retired.end(), [] (auto& p) { return p.use_count() == 1; }), retired.end());
}

void EasyDrawProcessor::timerCallback()
{
    const bool tempoChanged = std::abs (getBpm() - builtBpm) > 0.01;
    const bool captureChanged = isLive() && ! running.load() && captureWrites.load() != builtCapture;
    if (tempoChanged || captureChanged || builtLive != isLive()) rebuild();
}

FxGlobals EasyDrawProcessor::globals() const
{
    FxGlobals g;
    for (size_t f = 0; f < kNumFx; ++f) { g.on[f] = onParams[f]->load() > 0.5f; g.mix[f] = fxMixParams[f]->load() * 0.01f; }
    g.soloRegion = preview.soloRegion.load();
    return g;
}

void EasyDrawProcessor::processBlock (juce::AudioBuffer<float>& io, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    {
        const juce::SpinLock::ScopedTryLockType l (swapLock);
        if (l.isLocked() && pending != current) current = pending; // solo suma una referencia
    }
    const int total = io.getNumSamples(), channels = io.getNumChannels();
    if (current == nullptr || channels == 0) return;
    const auto& plan = *current->plan;

    bool hostPlaying = false; juce::int64 hostPos = -1; double bpm = 0;
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
        {
            if (auto b = p->getBpm()) bpm = *b;
            if (auto s = p->getTimeInSamples()) hostPos = *s;
            hostPlaying = p->getIsPlaying();
        }
    hostBpm = bpm;
    if (bpm <= 0) bpm = bpmParam->load();

    const bool live = isLive();
    const int seek = preview.seekCounter.load();
    if (seek != lastSeek)
    {
        lastSeek = seek;
        filePos = (juce::int64) (preview.position.load() * rate);
        engine.reset (plan);
        dryRing.clear();
    }

    const float mixTarget = compareParam->load() > 0.5f ? 0.0f : mixParam->load() * 0.01f;
    const float gainTarget = juce::Decibels::decibelsToGain (gainParam->load());
    const auto g = globals();
    const int lat = juce::jmin (plan.latency, ringSize - workSize - 1);

    for (int offset = 0; offset < total; offset += workSize)
    {
        const int n = juce::jmin (workSize, total - offset);
        float* w[2] { work.getWritePointer (0), work.getWritePointer (1) };
        const float* inL = io.getReadPointer (0, offset);
        const float* inR = io.getReadPointer (juce::jmin (1, juce::jmax (0, getTotalNumInputChannels() - 1)), offset);
        juce::FloatVectorOperations::copy (w[0], inL, n);
        juce::FloatVectorOperations::copy (w[1], inR, n);

        juce::int64 pos = -1;   // -1 = sin transporte: la entrada pasa sin efectos
        if (live)
        {
            if (hostPlaying && hostPos >= 0) pos = hostPos + offset;
            else if (hostPos < 0 && preview.playing.load()) pos = filePos;
            if (pos >= 0 && current->capture != nullptr)
            {
                auto& cap = *current->capture;
                const int count = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n, cap.getNumSamples() - pos);
                for (int ch = 0; ch < 2 && count > 0; ++ch) cap.copyFrom (ch, (int) pos, w[ch], count);
                if (count > 0) { captureLength = juce::jmax (captureLength.load(), pos + count); ++captureWrites; }
                filePos = pos + n;
                cursor = (double) juce::jmax ((juce::int64) 0, pos - lat) / rate;
            }
        }
        else if (preview.playing.load() && current->source != nullptr)
        {
            const auto& src = *current->source;
            const bool ranged = preview.rangeActive.load();
            const auto first = ranged ? (juce::int64) (preview.rangeStart.load() * rate) : 0;
            const auto last = ranged ? juce::jmin ((juce::int64) (preview.rangeEnd.load() * rate), (juce::int64) src.getNumSamples() + (juce::int64) (4 * rate))
                                     : (juce::int64) src.getNumSamples();
            if (filePos >= last + lat)
            {
                if (preview.loop.load()) filePos = first; // sin reinicio: las colas siguen
                else preview.playing = false;
            }
            if (preview.playing.load())
            {
                pos = filePos;
                work.clear (0, n);
                const int count = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n, juce::jmin (last, (juce::int64) src.getNumSamples()) - pos);
                for (int ch = 0; ch < 2 && count > 0; ++ch) work.copyFrom (ch, 0, src, ch, (int) pos, count);
                filePos += n;
                cursor = (double) juce::jlimit ((juce::int64) 0, last, pos - lat) / rate;
                preview.position = cursor.load();
            }
        }

        // senal seca retardada lo mismo que la procesada
        const int start = ringPos;
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch) dryRing.setSample (ch, (start + i) & (ringSize - 1), w[ch][i]);
        ringPos = (ringPos + n) & (ringSize - 1);

        const bool active = pos >= 0;
        if (active)
        {
            if (live && expected >= 0 && std::abs ((double) (pos - expected)) > 2) engine.reset (plan);
            engine.process (plan, w, n, pos, bpm, g);
            expected = pos + n;
        }
        else expected = -1;

        const float step = 1.0f / (float) (0.02 * rate);
        for (int i = 0; i < n; ++i)
        {
            mixSmooth += juce::jlimit (-step, step, mixTarget - mixSmooth);
            gainSmooth += (gainTarget - gainSmooth) * step;
            const int rd = (start + i - lat) & (ringSize - 1);
            float out[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float dry = dryRing.getSample (ch, rd);
                out[ch] = (active ? dry + (w[ch][i] - dry) * mixSmooth : dry) * gainSmooth;
            }
            if (channels == 1) io.setSample (0, offset + i, 0.5f * (out[0] + out[1]));
            else { io.setSample (0, offset + i, out[0]); io.setSample (1, offset + i, out[1]); }
        }
    }
    running = (live && hostPlaying) || preview.playing.load();
}

juce::AudioBuffer<float> EasyDrawProcessor::renderOffline()
{
    const juce::ScopedLock sl (modelLock);
    const auto src = getDisplayBuffer();
    if (src == nullptr) return {};
    const int length = isLive() ? (int) captureLength.load() : src->getNumSamples();
    EffectManager off;
    off.prepare (rate);
    const double bpm = getBpm();
    const auto plan = off.build (model.getRegions(), src.get(), bpm, 1);
    const int lat = plan->latency;
    double tail = 0;
    for (auto& r : model.getRegions())
    {
        double t = r.end;
        if (r.type == FxType::Throw) t += ThrowProcessor::delaySeconds (r.params.data(), bpm) * r.params[ThrowP::Repeats] + 0.2;
        tail = juce::jmax (tail, t - length / rate);
    }
    const int n = length + (int) (juce::jlimit (0.0, 20.0, tail) * rate);
    juce::AudioBuffer<float> wet (2, n + lat), out (2, n);
    wet.clear();
    for (int ch = 0; ch < 2; ++ch) wet.copyFrom (ch, 0, *src, ch, 0, length);
    float* w[2] { wet.getWritePointer (0), wet.getWritePointer (1) };
    auto g = globals(); g.soloRegion = -1;
    off.process (*plan, w, n + lat, 0, bpm, g);
    const float m = mixParam->load() * 0.01f, gain = juce::Decibels::decibelsToGain (gainParam->load());
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < n; ++i)
        {
            const float dry = i < length ? src->getSample (ch, i) : 0.0f;
            out.setSample (ch, i, (dry + (wet.getSample (ch, i + lat) - dry) * m) * gain);
        }
    return out;
}

bool EasyDrawProcessor::exportWav (const juce::File& f)
{
    if (f == sourceFile) { errorText = "Elige otro nombre: el original no se sobrescribe"; return false; }
    const auto b = renderOffline();
    if (b.getNumSamples() == 0) return false;
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = f.createOutputStream();
    if (stream == nullptr) return false;
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                   .withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

juce::ValueTree EasyDrawProcessor::createState()
{
    const juce::ScopedLock sl (modelLock);
    juce::ValueTree s ("EASYDRAW");
    s.setProperty ("file", sourceFile.getFullPathName(), nullptr);
    s.appendChild (params.copyState(), nullptr);
    s.appendChild (model.toTree(), nullptr);
    return s;
}

void EasyDrawProcessor::applyState (const juce::ValueTree& s)
{
    if (! s.hasType ("EASYDRAW")) return;
    const juce::ScopedLock sl (modelLock);
    const auto p = s.getChildWithName ("PARAMS");
    if (p.isValid()) params.replaceState (p.createCopy());
    const auto path = s["file"].toString();
    if (juce::File::isAbsolutePath (path) && juce::File (path) != sourceFile)
    {
        if (juce::File (path).existsAsFile()) loadFile (juce::File (path));
        else errorText = "Falta el audio: " + juce::File (path).getFileName();
    }
    model.fromTree (s.getChildWithName ("REGIONS"));
    rebuild();
}

void EasyDrawProcessor::getStateInformation (juce::MemoryBlock& d)
{
    if (auto xml = createState().createXml()) copyXmlToBinary (*xml, d);
}
void EasyDrawProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) applyState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* EasyDrawProcessor::createEditor() { return new EasyDrawEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EasyDrawProcessor(); }
