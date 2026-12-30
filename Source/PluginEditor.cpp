#include "PluginEditor.h"

void FxTab::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (2);
    const auto c = juce::Colour (fxInfo (type).colour);
    const bool sel = getToggleState();
    ui::box (g, r, ui::card.brighter (over ? 0.1f : 0.0f), sel ? c : ui::line, 14, sel ? 2.5f : 1.5f);
    g.setColour (ui::text); g.setFont (ui::font (18, true));
    g.drawText (fxInfo (type).name, 14, 14, getWidth() - 34, 22, juce::Justification::centredLeft);
    const bool active = enabled && zones > 0;
    g.setColour (active ? c : ui::dim); g.setFont (ui::font (16));
    g.drawText (! enabled ? juce::String ("APAGADO") : zones == 0 ? juce::String ("OFF") : juce::String (zones) + (zones == 1 ? " ZONA" : " ZONAS"),
                14, 42, getWidth() - 20, 20, juce::Justification::centredLeft);
    const juce::Rectangle<float> dot ((float) getWidth() - 27, 18, 14, 14);
    g.setColour (c.withAlpha (active ? 1.0f : 0.35f));
    if (enabled) g.fillEllipse (dot); else g.drawEllipse (dot, 2);
}
void FxTab::clicked()
{
    const auto p = getMouseXYRelative();
    if (p.x > getWidth() - 36 && p.y < 42) { if (onPower) onPower(); }
    else if (onSelect) onSelect();
}

static void setParam (EasyDrawProcessor& p, const juce::String& id, float value01)
{
    if (auto* param = p.params.getParameter (id))
    { param->beginChangeGesture(); param->setValueNotifyingHost (value01); param->endChangeGesture(); }
}

