#include "AudioPreviewManager.h"

void AudioPreviewManager::play (double from)
{
    position = juce::jmax (0.0, from); ++seekCounter; playing = true;
}
void AudioPreviewManager::playRange (double start, double end, bool loopIt)
{
    rangeStart = juce::jmax (0.0, start); rangeEnd = end; rangeActive = true; loop = loopIt;
    play (start);
}
void AudioPreviewManager::stop() { playing = false; }
void AudioPreviewManager::clearRange() { rangeActive = false; }
