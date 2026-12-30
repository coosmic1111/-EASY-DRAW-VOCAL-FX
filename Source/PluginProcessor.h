#pragma once
#include "EffectManager.h"
#include "SelectionManager.h"
#include "AudioPreviewManager.h"
#include "PresetManager.h"

class EasyDrawProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    EasyDrawProcessor();
    ~EasyDrawProcessor() override;

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "EASY DRAW VOCAL FX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- interfaz (hilo de mensajes) ----
    bool loadFile (const juce::File&);
    void setSource (const juce::AudioBuffer<float>&, double sampleRate, const juce::String& name);
    bool exportWav (const juce::File&);
    juce::AudioBuffer<float> renderOffline();
    void rebuild();                                   // publica un plan nuevo
    juce::ValueTree createState();
    void applyState (const juce::ValueTree&);

    bool isLive() const      { return liveParam->load() > 0.5f; }
    double getBpm() const    { const double h = hostBpm.load(); return h > 0 ? h : (double) bpmParam->load(); }
    bool hasHostTempo() const { return hostBpm.load() > 0; }
    std::shared_ptr<const juce::AudioBuffer<float>> getDisplayBuffer() const; // archivo o captura
    double getDisplaySeconds() const;
    double getSourceSeconds() const;
    double getEngineRate() const { return rate; }
    double getCursorSeconds() const { return cursor.load(); }
    int getLatencyNow() const { return latency; }
    juce::uint64 getDisplayVersion() const { return sourceVersion + captureWrites.load(); }

    juce::AudioProcessorValueTreeState params;
    SelectionManager model;
    AudioPreviewManager preview;
    PresetManager presets { *this };
    juce::String sourceName { "sin audio" }, errorText;

private:
    struct Snapshot
    {
        std::shared_ptr<const Plan> plan;
        std::shared_ptr<const juce::AudioBuffer<float>> source;
        std::shared_ptr<juce::AudioBuffer<float>> capture;
    };
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    FxGlobals globals() const;
    void resampleSource();
    void timerCallback() override;

    juce::CriticalSection modelLock;            // nunca lo toma el hilo de audio
    EffectManager engine;
    juce::SpinLock swapLock;
    std::shared_ptr<const Snapshot> pending, current;
    std::vector<std::shared_ptr<const Snapshot>> retired;

    juce::AudioBuffer<float> original;          // nunca se modifica al procesar
    double originalRate = 0, rate = 48000;
    juce::File sourceFile;
    std::shared_ptr<const juce::AudioBuffer<float>> source;
    std::shared_ptr<juce::AudioBuffer<float>> capture;
    juce::uint64 sourceVersion = 1;
    double builtBpm = 0; juce::uint64 builtCapture = 0;
    bool builtLive = false;
    int latency = 0;

    std::atomic<float>* mixParam {}, *gainParam {}, *compareParam {}, *liveParam {}, *bpmParam {};
    std::array<std::atomic<float>*, kNumFx> onParams {}, fxMixParams {};
    std::atomic<double> hostBpm { 0 }, cursor { 0 };
    std::atomic<juce::int64> captureLength { 0 };
    std::atomic<juce::uint64> captureWrites { 0 };
    std::atomic<bool> running { false };

    // solo hilo de audio
    juce::AudioBuffer<float> work, dryRing;
    int ringPos = 0, lastSeek = -1;
    juce::int64 filePos = 0, expected = -1;
    float mixSmooth = 1, gainSmooth = 1;
};
