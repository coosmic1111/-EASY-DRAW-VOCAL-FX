#pragma once
#include "../EffectRegion.h"
#include <vector>

namespace dsp2
{
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
constexpr float pi = 3.14159265358979f;

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    void set (double sr, float f, float q, int kind) // 0 LP, 1 HP, 2 pico (+gainDb)
    {
        f = juce::jlimit (10.0f, (float) sr * 0.45f, f);
        const float w = 2 * pi * f / (float) sr, c = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        if (kind == 0) { b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; }
        else           { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    void peak (double sr, float f, float q, float db)
    {
        f = juce::jlimit (10.0f, (float) sr * 0.45f, f);
        const float A = std::pow (10.0f, db / 40), w = 2 * pi * f / (float) sr, c = std::cos (w),
                    al = std::sin (w) / (2 * q), a0 = 1 + al / A;
        b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = b1; a2 = (1 - al / A) / a0;
    }
    float tick (int ch, float x)
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch] + 1.0e-20f;
        z2[ch] = b2 * x - a2 * y;
        return y;
    }
};

struct DelayLine
{
    std::vector<float> d[2]; int mask = 0, w = 0;
    void prepare (int minSize)
    {
        const int n = juce::nextPowerOfTwo (minSize + 4);
        for (auto& v : d) v.assign ((size_t) n, 0.0f);
        mask = n - 1; w = 0;
    }
    void reset() { for (auto& v : d) std::fill (v.begin(), v.end(), 0.0f); w = 0; }
    void push (float l, float r) { d[0][(size_t) w] = l; d[1][(size_t) w] = r; w = (w + 1) & mask; }
    // retardo en muestras respecto a la ultima escrita (0 = ultima)
    float read (int ch, float delay) const
    {
        const float pos = (float) (w - 1) - delay + (float) (mask + 1) * 2;
        const int i = (int) pos; const float f = pos - (float) i;
        return lerp (d[ch][(size_t) (i & mask)], d[ch][(size_t) ((i + 1) & mask)], f);
    }
};

struct Ctx
{
    const float* p;          // parametros suavizados de la region
    double bpm = 120, sr = 48000;
    juce::int64 pos = 0;     // muestra actual relativa al inicio de la region
};

// Cada efecto: in = senal que llega, gate = envolvente 0..1 de la region, out = senal resultante.
struct Effect
{
    virtual ~Effect() = default;
    virtual void prepare (double sr) = 0;
    virtual void reset() = 0;
    virtual void process (const float* const* in, const float* gate, float* const* out, int n, const Ctx&) = 0;
};

inline float mixOut (float dry, float wet, float gate, float mix) { return dry + (wet - dry) * gate * mix; }
inline float drive (float x, float amt) // saturacion normalizada
{
    if (amt <= 0.001f) return x;
    const float k = 1 + amt * 8;
    return lerp (x, std::tanh (k * x) / std::tanh (k * 0.5f) * 0.5f, juce::jmin (1.0f, amt * 3));
}
}
