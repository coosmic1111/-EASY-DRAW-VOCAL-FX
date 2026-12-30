#include "EffectManager.h"
#include <cstring>

std::unique_ptr<dsp2::Effect> EffectManager::create (FxType t)
{
    switch (t)
    {
        case FxType::Throw:   return std::make_unique<ThrowProcessor>();
        case FxType::Reverse: return std::make_unique<ReverseProcessor>();
        case FxType::Stutter: return std::make_unique<StutterProcessor>();
        case FxType::Tape:    return std::make_unique<TapeProcessor>();
        case FxType::Demon:   return std::make_unique<DemonProcessor>();
        case FxType::Doubler: return std::make_unique<DoublerProcessor>();
        case FxType::Phone:   return std::make_unique<PhoneProcessor>();
    }
    return nullptr;
}

void EffectManager::prepare (double sampleRate)
{
    sr = sampleRate;
    states.clear();
    reverseCache.clear();
}

std::shared_ptr<const Plan> EffectManager::build (const std::vector<EffectRegion>& regions,
                                                  const juce::AudioBuffer<float>* source,
                                                  double bpm, juce::uint64 sourceVersion)
{
    auto plan = std::make_shared<Plan>();
    std::map<int, std::shared_ptr<RegionState>> keep;
    for (const auto& r : regions)
    {
        auto& st = keep[r.id];
        const auto old = states.find (r.id);
        if (old != states.end() && old->second->type == r.type) st = old->second;
        else
        {
            st = std::make_shared<RegionState>();
            st->type = r.type;
            st->fx = create (r.type);
            st->fx->prepare (sr);
        }
        Stage s { r, st, nullptr };
        if (r.type == FxType::Reverse && source != nullptr)
        {
            juce::String key;
            key << r.start << ':' << r.end << ':' << bpm << ':' << juce::String (sourceVersion);
            for (int i = 0; i < 4; ++i) key << ':' << r.params[(size_t) i];
            auto& c = reverseCache[r.id];
            if (c.key != key) c = { key, ReverseProcessor::render (*source, sr, r, bpm) };
            s.reverse = c.data;
        }
        if (r.type == FxType::Demon) plan->latency += DemonProcessor::latencyFor (sr);
        plan->stages.push_back (std::move (s));
    }
    states = std::move (keep); // los estados antiguos viven mientras los use un plan
    return plan;
}

void EffectManager::reset (const Plan& plan)
{
    for (const auto& s : plan.stages)
    {
        s.state->fx->reset();
        s.state->started = s.state->active = false;
    }
}

void EffectManager::process (const Plan& plan, float* const* io, int numSamples, juce::int64 pos,
                             double bpm, const FxGlobals& g)
{
    for (int offset = 0; offset < numSamples; offset += chunk)
    {
        const int n = juce::jmin (chunk, numSamples - offset);
        float* buf[2] { io[0] + offset, io[1] + offset };
        juce::int64 shift = 0; // latencia acumulada por etapas anteriores

        for (const auto& s : plan.stages)
        {
            auto& st = *s.state;
            const auto& r = s.region;
            const juce::int64 t = pos + offset - shift;
            const auto start = (juce::int64) std::llround (r.start * sr), end = (juce::int64) std::llround (r.end * sr);
            const bool demon = r.type == FxType::Demon;
            if (demon) shift += DemonProcessor::latencyFor (sr);

            juce::int64 pre = 0, tail = (juce::int64) (0.6 * sr);
            if (s.reverse != nullptr) { pre = s.reverse->swell.getNumSamples(); }
            if (r.type == FxType::Throw)
                tail = (juce::int64) ((ThrowProcessor::delaySeconds (r.params.data(), bpm) * r.params[ThrowP::Repeats] + 0.6) * sr);

            // Demon retarda toda la senal, asi que se ejecuta siempre; el resto solo cerca de su region.
            const bool closeBy = t + n > start - pre - chunk && t < end + tail;
            if (! closeBy && ! demon) { if (st.active) { st.fx->reset(); st.active = false; } continue; }
            st.active = true;

            const bool want = r.enabled && g.on[(size_t) r.type] && (g.soloRegion < 0 || g.soloRegion == r.id);
            if (! st.started) { st.smooth = r.params; st.on = want ? 1.0f : 0.0f; st.started = true; }

            const float a = 1.0f - std::exp (-(float) n / (float) (0.02 * sr));
            for (int i = 0; i < fxInfo (r.type).numParams; ++i)
            {
                float target = r.params[(size_t) i];
                if (fxInfo (r.type).p[(size_t) i].choices > 0) { st.smooth[(size_t) i] = target; continue; }
                if (std::strcmp (fxInfo (r.type).p[(size_t) i].name, "MEZCLA") == 0 || (r.type == FxType::Reverse && i == ReverseP::Level))
                    target *= g.mix[(size_t) r.type];
                st.smooth[(size_t) i] += (target - st.smooth[(size_t) i]) * a;
            }
            auto smoothed = st.smooth;
            if (r.type == FxType::Reverse) smoothed[ReverseP::Invert] *= g.mix[(size_t) r.type];

            float fadeIn = 0.005f, fadeOut = 0.005f;
            if (r.type == FxType::Throw) { fadeIn = smoothed[ThrowP::FadeIn] * 0.001f; fadeOut = smoothed[ThrowP::FadeOut] * 0.001f; }
            const float inS = juce::jmax (1.0f, fadeIn * (float) sr), outS = juce::jmax (1.0f, fadeOut * (float) sr);
            const float onStep = 1.0f / (float) (0.01 * sr);
            const float len = (float) (end - start);
            for (int i = 0; i < n; ++i)
            {
                st.on = juce::jlimit (0.0f, 1.0f, st.on + (want ? onStep : -onStep));
                const float u = (float) (t + i - start);
                gate[i] = (u < 0 || u >= len) ? 0.0f : st.on * juce::jmin (1.0f, u / inS, (len - u) / outS);
            }

            if (r.type == FxType::Reverse)
            {
                auto* rev = static_cast<ReverseProcessor*> (st.fx.get());
                rev->data = s.reverse.get();
            }

            dsp2::Ctx ctx { smoothed.data(), bpm, sr, t - start };
            float* out[2] { outL, outR };
            st.fx->process (buf, gate, out, n, ctx);
            if (r.type == FxType::Reverse)
                for (int ch = 0; ch < 2; ++ch) // apagar/aislar tambien la cola previa
                    for (int i = 0; i < n; ++i)
                        if (t + i < start) out[ch][i] = buf[ch][i] + (out[ch][i] - buf[ch][i]) * st.on;
            juce::FloatVectorOperations::copy (buf[0], outL, n);
            juce::FloatVectorOperations::copy (buf[1], outR, n);
        }
    }
}
