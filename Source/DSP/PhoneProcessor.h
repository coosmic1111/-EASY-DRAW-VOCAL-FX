#pragma once
#include "Common.h"

struct PhoneProcessor : dsp2::Effect
{
    dsp2::Biquad hp1, hp2, lp1, lp2, pk; double sr = 48000; juce::Random rng { 11 };
    void prepare (double s) override { sr = s; reset(); }
    void reset() override { hp1.reset(); hp2.reset(); lp1.reset(); lp2.reset(); pk.reset(); rng.setSeed (11); }

    void process (const float* const* in, const float* gate, float* const* out, int n, const dsp2::Ctx& c) override
    {
        const float lo = c.p[PhoneP::Low], hi = juce::jmax (lo + 100, c.p[PhoneP::High]),
                    dist = c.p[PhoneP::Distortion] * 0.01f, noise = c.p[PhoneP::Noise] * 0.01f, mix = c.p[PhoneP::Mix] * 0.01f;
        hp1.set (sr, lo, 0.54f, 1); hp2.set (sr, lo, 1.31f, 1); lp1.set (sr, hi, 0.54f, 0); lp2.set (sr, hi, 1.31f, 0);
        pk.peak (sr, std::sqrt (lo * hi) * 1.4f, 2.5f, c.p[PhoneP::Resonance] * 0.14f);
        for (int i = 0; i < n; ++i)
        {
            const float hiss = (rng.nextFloat() - 0.5f) * 0.08f * noise; // altavoz mono
            const float m = 0.5f * (in[0][i] + in[1][i]);
            float y = pk.tick (0, hp2.tick (0, hp1.tick (0, m)));
            y = lp2.tick (0, lp1.tick (0, dsp2::drive (y, dist) + hiss));
            for (int ch = 0; ch < 2; ++ch) out[ch][i] = dsp2::mixOut (in[ch][i], y, gate[i], mix);
        }
    }
};
