#pragma once
#include "PluginProcessor.h"
#include "LookAndFeel.h"

enum class Tool { Draw, Select, Move, Cut, Erase };

class WaveformEditor : public juce::Component
{
public:
    WaveformEditor (EasyDrawProcessor& p) : processor (p) {}
    Tool tool = Tool::Draw;
    FxType currentFx = FxType::Reverse;
    std::function<void()> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    void zoom (double factor, double aroundSeconds);
    void showAll() { viewStart = 0; viewLen = 0; repaint(); }
    void setView (double start, double length) { viewStart = start; viewLen = length; clampView(); repaint(); }
    void tick();

private:
    enum class Drag { None, Create, Range, MoveRegion, ResizeStart, ResizeEnd, Pan, Seek };
    juce::Rectangle<float> waveArea() const { return { 14, 48, (float) getWidth() - 28, (float) getHeight() - 130 }; }
    juce::Rectangle<float> overviewArea() const { return { 14, (float) getHeight() - 58, (float) getWidth() - 28, 44 }; }
    double total() const { return juce::jmax (0.5, processor.getDisplaySeconds()); }
    double length() const { return viewLen > 0 ? juce::jmin (viewLen, total()) : total(); }
    float xFor (double t) const { return waveArea().getX() + (float) ((t - viewStart) / length()) * waveArea().getWidth(); }
    double timeFor (float x) const { return juce::jlimit (0.0, total(), viewStart + (x - waveArea().getX()) / waveArea().getWidth() * length()); }
    void clampView() { viewStart = juce::jlimit (0.0, juce::jmax (0.0, total() - length()), viewStart); }
    int regionAt (juce::Point<float>) const;
    Drag handleAt (juce::Point<float>) const;
    float laneY (size_t index) const;
    void updatePeaks();
    void drawWave (juce::Graphics&, juce::Rectangle<float>, double from, double len, juce::Colour) const;
    void changed() { if (onChange) onChange(); repaint(); }

    EasyDrawProcessor& processor;
    double viewStart = 0, viewLen = 0, anchor = 0, grabStart = 0, grabEnd = 0;
    Drag drag = Drag::None;
    int dragId = -1;
    bool undoPushed = false;
    std::vector<std::pair<float, float>> peaks; // min/max cada 128 muestras
    juce::uint64 peaksVersion = 0;
    bool peaksLive = false;
};
