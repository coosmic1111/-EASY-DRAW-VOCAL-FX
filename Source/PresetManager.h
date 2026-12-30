#pragma once
#include <JuceHeader.h>

class EasyDrawProcessor;

class PresetManager
{
public:
    explicit PresetManager (EasyDrawProcessor& p) : processor (p) {}
    static juce::StringArray factoryNames();
    void applyFactory (int index);
    bool save (const juce::File&) const;
    bool load (const juce::File&);
    bool isFavourite (const juce::String&) const;
    void toggleFavourite(); // se recuerda entre sesiones
    static juce::File userDirectory();
    juce::String currentName { "Todo junto" };
    int currentIndex = 0;

private:
    EasyDrawProcessor& processor;
};