EditorCanvas::EditorCanvas (EasyDrawProcessor& p) : wave (p), processor (p)
{
    addAndMakeVisible (wave);
    wave.onChange = [this] { changed(); };
    for (auto* b : { &menu, &prev, &next, &star, &presetName, &draw, &select, &move, &cut, &erase, &live, &clear, &undo, &redo, &play, &repeat,
                     &apply, &regionOn, &regionDelete, &playSel, &solo, &compare, &exportButton })
    { addAndMakeVisible (b); b->setTooltip (b->getButtonText()); }
    for (auto* b : { &menu, &prev, &next, &star, &draw, &select, &move, &cut, &erase, &undo, &redo }) b->showText = false;
    star.flat = true;
    star.onClick = [this] { processor.presets.toggleFavourite(); refresh(); };
    menu.flat = prev.flat = next.flat = presetName.flat = true;
    presetName.fontSize = 22;
    live.textColour = ui::green;
    for (auto* b : { &apply, &regionOn, &regionDelete, &playSel, &solo, &compare, &exportButton }) b->fontSize = 16;

    menu.onClick = [this] { showMenu(); };
    prev.onClick = [this] { processor.presets.applyFactory (processor.presets.currentIndex - 1); refresh(); };
    next.onClick = [this] { processor.presets.applyFactory (processor.presets.currentIndex + 1); refresh(); };
    presetName.onClick = [this]
    {
        juce::PopupMenu m;
        const auto names = PresetManager::factoryNames();
        for (bool favourites : { true, false })
            for (int i = 0; i < names.size(); ++i)
                if (processor.presets.isFavourite (names[i]) == favourites)
                    m.addItem (i + 1, (favourites ? juce::String::fromUTF8 ("★ ") : juce::String()) + names[i], true,
                               processor.presets.currentName == names[i]);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presetName), [safe = juce::Component::SafePointer<EditorCanvas> (this)] (int r)
        { if (safe != nullptr && r > 0) { safe->processor.presets.applyFactory (r - 1); safe->refresh(); } });
    };
    auto tool = [this] (Tool t) { return [this, t] { wave.tool = t; refresh(); }; };
    draw.onClick = tool (Tool::Draw); select.onClick = tool (Tool::Select); move.onClick = tool (Tool::Move);
    cut.onClick = tool (Tool::Cut);   erase.onClick = tool (Tool::Erase);
    live.onClick = [this]
    {
        processor.preview.stop(); processor.preview.clearRange();
        setParam (processor, "live", processor.isLive() ? 0.0f : 1.0f);
        processor.rebuild(); wave.showAll(); refresh();
    };
    clear.onClick = [this] { processor.model.beginEdit(); processor.model.clear(); processor.preview.clearRange(); changed(); };
    undo.onClick = [this] { if (processor.model.undo()) changed(); };
    redo.onClick = [this] { if (processor.model.redo()) changed(); };
    play.onClick = [this] { togglePlay(); };
    repeat.onClick = [this]
    {
        auto& pv = processor.preview;
        pv.loop = ! pv.loop.load();
        if (auto* r = processor.model.selected(); r != nullptr && pv.loop)
        { pv.rangeStart = r->start; pv.rangeEnd = r->end; pv.rangeActive = true; }
        else if (processor.model.hasRange() && pv.loop)
        { pv.rangeStart = processor.model.rangeStart; pv.rangeEnd = processor.model.rangeEnd; pv.rangeActive = true; }
        else if (! pv.loop) pv.rangeActive = false;
        refresh();
    };
    playSel.onClick = [this] { playSelection(); };
    solo.onClick = [this]
    {
        auto& pv = processor.preview;
        pv.soloRegion = pv.soloRegion.load() >= 0 ? -1 : processor.model.selectedId;
        refresh();
    };
    compare.onClick = [this] { setParam (processor, "compare", compare.getToggleState() ? 0.0f : 1.0f); refresh(); };
    exportButton.onClick = [this] { chooseFile ("Exportar audio procesado", "*.wav", true, [this] (juce::File f)
        { if (! processor.exportWav (f.withFileExtension ("wav"))) processor.errorText = "No se pudo exportar"; repaint(); }); };

    for (int f = 0; f < kNumFx; ++f)
    {
        auto* t = tabs.add (new FxTab ((FxType) f));
        addAndMakeVisible (t);
        t->onSelect = [this, f] { selectFx ((FxType) f); };
        t->onPower = [this, f]
        {
            const juce::String id = juce::String (fxInfo ((FxType) f).id) + "_on";
            setParam (processor, id, processor.params.getRawParameterValue (id)->load() > 0.5f ? 0.0f : 1.0f);
            refresh();
        };
    }
    apply.accent = ui::blue;
    apply.onClick = [this] { applyToSelection(); };
    regionOn.onClick = [this]
    {
        if (auto* r = processor.model.selected())
        { const int id = r->id; const bool on = r->enabled; processor.model.beginEdit(); processor.model.setEnabled (id, ! on); changed(); }
    };
    regionDelete.onClick = [this] { processor.model.beginEdit(); processor.model.remove (processor.model.selectedId); changed(); };

    for (auto* s : { &fxAmount, &mix, &gain, &bpm })
    {
        addAndMakeVisible (s);
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 76, 24);
        s->setColour (juce::Slider::trackColourId, ui::violet);
    }
    fxAmount.setRange (0, 100, 1); mix.setRange (0, 100, 1); gain.setRange (-24, 12, 0.1); bpm.setRange (40, 240, 0.1);
    fxAmount.setTextValueSuffix ("%"); mix.setTextValueSuffix ("%"); gain.setTextValueSuffix (" dB");
    auto bind = [this] (juce::Slider& s, std::function<juce::String()> id)
    {
        s.onDragStart = [this, id] { if (auto* a = processor.params.getParameter (id())) a->beginChangeGesture(); };
        s.onDragEnd   = [this, id] { if (auto* a = processor.params.getParameter (id())) a->endChangeGesture(); };
        s.onValueChange = [this, &s, id] { if (auto* a = processor.params.getParameter (id())) a->setValueNotifyingHost (a->convertTo0to1 ((float) s.getValue())); };
    };
    bind (fxAmount, [this] { return juce::String (fxInfo (wave.currentFx).id) + "_mix"; });
    bind (mix, [] { return juce::String ("mix"); });
    bind (gain, [] { return juce::String ("gain"); });
    bind (bpm, [] { return juce::String ("bpm"); });

    setWantsKeyboardFocus (true);
    setSize (W, H);
    refresh();
    startTimerHz (30);
}
EditorCanvas::~EditorCanvas() { stopTimer(); processor.preview.soloRegion = -1; }

