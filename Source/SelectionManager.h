#pragma once
#include "EffectRegion.h"

// Modelo de regiones con deshacer/rehacer. Solo hilo de mensajes.
class SelectionManager
{
public:
    static constexpr int maxRegions = 64, maxDemon = 8;
    static constexpr double minLength = 0.02;

    SelectionManager();
    const std::vector<EffectRegion>& getRegions() const { return regions; }
    const EffectRegion* find (int id) const;
    const EffectRegion* selected() const { return find (selectedId); }
    int selectedId = -1;
    double rangeStart = 0, rangeEnd = 0;   // seleccion de tiempo sin efecto todavia
    bool hasRange() const { return rangeEnd - rangeStart >= minLength; }
    void clearRange() { rangeStart = rangeEnd = 0; }
    int count (FxType) const;

    std::array<std::array<float, kMaxParams>, kNumFx> defaults;

    void beginEdit();                       // guarda un punto de deshacer
    int add (FxType, double start, double end);  // -1 si no cabe
    bool remove (int id);
    int split (int id, double time);        // devuelve el id de la segunda mitad
    void setTimes (int id, double start, double end);
    void setParam (int id, int index, float value);
    void setEnabled (int id, bool);
    void clear();
    bool undo();
    bool redo();

    juce::ValueTree toTree() const;
    void fromTree (const juce::ValueTree&);

private:
    EffectRegion* edit (int id);
    std::vector<EffectRegion> regions;
    std::vector<std::vector<EffectRegion>> undoStack, redoStack;
    int nextId = 1;
};
