#pragma once
#include "Common.h"

struct DoublerProcessor : dsp2::Effect
{
    dsp2::DelayLine line; double sr = 48000, lfo[2] { 0, 0.37 }; float ph[2] { 0, 0.5f };
    void prepare (double s) override { sr = s; line.prepare ((int) (s * 0.2)); reset(); }
    void reset() override { line.reset(); lfo[0] = 0; lfo[1] = 0.37; ph[0] = 0; ph[1] = 0.5f; }

    void process (const float* const* in, const float* gate, float* const* out, int n, const dsp2::Ctx& c) override
    {
        const float cents = c.p[DoubleP::Detune], base = c.p[DoubleP::Delay] * 0.001f * (float) sr,
                    width = c.p[DoubleP::Width] * 0.01f, mod = c.p[DoubleP::Mod] * 0.01f, mix = c.p[DoubleP::Mix] * 0.01f;
        const float grain = (float) sr * 0.04f;
        for (int i = 0; i < n; ++i)
        {
            line.push (in[0][i], in[1][i]);
            float voice[2];
            for (int v = 0; v < 2; ++v) // voz 0 sube, voz 1 baja
            {
                const float ratio = std::pow (2.0f, (v == 0 ? cents : -cents) / 1200.0f);
                ph[v] += (1 - ratio) / grain; ph[v] -= std::floor (ph[v]);
                lfo[v] += (v == 0 ? 0.31 : 0.43) / sr; lfo[v] -= std::floor (lfo[v]);
                const float d = base * (v == 0 ? 1.0f : 1.35f)
                              + mod * 0.003f * (float) sr * (1 + (float) std::sin (2 * juce::MathConstants<double>::pi * lfo[v]));
                float s = 0;
                for (int t = 0; t < 2; ++t) // dos cabezales cruzados = cambio de tono sin clics
                {
                    float p = ph[v] + 0.5f * (float) t; p -= std::floor (p);
                    const float w = std::sin (dsp2::pi * p); 
                    s += w * w * 0.5f * (line.read (0, d + p * grain) + line.read (1, d + p * grain));
                }
                voice[v] = s;
            }
            const float a = 0.5f + 0.5f * width, b = 1 - a;
            const float wl = a * voice[0] + b * voice[1], wr = b * voice[0] + a * voice[1];
            const float wet[2] { wl, wr };
            for (int ch = 0; ch < 2; ++ch)
                out[ch][i] = in[ch][i] * (1 - 0.3f * mix * gate[i]) + wet[ch] * mix * gate[i];
        }
    }
};
