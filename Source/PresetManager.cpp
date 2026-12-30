#include "PresetManager.h"
#include "PluginProcessor.h"

juce::StringArray PresetManager::factoryNames()
{
    return { "Todo junto", "Intro invertida", "Ecos de final", "Trap stutter", "Voz demonio", "Radio antigua" };
}

void PresetManager::applyFactory (int index)
{
    const auto names = factoryNames();
    currentIndex = (index % names.size() + names.size()) % names.size();
    currentName = names[currentIndex];
    const double len = processor.getSourceSeconds() > 0 ? processor.getSourceSeconds() : 8.0;

    auto& m = processor.model;
    m.beginEdit();
    m.clear();
    for (int f = 0; f < kNumFx; ++f) m.defaults[(size_t) f] = EffectRegion::defaults ((FxType) f);
    auto add = [&] (FxType t, double a, double b) { return m.add (t, a * len, b * len); };
    switch (currentIndex)
    {
        case 0:
            add (FxType::Reverse, 0.10, 0.17); add (FxType::Stutter, 0.24, 0.32); add (FxType::Demon, 0.38, 0.47);
            add (FxType::Phone, 0.52, 0.62);   add (FxType::Doubler, 0.64, 0.72); add (FxType::Tape, 0.74, 0.82);
            add (FxType::Throw, 0.85, 0.91);
            break;
        case 1: add (FxType::Reverse, 0.12, 0.22); add (FxType::Reverse, 0.55, 0.65); break;
        case 2: add (FxType::Throw, 0.20, 0.27); add (FxType::Throw, 0.70, 0.78); break;
        case 3: { add (FxType::Stutter, 0.20, 0.35); const int id = add (FxType::Stutter, 0.60, 0.75);
                  m.setParam (id, StutterP::Division, 4); m.setParam (id, StutterP::Repeats, 8); } break;
        case 4: add (FxType::Demon, 0.0, 1.0); break;
        case 5: add (FxType::Phone, 0.0, 1.0); add (FxType::Tape, 0.0, 1.0); break;
    }
    m.selectedId = -1;
    processor.rebuild();
}

juce::File PresetManager::userDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("EasyDraw/Presets");
}

bool PresetManager::save (const juce::File& f) const
{
    f.getParentDirectory().createDirectory();
    auto state = processor.createState();
    state.removeProperty ("file", nullptr); // un preset no cambia el audio cargado
    auto xml = state.createXml();
    return xml != nullptr && xml->writeTo (f);
}

bool PresetManager::load (const juce::File& f)
{
    auto xml = juce::parseXML (f);
    if (xml == nullptr || ! xml->hasTagName ("EASYDRAW")) return false;
    processor.applyState (juce::ValueTree::fromXml (*xml));
    currentName = f.getFileNameWithoutExtension();
    return true;
}

bool PresetManager::isFavourite (const juce::String& name) const
{
    juce::StringArray f; userDirectory().getChildFile ("favoritos.txt").readLines (f);
    return f.contains (name);
}

void PresetManager::toggleFavourite()
{
    const auto file = userDirectory().getChildFile ("favoritos.txt");
    juce::StringArray f; file.readLines (f);
    if (f.contains (currentName)) f.removeString (currentName); else f.add (currentName);
    f.removeEmptyStrings();
    file.getParentDirectory().createDirectory();
    file.replaceWithText (f.joinIntoString ("\n"));
}