void EditorCanvas::resized()
{
    menu.setBounds (30, 148, 60, 60);
    prev.setBounds (488, 150, 50, 56); star.setBounds (556, 150, 56, 56); presetName.setBounds (624, 150, 300, 56); next.setBounds (945, 150, 50, 56);
    int x = 22;
    auto place = [&x] (juce::Component& c, int w, int gap = 8) { c.setBounds (x, 246, w, 62); x += w + gap; };
    place (draw, 64); place (select, 58); place (move, 58); place (cut, 58); place (erase, 58, 14);
    place (live, 140, 14); place (clear, 136); place (undo, 52); place (redo, 52, 14); place (play, 100); place (repeat, 128);
    wave.setBounds (14, 324, W - 28, 464);
    for (int i = 0; i < kNumFx; ++i) tabs[i]->setBounds (20 + i * 146, 800, 140, 84);
    apply.setBounds (44, 1130, 270, 46); regionOn.setBounds (324, 1130, 178, 46);
    fxAmount.setBounds (188, 1186, 314, 30); regionDelete.setBounds (264, 932, 110, 40);
    playSel.setBounds (30, 1262, 250, 54); solo.setBounds (292, 1262, 240, 54); compare.setBounds (544, 1262, 230, 54);
    exportButton.setBounds (786, 1262, 240, 54);
    mix.setBounds (190, 1336, 340, 36); gain.setBounds (670, 1336, 356, 36); bpm.setBounds (190, 1386, 340, 36);
    buildPanel();
}

