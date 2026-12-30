#pragma once
#include "Common.h"

struct StutterProcessor : dsp2::Effect
{
    juce::AudioBuffer<float> slice; double sr = 48000;
    void prepare (double s) override { sr = s; slice.setSize (2, (int) (s * 6.0)); reset(); } // 1/2 nota a 20 BPM
    void reset() override { slice.clear(); }

    static double sliceSeconds (const float* p, double bpm)
    {
        static const double beats[] { 2.0, 1.0, 0.5, 0.25, 0.125 }; // 1/2 .. 1/32
        return beats[juce::jlimit (0, 4, juce::roundToInt (p[StutterP::Division]))] * 60.0 / bpm;
    }

    void process (const float* const* in, const float* gate, float* const* out, int n, const dsp2::Ctx& c) override
    {
        const int len = juce::jlimit (64, slice.getNumSamples(), (int) (sliceSeconds (c.p, c.bpm) * sr));
        const int reps = juce::jlimit (1, 16, juce::roundToInt (c.p[StutterP::Repeats]));
        const float speed = c.p[StutterP::Speed] * 0.01f, mix = c.p[StutterP::Mix] * 0.01f;
        const float dur = c.p[StutterP::Gate] * 0.01f, decay = c.p[StutterP::Intensity] * 0.01f;
        const float edge = (float) juce::jmin (len / 4, (int) (0.003 * sr));
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 t = c.pos + i;
            const juce::int64 cycle = (juce::int64) len * (reps + 1); // 1 captura + N repeticiones
            const int inCycle = t >= 0 ? (int) (t % cycle) : 0;
            const int k = inCycle / len, o = inCycle % len;
            for (int ch = 0; ch < 2; ++ch)
            {
                float wet = in[ch][i];
                if (t >= 0 && k == 0) slice.setSample (ch, o, in[ch][i]);
                else if (t >= 0)
                {
                    const float rp = std::fmod ((float) o * speed, (float) len);
                    const int a = (int) rp, b = juce::jmin (len - 1, a + 1);
                    float env = juce::jlimit (0.0f, 1.0f, juce::jmin ((float) o, (float) len * dur - (float) o) / edge);
                    env = juce::jmin (env, rp / edge, ((float) len - rp) / edge); // sin clics al reiniciar lectura
                    env = juce::jmax (0.0f, env) * (1.0f - decay * (float) k / (float) (reps + 1));
                    wet = dsp2::lerp (slice.getSample (ch, a), slice.getSample (ch, b), rp - (float) a) * env;
                }
                out[ch][i] = dsp2::mixOut (in[ch][i], wet, gate[i], mix);
            }
        }
    }
};
