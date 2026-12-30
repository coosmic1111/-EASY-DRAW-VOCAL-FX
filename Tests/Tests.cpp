#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdlib>
#include <new>
#include <iostream>

// cuenta reservas de memoria mientras se ejecuta el hilo de audio
static thread_local bool counting = false;
static std::atomic<int> allocations { 0 };
void* operator new (std::size_t n) { if (counting) ++allocations; if (auto* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { if (counting && p) ++allocations; std::free (p); }
void operator delete (void* p, std::size_t) noexcept { operator delete (p); }

static int failures = 0, checks = 0;
static void check (bool ok, const juce::String& what)
{
    ++checks; if (! ok) ++failures;
    std::cout << (ok ? "  OK    " : "  FALLA ") << what << std::endl;
}

// "voz" sintetica: silabas con fundamental variable y tres formantes
static juce::AudioBuffer<float> voice (double sr, double seconds)
{
    juce::AudioBuffer<float> b (2, (int) (sr * seconds));
    juce::Random r (3);
    double ph = 0;
    const float formants[5][3] { {700,1200,2600}, {300,2200,3000}, {500,900,2400}, {350,800,2300}, {550,1800,2500} };
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / sr;
        const int syl = (int) (t / 0.42);
        const double u = std::fmod (t, 0.42) / 0.42;
        const double f0 = 165 + 30 * std::sin (syl * 2.1) + 3 * std::sin (t * 34);
        ph += f0 / sr;
        float s = 0;
        const auto& f = formants[syl % 5];
        for (int h = 1; h < 30; ++h)
        {
            const double hf = f0 * h;
            if (hf > sr * 0.45) break;
            double a = 0.02;
            for (int k = 0; k < 3; ++k) a += 1.0 / (1.0 + std::pow ((hf - f[k]) / 110.0, 2)) / (k + 1);
            s += (float) (a / std::sqrt ((double) h) * std::sin (2 * juce::MathConstants<double>::pi * ph * h));
        }
        const float env = (float) std::pow (std::sin (juce::MathConstants<double>::pi * juce::jlimit (0.0, 1.0, u * 1.12)), 0.6);
        const float v = 0.3f * s * env + (u < 0.05 ? 0.05f * (r.nextFloat() - 0.5f) : 0.0f);
        b.setSample (0, i, v); b.setSample (1, i, v);
    }
    return b;
}

static EffectRegion region (int id, FxType t, double a, double b)
{
    EffectRegion r; r.id = id; r.type = t; r.start = a; r.end = b; r.params = EffectRegion::defaults (t); return r;
}

static juce::AudioBuffer<float> run (const std::vector<EffectRegion>& rs, const juce::AudioBuffer<float>& in,
                                     double sr, int block, int* latency = nullptr)
{
    EffectManager m; m.prepare (sr);
    auto plan = m.build (rs, &in, 120, 1);
    juce::AudioBuffer<float> out; out.makeCopyOf (in);
    for (int pos = 0; pos < out.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, out.getNumSamples() - pos);
        float* io[2] { out.getWritePointer (0, pos), out.getWritePointer (1, pos) };
        counting = true; m.process (*plan, io, n, pos, 120, {}); counting = false;
    }
    if (latency) *latency = plan->latency;
    return out;
}

static float diff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double from, double to, double sr, int lag = 0)
{
    float d = 0;
    for (int i = (int) (from * sr); i < juce::jmin ((int) (to * sr), a.getNumSamples(), b.getNumSamples()); ++i)
        if (i - lag >= 0) for (int c = 0; c < 2; ++c) d = juce::jmax (d, std::abs (a.getSample (c, i) - b.getSample (c, i - lag)));
    return d;
}

static double goertzel (const juce::AudioBuffer<float>& b, double f, double sr, int from, int n)
{
    double s1 = 0, s2 = 0; const double k = 2 * std::cos (2 * juce::MathConstants<double>::pi * f / sr);
    for (int i = from; i < from + n; ++i) { const double s = b.getSample (0, i) + k * s1 - s2; s2 = s1; s1 = s; }
    return std::sqrt (std::abs (s1 * s1 + s2 * s2 - k * s1 * s2)) / n;
}

struct FakeHost : juce::AudioPlayHead
{
    juce::int64 pos = 0; double bpm = 100; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    { PositionInfo i; i.setBpm (bpm); i.setTimeInSamples (pos); i.setIsPlaying (playing); return i; }
};