void EditorCanvas::paint (juce::Graphics& g)
{
    g.fillAll (ui::bg);
    ui::box (g, { 8, 16, W - 16.0f, H - 28.0f }, ui::bg, ui::line, 30, 2);
    ui::box (g, { 8, 124, W - 16.0f, 1326 }, juce::Colour (0xff0a0a0f), ui::line, 26, 2);
    g.setColour (ui::text);
    juce::Path chevron; chevron.startNewSubPath (36, 70); chevron.lineTo (49, 83); chevron.lineTo (36, 96);
    g.strokePath (chevron, juce::PathStrokeType (4));
    g.setFont (ui::font (33, true)); g.drawText ("EASY DRAW", 82, 62, 215, 44, juce::Justification::centredLeft);
    g.setColour (ui::dim); g.setFont (ui::font (26));
    g.drawText ("(" + (processor.isLive() ? juce::String ("entrada en vivo") : processor.sourceName) + ")", 302, 62, 450, 44, juce::Justification::centredLeft);
    if (processor.errorText.isNotEmpty())
    { g.setColour (juce::Colour (0xffff6b6b)); g.setFont (ui::font (18)); g.drawText (processor.errorText, 640, 62, 380, 44, juce::Justification::centredRight); }
    g.setColour (ui::text); g.setFont (ui::font (42, true)); g.drawText ("EASY", 128, 150, 118, 56, juce::Justification::centredLeft);
    g.setFont (ui::font (42)); g.drawText ("DRAW", 250, 150, 160, 56, juce::Justification::centredLeft);
    ui::box (g, { 480, 150, 524, 58 }, ui::card, ui::card, 29);
    g.setColour (ui::line); g.drawHorizontalLine (232, 10, W - 10.0f);

    // panel inferior
    const auto& info = fxInfo (wave.currentFx);
    const juce::Colour c (info.colour);
    ui::box (g, { 16, 898, W - 32.0f, 330 }, ui::panel, ui::line, 18, 2);
    g.setColour (ui::line); g.drawVerticalLine (520, 900, 1226);
    g.setColour (c); g.setFont (ui::font (37, true)); g.drawText (info.name, 50, 926, 330, 46, juce::Justification::centredLeft);
    g.setColour (ui::dim); g.setFont (ui::font (20)); g.setFont (ui::font (19)); g.drawFittedText (juce::String::fromUTF8 (info.description), 50, 976, 456, 56, juce::Justification::topLeft, 2, 1.0f);
    const auto& m = processor.model;
    juce::String where = juce::String::fromUTF8 ("Sin región: los controles fijan los valores de la próxima");
    if (auto* r = m.selected(); r != nullptr && r->type == wave.currentFx)
        where = juce::String::fromUTF8 ("Región ") + juce::String (r->start, 2) + " - " + juce::String (r->end, 2) + " s";
    else if (m.hasRange()) where = juce::String::fromUTF8 ("Selección ") + juce::String (m.rangeStart, 2) + " - " + juce::String (m.rangeEnd, 2) + " s";
    g.setColour (ui::text.withAlpha (0.75f)); g.setFont (ui::font (16)); g.drawText (where, 50, 1034, 460, 22, juce::Justification::centredLeft);
    g.setColour (ui::dim); g.drawText ("CANTIDAD EFECTO", 50, 1190, 140, 22, juce::Justification::centredLeft);

    g.setFont (ui::font (19, true));
    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto& spec = info.p[(size_t) knobParam[(size_t) i]];
        const auto b = knobs[i]->getBounds();
        g.setColour (ui::text); g.setFont (ui::font (knobs.size() > 4 ? 16.0f : 20.0f, true));
        g.drawText (juce::String::fromUTF8 (spec.name), b.getX() - 8, b.getBottom() + 2, b.getWidth() + 16, 20, juce::Justification::centred);
        const float v = shownValue (knobParam[(size_t) i]);
        g.setColour (ui::dim);
        g.drawText (juce::String (juce::roundToInt (v)) + spec.suffix, b.getX() - 8, b.getBottom() + 22, b.getWidth() + 16, 20, juce::Justification::centred);
    }

    g.setColour (ui::dim); g.setFont (ui::font (17, true));
    g.drawText ("DRY / WET", 40, 1342, 140, 24, juce::Justification::centredLeft);
    g.drawText ("SALIDA", 570, 1342, 90, 24, juce::Justification::centredLeft);
    g.drawText (processor.hasHostTempo() ? "TEMPO (DAW)" : "TEMPO BPM", 40, 1392, 140, 24, juce::Justification::centredLeft);
    g.setFont (ui::font (15));
    g.drawText ("Latencia: " + juce::String (1000.0 * processor.getLatencyNow() / processor.getEngineRate(), 1) + " ms",
                570, 1392, 450, 24, juce::Justification::centredLeft);
}

void EditorCanvas::beginParamEdit()
{
    if (auto* r = processor.model.selected(); r != nullptr && r->type == wave.currentFx) processor.model.beginEdit();
}

float EditorCanvas::shownValue (int i) const
{
    if (auto* r = processor.model.selected(); r != nullptr && r->type == wave.currentFx) return r->params[(size_t) i];
    return processor.model.defaults[(size_t) wave.currentFx][(size_t) i];
}

void EditorCanvas::setParamValue (int i, float v)
{
    auto& m = processor.model;
    if (auto* r = m.selected(); r != nullptr && r->type == wave.currentFx) { m.setParam (r->id, i, v); processor.rebuild(); }
    else m.defaults[(size_t) wave.currentFx][(size_t) i] = EffectRegion::limit (wave.currentFx, i, v);
    repaint();
}

