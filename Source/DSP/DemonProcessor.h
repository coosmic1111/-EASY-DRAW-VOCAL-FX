#pragma once
#include "Common.h"

// Vocoder de fase con envolvente espectral (cepstrum): el tono y los formantes se mueven por separado.
// Latencia fija = size muestras; la senal seca se retarda igual y el motor la compensa.
struct DemonProcessor : dsp2::Effect
{
    int order = 10, size = 1024, hop = 256, half = 512; double sr = 48000;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, in[2], acc[2], dry[2], gateDelay, work, ceps, env, mag, freq, sMag, sFreq, lastPh[2], sumPh[2];
    std::vector<juce::dsp::Complex<float>> ta, tb;
    int fill = 0, dw = 0; dsp2::Biquad res;

    static int orderFor (double s) { return s > 60000 ? (s > 120000 ? 12 : 11) : 10; }
    static int latencyFor (double s) { return 1 << orderFor (s); }

    void prepare (double s) override
    {
        sr = s; order = orderFor (s); size = 1 << order; hop = size / 4; half = size / 2;
        fft = std::make_unique<juce::dsp::FFT> (order);
        window.resize ((size_t) size);
        for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2 * dsp2::pi * (float) i / (float) size);
        for (int c = 0; c < 2; ++c)
        {
            in[c].assign ((size_t) size, 0); acc[c].assign ((size_t) size * 2, 0); dry[c].assign ((size_t) size, 0);
            lastPh[c].assign ((size_t) half + 1, 0); sumPh[c].assign ((size_t) half + 1, 0);
        }
        gateDelay.assign ((size_t) size, 0);
        for (auto* v : { &ceps, &env, &mag, &freq, &sMag, &sFreq }) v->assign ((size_t) size, 0);
        ta.assign ((size_t) size, {}); tb.assign ((size_t) size, {});
        reset();
    }
    void reset() override
    {
        for (int c = 0; c < 2; ++c)
            for (auto* v : { &in[c], &acc[c], &dry[c], &lastPh[c], &sumPh[c] }) std::fill (v->begin(), v->end(), 0.0f);
        std::fill (gateDelay.begin(), gateDelay.end(), 0.0f);
        fill = 0; dw = 0; res.reset();
    }

    void frame (int c, float pitch, float formant)
    {
        for (int i = 0; i < size; ++i) ta[(size_t) i] = { in[c][(size_t) i] * window[(size_t) i], 0.0f };
        fft->perform (ta.data(), tb.data(), false);
        const float expct = 2 * dsp2::pi * (float) hop / (float) size;
        for (int k = 0; k <= half; ++k)
        {
            const float m = std::abs (tb[(size_t) k]), ph = std::arg (tb[(size_t) k]);
            float d = ph - lastPh[c][(size_t) k] - (float) k * expct;
            lastPh[c][(size_t) k] = ph;
            d -= 2 * dsp2::pi * std::round (d / (2 * dsp2::pi));
            mag[(size_t) k] = m; freq[(size_t) k] = (float) k + d / expct;
        }
        // envolvente: suavizado cepstral del logaritmo de la magnitud
        for (int k = 0; k < size; ++k) ta[(size_t) k] = { std::log (mag[(size_t) (k <= half ? k : size - k)] + 1.0e-6f), 0.0f };
        fft->perform (ta.data(), tb.data(), true);
        const int lifter = juce::jmax (12, (int) (sr / 800.0));
        for (int k = 0; k < size; ++k) ta[(size_t) k] = (k < lifter || k > size - lifter) ? tb[(size_t) k] : juce::dsp::Complex<float>();
        fft->perform (ta.data(), tb.data(), false);
        for (int k = 0; k <= half; ++k) env[(size_t) k] = std::exp (tb[(size_t) k].real());

        std::fill (sMag.begin(), sMag.end(), 0.0f);
        for (int k = 0; k <= half; ++k) // mueve la excitacion (tono)
        {
            const int j = juce::roundToInt ((float) k * pitch);
            if (j > half) break;
            const float e = mag[(size_t) k] / env[(size_t) k];
            if (e >= sMag[(size_t) j]) sFreq[(size_t) j] = freq[(size_t) k] * pitch;
            sMag[(size_t) j] += e;
        }
        for (int k = 0; k <= half; ++k) // reaplica la envolvente desplazada (formantes)
        {
            const float srcBin = juce::jlimit (0.0f, (float) half, (float) k / formant);
            const int a = (int) srcBin, b = juce::jmin (half, a + 1);
            const float m = sMag[(size_t) k] * dsp2::lerp (env[(size_t) a], env[(size_t) b], srcBin - (float) a);
            float& ph = sumPh[c][(size_t) k];
            if (sMag[(size_t) k] > 0) ph = std::fmod (ph + expct * sFreq[(size_t) k], 2 * dsp2::pi);
            ta[(size_t) k] = std::polar (m, ph);
        }
        for (int k = half + 1; k < size; ++k) ta[(size_t) k] = std::conj (ta[(size_t) (size - k)]);
        fft->perform (ta.data(), tb.data(), true);
        for (int i = 0; i < size; ++i) acc[c][(size_t) i] += tb[(size_t) i].real() * window[(size_t) i] * (2.0f / 3.0f);
    }

    void process (const float* const* x, const float* gate, float* const* out, int n, const dsp2::Ctx& c) override
    {
        const float pitch = std::pow (2.0f, c.p[DemonP::Pitch] / 12), formant = std::pow (2.0f, c.p[DemonP::Formant] / 12),
                    dist = c.p[DemonP::Distortion] * 0.01f, sat = c.p[DemonP::Saturation] * 0.01f, mix = c.p[DemonP::Mix] * 0.01f;
        res.peak (sr, 320.0f * formant, 3.0f, c.p[DemonP::Resonance] * 0.15f);
        for (int i = 0; i < n; ++i)
        {
            const float g = gateDelay[(size_t) dw];
            gateDelay[(size_t) dw] = gate[i];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float delayed = dry[ch][(size_t) dw];
                dry[ch][(size_t) dw] = x[ch][i];
                in[ch][(size_t) (size - hop + fill)] = x[ch][i];
                float wet = dsp2::drive (acc[ch][(size_t) fill], sat);
                if (dist > 0) wet = dsp2::lerp (wet, juce::jlimit (-0.35f, 0.35f, wet * (1 + 12 * dist)), dist);
                out[ch][i] = dsp2::mixOut (delayed, res.tick (ch, wet), g, mix);
            }
            dw = (dw + 1) % size;
            if (++fill == hop)
            {
                fill = 0;
                for (int ch = 0; ch < 2; ++ch)
                {
                    std::copy (acc[ch].begin() + hop, acc[ch].end(), acc[ch].begin());
                    std::fill (acc[ch].end() - hop, acc[ch].end(), 0.0f);
                    frame (ch, pitch, formant);
                    std::copy (in[ch].begin() + hop, in[ch].end(), in[ch].begin());
                }
            }
        }
    }
};
