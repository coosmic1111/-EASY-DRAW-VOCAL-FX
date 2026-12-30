#pragma once
#include "Common.h"

struct ThrowProcessor : dsp2::Effect
{
    dsp2::DelayLine line; dsp2::Biquad hp, lp; double sr = 48000; float delay = -1;
    static constexpr double maxDelay = 2.0; static constexpr int maxRepeats = 8;

    void prepare (double s) override { sr = s; line.prepare ((int) (s * maxDelay * maxRepeats) + 8); reset(); }
    void reset() override { line.reset(); hp.reset(); lp.reset(); delay = -1; }

    static double delaySeconds (const float* p, double bpm)
    {
        // 0 = libre; despues 1/1, 1/2, 1/4, 1/8, 1/8 con puntillo, 1/16
        static const double beats[] { 0, 4, 2, 1, 0.5, 0.75, 0.25 };
        const int d = juce::jlimit (0, 6, juce::roundToInt (p[ThrowP::Division]));
        return juce::jlimit (0.02, maxDelay, d == 0 ? p[ThrowP::Time] * 0.001 : beats[d] * 60.0 / bpm);
    }

    void process (const float* const* in, const float* gate, float* const* out, int n, const dsp2::Ctx& c) override
    {
        const float target = (float) (delaySeconds (c.p, c.bpm) * sr);
        if (delay < 0) delay = target;
        hp.set (sr, c.p[ThrowP::HighPass], 0.707f, 1); lp.set (sr, c.p[ThrowP::LowPass], 0.707f, 0);
        const float fb = c.p[ThrowP::Feedback] * 0.01f, mix = c.p[ThrowP::Mix] * 0.01f;
        const int reps = juce::jlimit (1, maxRepeats, juce::roundToInt (c.p[ThrowP::Repeats]));
        for (int i = 0; i < n; ++i)
        {
            delay += (target - delay) * 0.0008f;
            line.push (in[0][i] * gate[i], in[1][i] * gate[i]);
            for (int ch = 0; ch < 2; ++ch)
            {
                float wet = 0, g = 1;
                for (int k = 1; k <= reps; ++k) { wet += g * line.read (ch, delay * (float) k); g *= fb; }
                wet = lp.tick (ch, hp.tick (ch, wet));
                const float dryCut = juce::jmax (0.0f, mix - 0.5f) * 2;
                out[ch][i] = in[ch][i] * (1 - gate[i] * dryCut) + wet * juce::jmin (1.0f, mix * 2);
            }
        }
    }
};
