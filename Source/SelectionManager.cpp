#include "SelectionManager.h"

SelectionManager::SelectionManager()
{
    for (int f = 0; f < kNumFx; ++f) defaults[(size_t) f] = EffectRegion::defaults ((FxType) f);
}
const EffectRegion* SelectionManager::find (int id) const
{
    for (auto& r : regions) if (r.id == id) return &r;
    return nullptr;
}
EffectRegion* SelectionManager::edit (int id) { return const_cast<EffectRegion*> (find (id)); }
int SelectionManager::count (FxType t) const
{
    return (int) std::count_if (regions.begin(), regions.end(), [t] (auto& r) { return r.type == t; });
}
void SelectionManager::beginEdit()
{
    undoStack.push_back (regions);
    if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
    redoStack.clear();
}
int SelectionManager::add (FxType t, double start, double end)
{
    if ((int) regions.size() >= maxRegions || (t == FxType::Demon && count (t) >= maxDemon)) return -1;
    EffectRegion r;
    r.id = nextId++; r.type = t;
    r.start = juce::jmax (0.0, juce::jmin (start, end));
    r.end = juce::jmax (r.start + minLength, juce::jmax (start, end));
    r.params = defaults[(size_t) t];
    regions.push_back (r);
    selectedId = r.id;
    return r.id;
}
bool SelectionManager::remove (int id)
{
    const auto n = regions.size();
    regions.erase (std::remove_if (regions.begin(), regions.end(), [id] (auto& r) { return r.id == id; }), regions.end());
    if (selectedId == id) selectedId = -1;
    return regions.size() != n;
}
int SelectionManager::split (int id, double time)
{
    for (size_t i = 0; i < regions.size(); ++i)
    {
        auto& r = regions[i];
        if (r.id != id || time - r.start < minLength || r.end - time < minLength) continue;
        if ((int) regions.size() >= maxRegions || (r.type == FxType::Demon && count (r.type) >= maxDemon)) return -1;
        auto b = r;
        b.id = nextId++; b.start = time; r.end = time;
        regions.insert (regions.begin() + (long) i + 1, b); // conserva su lugar en la cadena
        selectedId = b.id;
        return b.id;
    }
    return -1;
}
void SelectionManager::setTimes (int id, double start, double end)
{
    if (auto* r = edit (id))
    {
        r->start = juce::jmax (0.0, start);
        r->end = juce::jmax (r->start + minLength, end);
    }
}
void SelectionManager::setParam (int id, int i, float v)
{
    if (auto* r = edit (id)) r->params[(size_t) i] = EffectRegion::limit (r->type, i, v);
}
void SelectionManager::setEnabled (int id, bool on) { if (auto* r = edit (id)) r->enabled = on; }
void SelectionManager::clear()
{
    regions.clear(); selectedId = -1; clearRange();
}
bool SelectionManager::undo()
{
    if (undoStack.empty()) return false;
    redoStack.push_back (regions); regions = undoStack.back(); undoStack.pop_back();
    if (find (selectedId) == nullptr) selectedId = -1;
    return true;
}
bool SelectionManager::redo()
{
    if (redoStack.empty()) return false;
    undoStack.push_back (regions); regions = redoStack.back(); redoStack.pop_back();
    if (find (selectedId) == nullptr) selectedId = -1;
    return true;
}
juce::ValueTree SelectionManager::toTree() const
{
    juce::ValueTree t ("REGIONS");
    for (auto& r : regions) t.appendChild (r.toTree(), nullptr);
    for (int f = 0; f < kNumFx; ++f)
    {
        juce::ValueTree d ("DEFAULT");
        d.setProperty ("fx", f, nullptr);
        for (int i = 0; i < kMaxParams; ++i) d.setProperty ("p" + juce::String (i), defaults[(size_t) f][(size_t) i], nullptr);
        t.appendChild (d, nullptr);
    }
    return t;
}
void SelectionManager::fromTree (const juce::ValueTree& t)
{
    clear(); undoStack.clear(); redoStack.clear(); nextId = 1;
    for (auto c : t)
    {
        EffectRegion r;
        if (c.hasType ("REGION") && EffectRegion::fromTree (c, r))
        {
            if ((int) regions.size() >= maxRegions || find (r.id) != nullptr
                || (r.type == FxType::Demon && count (r.type) >= maxDemon)) continue;
            regions.push_back (r);
            nextId = juce::jmax (nextId, r.id + 1);
        }
        else if (c.hasType ("DEFAULT"))
        {
            const int f = c["fx"];
            if (f >= 0 && f < kNumFx)
                for (int i = 0; i < fxInfo ((FxType) f).numParams; ++i)
                    defaults[(size_t) f][(size_t) i] = EffectRegion::limit ((FxType) f, i,
                        (float) c.getProperty ("p" + juce::String (i), defaults[(size_t) f][(size_t) i]));
        }
    }
}