void EditorCanvas::buildPanel()
{
    builtType = (int) wave.currentFx;
    knobs.clear(); choices.clear(); knobParam.clear(); choiceParam.clear(); choiceValue.clear();
    const auto& info = fxInfo (wave.currentFx);
    const juce::Colour c (info.colour);

    static const char* throwDiv[] { "LIBRE", "1/1", "1/2", "1/4", "1/8", "1/8.", "1/16" };
    static const char* stutterDiv[] { "1/2", "1/4", "1/8", "1/16", "1/32" };
    static const char* modes[] { "CORTO", "MEDIO", "LARGO" };
    auto addChoice = [&] (const juce::String& label, int param, int value, juce::Rectangle<int> bounds)
    {
        auto* b = choices.add (new ui::Pill (label));
        b->accent = c; b->fontSize = 16; b->setBounds (bounds); addAndMakeVisible (b);
        choiceParam.push_back (param); choiceValue.push_back (value);
        b->onClick = [this, param, value]
        {
            const bool toggle = wave.currentFx == FxType::Reverse && param == ReverseP::Invert;
            beginParamEdit();
            setParamValue (param, toggle ? (shownValue (param) > 0.5f ? 0.0f : 1.0f) : (float) value);
            refresh();
        };
    };

    for (int i = 0; i < info.numParams; ++i)
    {
        const auto& spec = info.p[(size_t) i];
        if (spec.choices == 0) { knobParam.push_back (i); continue; }
        if (wave.currentFx == FxType::Reverse && i == ReverseP::Length)
            for (int k = 0; k < 3; ++k) addChoice (modes[k], i, k, { 50 + k * 152, 1070, 138, 50 });
        else if (wave.currentFx == FxType::Reverse) addChoice ("INVERTIR", i, 1, { 388, 932, 114, 40 });
        else
            for (int k = 0; k < spec.choices; ++k)
            {
                const int w = 456 / spec.choices;
                addChoice (wave.currentFx == FxType::Throw ? throwDiv[k] : stutterDiv[k], i, k, { 46 + k * w, 1070, w - 4, 50 });
            }
    }

    const int n = (int) knobParam.size();
    const int cols = n <= 3 ? n : n <= 6 ? 3 : 4, rows = (n + cols - 1) / cols;
    const int cw = 508 / cols, size = rows == 1 ? 150 : cols == 4 ? 104 : 108;
    for (int k = 0; k < n; ++k)
    {
        auto* s = knobs.add (new juce::Slider());
        const int i = knobParam[(size_t) k];
        const auto& spec = info.p[(size_t) i];
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s->setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s->setColour (juce::Slider::rotarySliderFillColourId, c);
        s->setRange (spec.min, spec.max, 1);
        if (spec.max > 1000) s->setSkewFactorFromMidPoint (std::sqrt (juce::jmax (1.0f, spec.min) * spec.max));
        s->setValue (shownValue (i), juce::dontSendNotification);
        s->setDoubleClickReturnValue (true, spec.def);
        s->onDragStart = [this] { beginParamEdit(); };
        s->onValueChange = [this, s, i] { setParamValue (i, (float) s->getValue()); };
        const int y = rows == 1 ? 962 : 912 + (k / cols) * 156;
        s->setBounds (528 + (k % cols) * cw + (cw - size) / 2, y, size, size);
        addAndMakeVisible (s);
    }
}

void EditorCanvas::selectFx (FxType t)
{
    auto& m = processor.model;
    if (auto* r = m.selected(); r != nullptr && r->type != t)
    { m.rangeStart = r->start; m.rangeEnd = r->end; m.selectedId = -1; } // para apilar efectos
    wave.currentFx = t;
    refresh();
}

void EditorCanvas::applyToSelection()
{
    auto& m = processor.model;
    double a = m.rangeStart, b = m.rangeEnd;
    if (! m.hasRange())
    {
        auto* r = m.selected();
        if (r == nullptr) return;
        a = r->start; b = r->end;
    }
    m.beginEdit();
    if (m.add (wave.currentFx, a, b) < 0) processor.errorText = "Limite de regiones alcanzado";
    m.clearRange();
    changed();
}