static void pump (EasyDrawProcessor& p, juce::AudioBuffer<float>& out, int block)
{
    juce::MidiBuffer midi; juce::AudioBuffer<float> io (2, block);
    for (int pos = 0; pos < out.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, out.getNumSamples() - pos);
        io.setSize (2, n, false, false, true); io.clear();
        counting = true; p.processBlock (io, midi); counting = false;
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, io, c, 0, n);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000;
    const auto in = voice (sr, 8.0);

    std::cout << "Efectos (region 3.0 - 4.0 s)\n";
    for (int f = 0; f < kNumFx; ++f)
    {
        const auto type = (FxType) f; const juce::String name (fxInfo (type).name);
        int lat = 0;
        const auto out = run ({ region (1, type, 3.0, 4.0) }, in, sr, 512, &lat);
        const float inside = diff (out, in, 3.05, 3.95, sr, lat);
        check (inside > 0.02f, name + " modifica su region (dif " + juce::String (inside, 3) + ")");
        const double pre = type == FxType::Reverse ? 1.9 : 2.9;
        check (diff (out, in, 0.1, pre, sr, lat) < 1.0e-4f, name + " deja intacto lo anterior");
        const double after = type == FxType::Throw ? 6.7 : 4.2;
        check (diff (out, in, after, 7.9, sr, lat) < 1.0e-4f, name + " deja intacto lo posterior");

        // cada control cambia el sonido
        for (int i = 0; i < fxInfo (type).numParams; ++i)
        {
            const auto& spec = fxInfo (type).p[(size_t) i];
            auto a = region (1, type, 3.0, 4.0), b = a;
            if (type == FxType::Throw && i == ThrowP::Time) a.params[ThrowP::Division] = b.params[ThrowP::Division] = 0;
            a.params[(size_t) i] = spec.min; b.params[(size_t) i] = spec.max;
            const float d = diff (run ({ a }, in, sr, 512), run ({ b }, in, sr, 512), 1.0, 7.9, sr);
            check (d > 0.002f, name + " / " + spec.name + " afecta al audio (dif " + juce::String (d, 3) + ")");
        }
    }

    std::cout << "Detalles DSP\n";
    {
        const auto out = run ({ region (1, FxType::Reverse, 3.0, 4.0) }, in, sr, 256);
        check (diff (out, in, 2.0, 2.99, sr) > 0.01f, "Reverse crea cola que entra antes de la palabra");
        auto t = region (1, FxType::Throw, 1.0, 1.4);
        check (diff (run ({ t }, in, sr, 512), in, 1.5, 3.0, sr) > 0.02f, "Throw deja ecos despues de la region");

        juce::AudioBuffer<float> sine (2, (int) sr * 3);
        for (int i = 0; i < sine.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) sine.setSample (c, i, 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440 * i / sr));
        auto d = region (1, FxType::Demon, 0.0, 3.0);
        d.params[DemonP::Pitch] = -12; d.params[DemonP::Formant] = 0; d.params[DemonP::Distortion] = 0;
        d.params[DemonP::Saturation] = 0; d.params[DemonP::Resonance] = 0;
        int lat = 0; const auto o = run ({ d }, sine, sr, 512, &lat);
        const double low = goertzel (o, 220, sr, 48000, 48000), orig = goertzel (o, 440, sr, 48000, 48000);
        check (low > 5 * orig, "Demon -12 st: 440 Hz pasa a 220 Hz (" + juce::String (low, 3) + " vs " + juce::String (orig, 3) + ")");
        check (lat == 1024, "Demon informa su latencia (" + juce::String (lat) + ")");

        const auto two = run ({ region (1, FxType::Phone, 2.0, 3.0), region (2, FxType::Tape, 2.0, 3.0) }, in, sr, 512);
        const auto one = run ({ region (1, FxType::Phone, 2.0, 3.0) }, in, sr, 512);
        check (diff (two, one, 2.1, 2.9, sr) > 0.01f, "Se apilan varios efectos en la misma region");
    }

    std::cout << "Frecuencias y tamanos de bloque (7 efectos superpuestos)\n";
    for (double rate : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const auto src = voice (rate, 3.0);
        std::vector<EffectRegion> rs;
        for (int f = 0; f < kNumFx; ++f) rs.push_back (region (f + 1, (FxType) f, 0.5 + 0.1 * f, 2.0));
        for (int block : { 1, 17, 512, 8192 })
        {
            if (block == 1 && rate > 48000) continue;
            const auto o = run (rs, src, rate, block);
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < o.getNumSamples(); ++i) finite = finite && std::isfinite (o.getSample (c, i));
            const float peak = o.getMagnitude (0, o.getNumSamples());
            check (finite && peak < 8.0f, juce::String (rate) + " Hz, bloque " + juce::String (block) + ": estable (pico " + juce::String (peak, 2) + ")");
        }
    }
    check (allocations.load() == 0, "Sin reservas de memoria en el motor de audio (" + juce::String (allocations.load()) + ")");

    std::cout << "Plugin completo\n";
    allocations = 0;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("easydraw_test");
    dir.deleteRecursively(); dir.createDirectory();
    const auto wavFile = dir.getChildFile ("Voz_Muestra.wav");
    {
        std::unique_ptr<juce::OutputStream> s = wavFile.createOutputStream();
        auto w = juce::WavAudioFormat().createWriterFor (s, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
        const auto v = voice (44100, 8.0); w->writeFromAudioSampleBuffer (v, 0, v.getNumSamples());
    }
    const auto originalBytes = wavFile.getSize(); juce::MemoryBlock originalData; wavFile.loadFileAsData (originalData);
    {
        EasyDrawProcessor p;
        p.prepareToPlay (48000, 256);
        check (p.loadFile (wavFile), "Importa WAV");
        check (std::abs (p.getSourceSeconds() - 8.0) < 0.01, "Remuestrea 44.1 -> 48 kHz conservando la duracion");
        {
            const auto aif = dir.getChildFile ("v.aiff");
            std::unique_ptr<juce::OutputStream> s = aif.createOutputStream();
            juce::AiffAudioFormat fmt;
            auto w = fmt.createWriterFor (s, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (16));
            const auto v = voice (48000, 1.0); w->writeFromAudioSampleBuffer (v, 0, v.getNumSamples()); w.reset();
            EasyDrawProcessor q; check (q.loadFile (aif), "Importa AIFF mono");
        }
        p.presets.applyFactory (0);
        check (p.model.getRegions().size() == 7, "Preset 'Todo junto' crea 7 regiones");
        juce::AudioBuffer<float> out (2, 48000 * 8);
        p.preview.play (0); pump (p, out, 256);
        check (out.getRMSLevel (0, 0, out.getNumSamples()) > 0.02f, "Play produce audio");
        check (p.preview.playing || p.getCursorSeconds() > 7.9, "El cursor avanza");

        p.preview.playRange (2.0, 2.5, false);
        juce::AudioBuffer<float> sel (2, 48000); pump (p, sel, 256);
        check (sel.getMagnitude (30000, 18000) < 1.0e-6f && sel.getMagnitude (0, 20000) > 0.01f, "Oir seleccion suena solo el rango");
        p.preview.playRange (2.0, 2.5, true); pump (p, sel, 256);
        check (p.preview.playing && sel.getMagnitude (30000, 18000) > 0.01f, "Repetir vuelve a empezar");

        // alternar un efecto en marcha no produce saltos
        p.model.clear(); p.model.add (FxType::Phone, 0, 8); p.rebuild();
        p.preview.clearRange(); p.preview.loop = false; p.preview.play (0.5);
        juce::AudioBuffer<float> a (2, 4800), b (2, 4800); pump (p, a, 256);
        p.model.setEnabled (p.model.getRegions()[0].id, false); p.rebuild(); pump (p, b, 256);
        float jumpBefore = 0, jumpAfter = 0;
        for (int i = 1; i < 4800; ++i) { jumpBefore = juce::jmax (jumpBefore, std::abs (a.getSample (0, i) - a.getSample (0, i - 1)));
                                         jumpAfter = juce::jmax (jumpAfter, std::abs (b.getSample (0, i) - b.getSample (0, i - 1))); }
        jumpAfter = juce::jmax (jumpAfter, std::abs (b.getSample (0, 0) - a.getSample (0, 4799)));
        check (jumpAfter < juce::jmax (0.15f, jumpBefore * 2), "Desactivar en marcha sin clic (" + juce::String (jumpAfter, 3) + ")");
        check (allocations.load() == 0, "processBlock no reserva memoria (" + juce::String (allocations.load()) + ")");

        p.model.clear();
        const int id = p.model.add (FxType::Demon, 1, 2);
        p.model.beginEdit(); const int second = p.model.split (id, 1.5);
        check (second > 0 && p.model.getRegions().size() == 2, "Cortar divide en dos");
        check (p.model.undo() && p.model.getRegions().size() == 1 && p.model.redo() && p.model.getRegions().size() == 2, "Deshacer y rehacer");
        p.model.setParam (second, DemonP::Pitch, -3);
        check (juce::approximatelyEqual (p.model.find (id)->params[DemonP::Pitch], -7.0f), "Cada region guarda sus propios parametros");

        p.params.getParameter ("mix")->setValueNotifyingHost (0.6f);
        juce::MemoryBlock state; p.getStateInformation (state);
        EasyDrawProcessor q; q.prepareToPlay (48000, 512); q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.model.toTree().isEquivalentTo (p.model.toTree()), "Estado del DAW: recupera regiones y parametros");
        check (q.sourceName == "Voz_Muestra.wav" && std::abs (q.params.getRawParameterValue ("mix")->load() - 60.0f) < 0.1f, "Estado: recupera audio y Dry/Wet");
        const auto preset = dir.getChildFile ("mio.easydraw");
        check (p.presets.save (preset), "Guarda preset");
        q.model.clear(); check (q.presets.load (preset) && q.model.getRegions().size() == 2, "Carga preset");
        const char junk[] = "basura"; q.setStateInformation (junk, 6);
        check (q.model.getRegions().size() == 2, "Ignora un estado corrupto");

        p.presets.applyFactory (0);
        const auto exported = dir.getChildFile ("salida.wav");
        check (p.exportWav (exported) && exported.getSize() > 1000000, "Exporta WAV procesado");
        check (! p.exportWav (wavFile), "Se niega a sobrescribir el original");
        juce::MemoryBlock nowData; wavFile.loadFileAsData (nowData);
        check (wavFile.getSize() == originalBytes && nowData == originalData, "El archivo original queda intacto");

        // en vivo, sin DAW: captura la entrada y la procesa
        p.params.getParameter ("live")->setValueNotifyingHost (1); p.rebuild();
        p.preview.play (0);
        juce::AudioBuffer<float> io (2, 48000); io.makeCopyOf (voice (48000, 1.0)); juce::MidiBuffer midi;
        p.processBlock (io, midi);
        check (p.getDisplayBuffer() != nullptr && p.getDisplayBuffer()->getMagnitude (0, 48000) > 0.05f, "EN VIVO captura la entrada");
        p.params.getParameter ("live")->setValueNotifyingHost (0); p.params.getParameter ("mix")->setValueNotifyingHost (1); p.rebuild();

        {
            std::cout << "Con transporte de DAW simulado\n";
            EasyDrawProcessor d; FakeHost host; d.setPlayHead (&host); d.prepareToPlay (48000, 256);
            d.params.getParameter ("live")->setValueNotifyingHost (1); d.rebuild();
            d.model.add (FxType::Reverse, 2.0, 2.5); d.rebuild();
            const auto take = voice (48000, 4.0);
            auto pass = [&] (int block)
            {
                juce::AudioBuffer<float> out (2, take.getNumSamples()); juce::MidiBuffer midi; host.pos = 0;
                while (host.pos < take.getNumSamples())
                {
                    const int n = (int) juce::jmin ((juce::int64) block, take.getNumSamples() - host.pos);
                    juce::AudioBuffer<float> io (2, n);
                    for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, take, c, (int) host.pos, n);
                    counting = true; d.processBlock (io, midi); counting = false;
                    for (int c = 0; c < 2; ++c) out.copyFrom (c, (int) host.pos, io, c, 0, n);
                    host.pos += n;
                }
                return out;
            };
            allocations = 0;
            pass (256);
            check (std::abs (d.getBpm() - 100) < 0.01, "Toma el tempo del DAW");
            host.playing = false; d.rebuild(); host.playing = true;
            const auto second = pass (10000);
            check (diff (second, take, 1.0, 1.99, 48000) > 0.01f, "EN VIVO: la reversa suena en la segunda pasada (bloques mayores que lo preparado)");
            check (diff (second, take, 0.0, 0.7, 48000) < 1.0e-4f, "EN VIVO: fuera de la region la senal pasa intacta");
            check (allocations.load() == 0, "EN VIVO: sin reservas en processBlock");

            juce::AudioProcessor::BusesLayout mono;
            mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono());
            EasyDrawProcessor m; check (m.setBusesLayout (mono), "Acepta bus mono");
            m.setPlayHead (&host); m.prepareToPlay (44100, 512); m.params.getParameter ("live")->setValueNotifyingHost (1);
            m.model.add (FxType::Phone, 0, 1); m.rebuild(); host.pos = 0;
            juce::AudioBuffer<float> one (1, 512); juce::MidiBuffer midi;
            one.copyFrom (0, 0, take, 0, 4000, 512); juce::AudioBuffer<float> ref; ref.makeCopyOf (one);
            m.processBlock (one, midi);
            check (std::abs (one.getRMSLevel (0, 0, 512) - ref.getRMSLevel (0, 0, 512)) > 1.0e-4f, "Procesa en mono");
        }

        // interfaz: eventos de raton reales sobre el editor
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto& canvas = static_cast<EasyDrawEditor*> (ed.get())->getCanvas();
        auto& w = canvas.wave;
        p.model.clear(); canvas.changed();
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        auto ev = [&] (juce::Point<float> at, juce::Point<float> downAt, bool dragged)
        {
            return juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, &w, &w,
                                     juce::Time::getCurrentTime(), downAt, juce::Time::getCurrentTime(), 1, dragged);
        };
        auto drag = [&] (float x0, float x1, float y)
        { w.mouseDown (ev ({ x0, y }, { x0, y }, false)); w.mouseDrag (ev ({ x1, y }, { x0, y }, true)); w.mouseUp (ev ({ x1, y }, { x0, y }, true)); };
        auto xOf = [&] (double t) { return 14.0f + (float) (t / 8.0) * (float) (w.getWidth() - 28); };
        auto reg = [&] { return p.model.getRegions().front(); };
        auto closeTo = [] (double a, double b) { return std::abs (a - b) < 0.05; };

        w.tool = Tool::Draw; drag (xOf (1), xOf (2), 180);
        check (p.model.getRegions().size() == 1 && closeTo (reg().start, 1) && closeTo (reg().end, 2), "Raton: dibujar crea una region");
        drag (xOf (2), xOf (2.5), 180);
        check (p.model.getRegions().size() == 1 && closeTo (reg().end, 2.5), "Raton: redimensionar desde el extremo");
        w.tool = Tool::Move; drag (xOf (1.7), xOf (3.7), 180);
        check (closeTo (reg().start, 3) && closeTo (reg().end, 4.5), "Raton: mover la region");
        w.tool = Tool::Cut; drag (xOf (3.75), xOf (3.75), 180);
        check (p.model.getRegions().size() == 2, "Raton: cortar");
        w.tool = Tool::Erase; drag (xOf (3.3), xOf (3.3), 180);
        check (p.model.getRegions().size() == 1, "Raton: borrar");
        w.tool = Tool::Select; p.model.selectedId = -1; drag (xOf (5), xOf (6), 180);
        check (p.model.hasRange() && closeTo (p.model.rangeStart, 5), "Raton: seleccionar un rango");
        canvas.selectFx (FxType::Phone);
        for (auto* c : canvas.getChildren())
            if (auto* btn = dynamic_cast<juce::Button*> (c)) if (btn->getButtonText().startsWith ("APLICAR")) btn->onClick();
        check (p.model.count (FxType::Phone) == 1, "Aplicar asigna el efecto elegido a la seleccion");

        // capturas de la interfaz
        if (argc > 1)
        {
            const juce::File shots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
            shots.createDirectory();
            auto snap = [&] (const juce::String& name)
            {
                const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1056.0f / (float) ed->getWidth());
                const auto f = shots.getChildFile (name); f.deleteFile();
                juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (img, s);
            };
            p.presets.applyFactory (0);
            const int rid = p.model.add (FxType::Reverse, 4.1, 4.7);
            p.model.selectedId = rid; p.preview.position = 0; p.preview.play (3.2);
            juce::AudioBuffer<float> tmp (2, 512); pump (p, tmp, 512); p.preview.stop();
            canvas.wave.tool = Tool::Draw; canvas.changed(); snap ("interfaz_reverse.png");
            p.model.selectedId = -1; canvas.selectFx (FxType::Throw); snap ("interfaz_throw.png");
        }
    }
    dir.deleteRecursively();
    std::cout << "\n" << checks - failures << "/" << checks << " comprobaciones correctas\n";
    return failures == 0 ? 0 : 1;
}
