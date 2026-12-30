#pragma once
#include "Common.h"
#include <memory>

// La cola invertida necesita "ver el futuro", por eso se calcula fuera del hilo de audio
// a partir del audio original (archivo cargado o captura en vivo).
struct ReverseData
{
    juce::AudioBuffer<float> swell;   // termina justo donde empieza la region
    juce::AudioBuffer<float> flipped; // la region invertida en el tiempo
};

struct ReverseProcessor : dsp2::Effect
{
    const ReverseData* data = nullptr; // lo fija el motor en cada bloque; el plan es el dueno

    void prepare (double) override {}
    void reset() override {}

    static double lengthSeconds (const float* p, double bpm)
    {
        static const double beats[] { 1.0, 2.0, 4.0 }; // corto, medio, largo
        return beats[juce::jlimit (0, 2, juce::roundToInt (p[ReverseP::Length]))] * 60.0 / bpm;
    }

    static std::shared_ptr<const ReverseData> render (const juce::AudioBuffer<float>& src, double sr,
                                                      const EffectRegion& r, double bpm)
    {
        auto d = std::make_shared<ReverseData>();
        const int start = juce::jlimit (0, src.getNumSamples(), (int) std::llround (r.start * sr));
        const int len = juce::jlimit (0, src.getNumSamples() - start, (int) std::llround ((r.end - r.start) * sr));
        if (len < 2) return d;
        d->flipped.setSize (2, len);
        for (int ch = 0; ch < 2; ++ch)
        {
            d->flipped.copyFrom (ch, 0, src, juce::jmin (ch, src.getNumChannels() - 1), start, len);
            d->flipped.reverse (ch, 0, len);
        }
        const int tail = (int) (lengthSeconds (r.params.data(), bpm) * sr);
        juce::AudioBuffer<float> work (2, len + tail);
        work.clear();
        for (int ch = 0; ch < 2; ++ch) work.copyFrom (ch, 0, d->flipped, ch, 0, len);

        juce::Reverb verb;
        verb.setSampleRate (sr);
        const float space = r.params[ReverseP::Space] * 0.01f;
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.45f + 0.53f * space; rp.damping = 1.0f - r.params[ReverseP::Bright] * 0.01f;
        rp.wetLevel = 0.5f; rp.dryLevel = 0.0f; rp.width = 0.4f + 0.6f * space;
        verb.setParameters (rp);
        verb.processStereo (work.getWritePointer (0), work.getWritePointer (1), work.getNumSamples());

        dsp2::Biquad lp; lp.set (sr, 900.0f * std::pow (20.0f, r.params[ReverseP::Bright] * 0.01f), 0.707f, 0);
        d->swell.setSize (2, tail);
        const float level = r.params[ReverseP::Level] * 0.01f * 1.6f;
        const int fade = juce::jmin (tail / 2, (int) (0.008 * sr));
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < tail; ++i)
                d->swell.setSample (ch, i, lp.tick (ch, work.getSample (ch, len + tail - 1 - i)) * level);
            d->swell.applyGainRamp (ch, 0, fade, 0.0f, 1.0f);
            d->swell.applyGainRamp (ch, tail - fade, fade, 1.0f, 0.0f);
        }
        return d;
    }

    void process (const float* const* in, const float* gate, float* const* out, int n, const dsp2::Ctx& c) override
    {
        const juce::int64 tail = data != nullptr ? data->swell.getNumSamples() : 0;
        const juce::int64 len = data != nullptr ? data->flipped.getNumSamples() : 0;
        const bool invert = c.p[ReverseP::Invert] > 0.001f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                const juce::int64 t = c.pos + i;
                float y = in[ch][i];
                if (invert && t >= 0 && t < len)
                    y = dsp2::mixOut (y, data->flipped.getSample (ch, (int) t), gate[i], c.p[ReverseP::Invert]);
                if (t >= -tail && t < 0)
                    y += data->swell.getSample (ch, (int) (t + tail));
                out[ch][i] = y;
            }
    }
};
