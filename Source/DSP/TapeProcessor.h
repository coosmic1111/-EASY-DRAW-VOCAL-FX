#pragma once
#include "Common.h"

struct TapeProcessor : dsp2::Effect
{
    dsp2::DelayLine line; dsp2::Biquad lp, bump; juce::Random rng { 7 };
    double sr = 48000, wowPh = 0, flPh = 0; float drop = 1, dropTarget = 1; int dropCount = 0;

    void prepare (double s) override { sr = s; line.prepare ((int) (s * 0.05)); reset(); }
    void reset() override { line.reset(); lp.reset(); bump.reset(); wowPh = flPh = 0; drop = dropTarget = 1; dropCount = 0; rng.setSeed (7); }

    void process (const float* const* in, const float* gate, float* const* out, int n, const dsp2::Ctx& c) override
    {
        const float speed = c.p[TapeP::Speed] * 0.01f, sat = c.p[TapeP::Saturation] * 0.01f,
                    wow = c.p[TapeP::Wow] * 0.01f, fl = c.p[TapeP::Flutter] * 0.01f,
                    deg = c.p[TapeP::Degrade] * 0.01f, mix = c.p[TapeP::Mix] * 0.01f;
        // cinta lenta = menos agudos, mas graves y wow mas lento
        lp.set (sr, c.p[TapeP::Filter] * (0.45f + 0.55f * speed) * (1 - 0.5f * deg), 0.707f, 0);
        bump.peak (sr, 60 + 80 * speed, 1.0f, 4.0f * (1 - speed));
        for (int i = 0; i < n; ++i)
        {
            wowPh += (0.4 + 1.2 * speed) / sr; flPh += (6.0 + 6.0 * speed) / sr;
            wowPh -= std::floor (wowPh); flPh -= std::floor (flPh);
            const float d = (float) sr * (0.008f + 0.004f * wow * (float) std::sin (2 * juce::MathConstants<double>::pi * wowPh)
                                                 + 0.0006f * fl * (float) std::sin (2 * juce::MathConstants<double>::pi * flPh));
            if (--dropCount <= 0) { dropCount = (int) (sr * 0.05); dropTarget = rng.nextFloat() < deg * 0.25f ? 1 - deg * 0.7f : 1.0f; }
            drop += (dropTarget - drop) * 0.004f;
            line.push (in[0][i], in[1][i]);
            for (int ch = 0; ch < 2; ++ch)
            {
                float y = dsp2::drive (line.read (ch, d), sat);
                y = lp.tick (ch, bump.tick (ch, y)) * drop + (rng.nextFloat() - 0.5f) * 0.02f * deg;
                out[ch][i] = dsp2::mixOut (in[ch][i], y, gate[i], mix);
            }
        }
    }
};