void EditorCanvas::togglePlay()
{
    auto& pv = processor.preview;
    if (pv.playing) pv.stop();
    else
    {
        if (! pv.loop) pv.rangeActive = false;
        const double pos = pv.position.load();
        pv.play (pos >= processor.getDisplaySeconds() - 0.05 && ! processor.isLive() ? 0.0 : pos);
    }
    refresh();
}

void EditorCanvas::playSelection()
{
    auto& m = processor.model;
    double a, b;
    if (auto* r = m.selected())
    {
        a = r->start; b = r->end;
        if (r->type == FxType::Reverse) a -= ReverseProcessor::lengthSeconds (r->params.data(), processor.getBpm());
        if (r->type == FxType::Throw) b += ThrowProcessor::delaySeconds (r->params.data(), processor.getBpm()) * r->params[ThrowP::Repeats];
    }
    else if (m.hasRange()) { a = m.rangeStart; b = m.rangeEnd; }
    else return;
    processor.preview.playRange (a, b, processor.preview.loop);
    refresh();
}

void EditorCanvas::load (const juce::File& f)
{
    if (processor.isLive()) setParam (processor, "live", 0.0f);
    processor.loadFile (f);
    wave.showAll(); refresh();
}

void EditorCanvas::chooseFile (const juce::String& title, const juce::String& pattern, bool saving, std::function<void (juce::File)> done)
{
    chooser = std::make_unique<juce::FileChooser> (title, juce::File(), pattern);
    const int flags = juce::FileBrowserComponent::canSelectFiles
        | (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting : juce::FileBrowserComponent::openMode);
    chooser->launchAsync (flags, [done] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) done (fc.getResult()); });
}

void EditorCanvas::showMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Importar audio...");
    m.addItem (2, "Guardar preset...");
    m.addItem (3, "Cargar preset...");
    m.addItem (4, "Exportar WAV procesado...");
    m.addSeparator();
    m.addItem (5, "Ver todo el audio");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menu), [safe = juce::Component::SafePointer<EditorCanvas> (this)] (int r)
    {
        if (safe == nullptr) return;
        auto& self = *safe;
        if (r == 1) self.chooseFile ("Importar audio", "*.wav;*.aif;*.aiff;*.mp3", false, [&self] (juce::File f) { self.load (f); });
        if (r == 2) self.chooseFile ("Guardar preset", "*.easydraw", true, [&self] (juce::File f)
            { if (self.processor.presets.save (f.withFileExtension ("easydraw"))) self.processor.presets.currentName = f.getFileNameWithoutExtension(); self.refresh(); });
        if (r == 3) self.chooseFile ("Cargar preset", "*.easydraw", false, [&self] (juce::File f)
            { if (! self.processor.presets.load (f)) self.processor.errorText = "Preset no valido"; self.refresh(); });
        if (r == 4) self.exportButton.triggerClick();
        if (r == 5) self.wave.showAll();
    });
}

bool EditorCanvas::keyPressed (const juce::KeyPress& k)
{
    auto& m = processor.model;
    if (k == juce::KeyPress::spaceKey) { togglePlay(); return true; }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && m.selectedId >= 0) { regionDelete.triggerClick(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { undo.triggerClick(); return true; }
    if (k == juce::KeyPress ('y', juce::ModifierKeys::commandModifier, 0)
        || k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)) { redo.triggerClick(); return true; }
    return false;
}

void EditorCanvas::changed() { processor.errorText = {}; processor.rebuild(); refresh(); }

