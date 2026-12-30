#pragma once
#include "DSP/ThrowProcessor.h"
#include "DSP/ReverseProcessor.h"
#include "DSP/StutterProcessor.h"
#include "DSP/TapeProcessor.h"
#include "DSP/DemonProcessor.h"
#include "DSP/DoublerProcessor.h"
#include "DSP/PhoneProcessor.h"
#include <map>
#include <atomic>

// Estado DSP de una region. Lo crea el hilo de mensajes; solo lo usa el hilo de audio.
struct RegionState
{
    FxType type;
    std::unique_ptr<dsp2::Effect> fx;
    std::array<float, kMaxParams> smooth {};
    float on = 0;
    bool started = false, active = false;
};

struct Stage
{
    EffectRegion region;
    std::shared_ptr<RegionState> state;
    std::shared_ptr<const ReverseData> reverse;
};

struct Plan
{
    std::vector<Stage> stages; // en orden de insercion
    int latency = 0;
};

struct FxGlobals
{
    std::array<bool, kNumFx> on  { true, true, true, true, true, true, true };
    std::array<float, kNumFx> mix { 1, 1, 1, 1, 1, 1, 1 };
    int soloRegion = -1; // >= 0: solo se oye esa region
};

class EffectManager
{
public:
    static constexpr int chunk = 64;

    void prepare (double sampleRate); // hilo de mensajes; descarta estados anteriores
    std::shared_ptr<const Plan> build (const std::vector<EffectRegion>&, const juce::AudioBuffer<float>* source,
                                       double bpm, juce::uint64 sourceVersion);
    // Hilo de audio: sin reservas de memoria ni bloqueos. io = estereo, pos = muestra en la linea de tiempo.
    void process (const Plan&, float* const* io, int numSamples, juce::int64 pos, double bpm, const FxGlobals&);
    void reset (const Plan&);
    double getSampleRate() const { return sr; }

    static std::unique_ptr<dsp2::Effect> create (FxType);

private:
    double sr = 48000;
    std::map<int, std::shared_ptr<RegionState>> states;
    struct Cache { juce::String key; std::shared_ptr<const ReverseData> data; };
    std::map<int, Cache> reverseCache;
    float gate[chunk] {}, outL[chunk] {}, outR[chunk] {};
};