void EditorCanvas::refresh()
{
    auto& m = processor.model;
    if (auto* r = m.selected()) wave.currentFx = r->type;
    draw.setToggleState (wave.tool == Tool::Draw, juce::dontSendNotification);
    select.setToggleState (wave.tool == Tool::Select, juce::dontSendNotification);
    move.setToggleState (wave.tool == Tool::Move, juce::dontSendNotification);
    cut.setToggleState (wave.tool == Tool::Cut, juce::dontSendNotification);
    erase.setToggleState (wave.tool == Tool::Erase, juce::dontSendNotification);
    const bool isLive = processor.isLive();
    live.accent = ui::green; live.setToggleState (isLive, juce::dontSendNotification);
    const bool playing = processor.preview.playing;
    play.icon = playing ? ui::Icon::Stop : ui::Icon::Play; play.setButtonText (playing ? "STOP" : "PLAY");
    repeat.setToggleState (processor.preview.loop, juce::dontSendNotification);
    presetName.setButtonText (processor.presets.currentName);
    star.setToggleState (processor.presets.isFavourite (processor.presets.currentName), juce::dontSendNotification);
    for (int f = 0; f < kNumFx; ++f)
    {
        auto* t = tabs[f];
        t->zones = m.count ((FxType) f);
        t->enabled = processor.params.getRawParameterValue (juce::String (fxInfo ((FxType) f).id) + "_on")->load() > 0.5f;
        t->setToggleState ((int) wave.currentFx == f, juce::dontSendNotification);
        t->repaint();
    }
    if (builtType != (int) wave.currentFx) buildPanel();
    const auto* r = m.selected();
    for (int i = 0; i < knobs.size(); ++i)
        if (! knobs[i]->isMouseButtonDown()) knobs[i]->setValue (shownValue (knobParam[(size_t) i]), juce::dontSendNotification);
    for (int i = 0; i < choices.size(); ++i)
        choices[i]->setToggleState (juce::roundToInt (shownValue (choiceParam[(size_t) i])) == choiceValue[(size_t) i], juce::dontSendNotification);
    apply.setEnabled (m.hasRange() || r != nullptr);
    regionOn.setEnabled (r != nullptr);
    regionOn.accent = juce::Colour (fxInfo (wave.currentFx).colour);
    regionOn.setToggleState (r != nullptr && r->enabled, juce::dontSendNotification);
    regionDelete.setVisible (r != nullptr);
    playSel.setEnabled (! isLive && (r != nullptr || m.hasRange()));
    solo.setEnabled (r != nullptr || processor.preview.soloRegion >= 0);
    if (processor.preview.soloRegion >= 0 && m.find (processor.preview.soloRegion) == nullptr) processor.preview.soloRegion = -1;
    solo.setToggleState (processor.preview.soloRegion >= 0, juce::dontSendNotification);
    compare.setToggleState (processor.params.getRawParameterValue ("compare")->load() > 0.5f, juce::dontSendNotification);
    auto sync = [this] (juce::Slider& s, const juce::String& id)
    { if (! s.isMouseButtonDown()) s.setValue (processor.params.getRawParameterValue (id)->load(), juce::dontSendNotification); };
    sync (fxAmount, juce::String (fxInfo (wave.currentFx).id) + "_mix"); sync (mix, "mix"); sync (gain, "gain"); sync (bpm, "bpm");
    bpm.setEnabled (! processor.hasHostTempo());
    repaint(); wave.repaint();
}

void EditorCanvas::timerCallback()
{
    if (processor.preview.playing || processor.isLive()) wave.tick();
    if (++ticks % 8 == 0) refresh(); // automatizacion, preset o estado cambiados desde el DAW
}

EasyDrawEditor::EasyDrawEditor (EasyDrawProcessor& p) : AudioProcessorEditor (p), canvas (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (canvas);
    setResizable (true, true);
    setResizeLimits (475, 670, 1056, 1489);
    getConstrainer()->setFixedAspectRatio ((double) EditorCanvas::W / EditorCanvas::H);
    setSize (600, 846);
}
EasyDrawEditor::~EasyDrawEditor() { setLookAndFeel (nullptr); }
void EasyDrawEditor::resized() { canvas.setTransform (juce::AffineTransform::scale ((float) getWidth() / EditorCanvas::W)); }
bool EasyDrawEditor::isInterestedInFileDrag (const juce::StringArray& f)
{
    return f.size() == 1 && juce::File (f[0]).hasFileExtension ("wav;aif;aiff;mp3;flac;ogg");
}
void EasyDrawEditor::filesDropped (const juce::StringArray& f, int, int) { canvas.load (juce::File (f[0])); }
