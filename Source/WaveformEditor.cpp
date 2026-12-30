#include "WaveformEditor.h"

static constexpr int peakStep = 128;

void WaveformEditor::updatePeaks()
{
    const auto b = processor.getDisplayBuffer();
    const auto version = processor.getDisplayVersion();
    if (version == peaksVersion && peaksLive == processor.isLive() && ! (b != nullptr && peaks.empty())) return;
    peaksVersion = version; peaksLive = processor.isLive();
    peaks.clear();
    if (b == nullptr) return;
    const int n = (int) juce::jmin ((double) b->getNumSamples(), processor.getDisplaySeconds() * processor.getEngineRate());
    peaks.reserve ((size_t) (n / peakStep + 1));
    for (int i = 0; i < n; i += peakStep)
    {
        const auto r = b->findMinMax (0, i, juce::jmin (peakStep, n - i));
        const auto q = b->findMinMax (juce::jmin (1, b->getNumChannels() - 1), i, juce::jmin (peakStep, n - i));
        peaks.push_back ({ juce::jmin (r.getStart(), q.getStart()), juce::jmax (r.getEnd(), q.getEnd()) });
    }
}

void WaveformEditor::drawWave (juce::Graphics& g, juce::Rectangle<float> a, double from, double len, juce::Colour c) const
{
    if (peaks.empty()) return;
    const double perSecond = processor.getEngineRate() / peakStep;
    g.setColour (c);
    for (float x = 0; x < a.getWidth(); x += 1.5f)
    {
        const int i0 = (int) ((from + len * x / a.getWidth()) * perSecond);
        const int i1 = juce::jmax (i0 + 1, (int) ((from + len * (x + 1.5f) / a.getWidth()) * perSecond));
        if (i0 >= (int) peaks.size()) break;
        float lo = 0, hi = 0;
        for (int i = juce::jmax (0, i0); i < juce::jmin (i1, (int) peaks.size()); ++i)
        { lo = juce::jmin (lo, peaks[(size_t) i].first); hi = juce::jmax (hi, peaks[(size_t) i].second); }
        const float mid = a.getCentreY(), h = a.getHeight() * 0.48f;
        g.fillRect (a.getX() + x, mid - juce::jmin (1.0f, hi) * h, 1.2f, juce::jmax (1.0f, (juce::jmin (1.0f, hi) - juce::jmax (-1.0f, lo)) * h));
    }
}

float WaveformEditor::laneY (size_t index) const // carril libre para regiones superpuestas
{
    const auto& rs = processor.model.getRegions();
    std::vector<int> lane (rs.size(), 0);
    for (size_t i = 0; i <= index; ++i)
        for (bool moved = true; moved;)
        {
            moved = false;
            for (size_t j = 0; j < i; ++j)
                if (lane[j] == lane[i] && rs[j].start < rs[i].end && rs[i].start < rs[j].end) { ++lane[i]; moved = true; }
        }
    return waveArea().getBottom() - 10.0f - 11.0f * (float) juce::jmin (lane[index], 6);
}

void WaveformEditor::paint (juce::Graphics& g)
{
    updatePeaks(); clampView();
    ui::box (g, getLocalBounds().toFloat().reduced (1), juce::Colour (0xff040406), ui::line, 18, 2);
    const auto w = waveArea(), o = overviewArea();
    const double bar = 240.0 / processor.getBpm(), len = length();

    // regla en compases
    int every = 1; while (len / (bar * every) > 9) every *= 2;
    double sub = bar * every / 4;
    g.setFont (ui::font (19));
    for (double t = std::floor (viewStart / sub) * sub; t <= viewStart + len; t += sub)
    {
        if (t < viewStart) continue;
        const float x = xFor (t);
        const bool isBar = std::abs (t / (bar * every) - std::round (t / (bar * every))) < 1.0e-6;
        g.setColour (ui::line.withAlpha (isBar ? 1.0f : 0.45f));
        g.drawVerticalLine ((int) x, w.getY(), w.getBottom());
        if (isBar) { g.setColour (ui::dim); g.drawText (juce::String ((int) std::round (t / bar) + 1), juce::Rectangle<float> (x - 30, 12, 60, 24), juce::Justification::centred); }
    }
    g.setColour (ui::line); g.drawHorizontalLine ((int) w.getY(), w.getX(), w.getRight()); g.drawHorizontalLine ((int) w.getBottom(), w.getX(), w.getRight());
    drawWave (g, w, viewStart, len, ui::wave);

    if (peaks.empty())
    {
        g.setColour (ui::dim); g.setFont (ui::font (22));
        g.drawFittedText (juce::String::fromUTF8 (processor.isLive() ? "EN VIVO: reproduce tu DAW (o pulsa PLAY) para capturar la voz"
                                             : "Arrastra aquí un WAV, AIFF o MP3\no usa el menú para importarlo"),
                          w.toNearestInt().reduced (20), juce::Justification::centred, 3);
    }

    const auto& m = processor.model;
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (w.toNearestInt().expanded (10));
        const auto& rs = m.getRegions();
        for (size_t i = 0; i < rs.size(); ++i)
        {
            const auto& r = rs[i];
            const float x0 = xFor (r.start), x1 = xFor (r.end);
            const bool sel = r.id == m.selectedId;
            const auto c = juce::Colour (fxInfo (r.type).colour).withMultipliedSaturation (r.enabled ? 1.0f : 0.1f);
            const juce::Rectangle<float> area (x0, w.getY(), juce::jmax (2.0f, x1 - x0), w.getHeight());
            g.setColour (c.withAlpha (sel ? 0.28f : 0.17f)); g.fillRect (area);
            {
                juce::Graphics::ScopedSaveState s2 (g);
                g.reduceClipRegion (area.toNearestInt());
                drawWave (g, w, viewStart, len, c.withAlpha (0.85f));
            }
            if (r.type == FxType::Reverse)
            {
                const float xs = xFor (r.start - ReverseProcessor::lengthSeconds (r.params.data(), processor.getBpm()));
                juce::Path t; t.addTriangle (xs, w.getCentreY(), x0, w.getCentreY() - 70, x0, w.getCentreY() + 70);
                g.setColour (c.withAlpha (0.18f)); g.fillPath (t);
            }
            g.setColour (c);
            g.fillRect (x0, w.getY(), area.getWidth(), 4.0f);
            g.fillRoundedRectangle (x0, laneY (i), area.getWidth(), 8.0f, 3.0f);
            if (sel)
            {
                g.drawRect (area, 2.0f);
                for (float x : { x0, x1 })
                    for (float y : { w.getY() + 8, w.getBottom() - 8 })
                    {
                        g.setColour (juce::Colours::white); g.fillEllipse (x - 9, y - 9, 18, 18);
                        g.setColour (c); g.drawEllipse (x - 9, y - 9, 18, 18, 3);
                    }
            }
        }
        if (m.hasRange())
        {
            const float x0 = xFor (m.rangeStart), x1 = xFor (m.rangeEnd);
            g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (x0, w.getY(), x1 - x0, w.getHeight());
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            const float dashes[] { 6, 4 };
            for (float x : { x0, x1 }) g.drawDashedLine ({ x, w.getY(), x, w.getBottom() }, dashes, 2, 1.5f);
        }
    }

    const double cur = processor.getCursorSeconds();
    if (cur >= viewStart && cur <= viewStart + len)
    {
        const float x = xFor (cur);
        g.setColour (juce::Colours::white); g.fillRect (x - 1, 36.0f, 2.0f, w.getBottom() - 20);
        juce::Path t; t.addTriangle (x - 13, 16, x + 13, 16, x, 40); g.fillPath (t);
    }

    drawWave (g, o, 0, total(), ui::wave.withAlpha (0.75f));
    for (auto& r : m.getRegions())
    {
        g.setColour (juce::Colour (fxInfo (r.type).colour));
        g.fillRect (o.getX() + (float) (r.start / total()) * o.getWidth(), o.getBottom() - 3,
                    juce::jmax (2.0f, (float) ((r.end - r.start) / total()) * o.getWidth()), 3.0f);
    }
    const juce::Rectangle<float> view (o.getX() + (float) (viewStart / total()) * o.getWidth(), o.getY(),
                                       (float) (len / total()) * o.getWidth(), o.getHeight());
    g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRect (view);
    g.setColour (ui::text.withAlpha (0.8f)); g.drawRect (view, 1.5f);
}

WaveformEditor::Drag WaveformEditor::handleAt (juce::Point<float> p) const
{
    if (auto* r = processor.model.selected())
    {
        if (std::abs (p.x - xFor (r->start)) < 11) return Drag::ResizeStart;
        if (std::abs (p.x - xFor (r->end)) < 11) return Drag::ResizeEnd;
    }
    return Drag::None;
}

int WaveformEditor::regionAt (juce::Point<float> p) const
{
    const auto& rs = processor.model.getRegions();
    auto inside = [&] (const EffectRegion& r) { return p.x >= xFor (r.start) && p.x <= juce::jmax (xFor (r.end), xFor (r.start) + 6); };
    for (size_t i = 0; i < rs.size(); ++i)            // 1) barra de carril
        if (inside (rs[i]) && p.y >= laneY (i) - 1 && p.y <= laneY (i) + 9) return rs[i].id;
    if (auto* s = processor.model.selected()) if (inside (*s)) return s->id;
    for (auto it = rs.rbegin(); it != rs.rend(); ++it) if (it->type == currentFx && inside (*it)) return it->id;
    for (auto it = rs.rbegin(); it != rs.rend(); ++it) if (inside (*it)) return it->id;
    return -1;
}

void WaveformEditor::mouseDown (const juce::MouseEvent& e)
{
    auto& m = processor.model;
    const auto p = e.position;
    const double t = timeFor (p.x);
    drag = Drag::None; dragId = -1; undoPushed = false; anchor = t;
    if (overviewArea().contains (p)) { drag = Drag::Pan; mouseDrag (e); return; }
    if (p.y < waveArea().getY())     { drag = Drag::Seek; mouseDrag (e); return; }
    if (! waveArea().contains (p) || processor.getDisplayBuffer() == nullptr) return;

    const auto handle = handleAt (p);
    const int hit = regionAt (p);
    if (tool == Tool::Erase)
    {
        if (hit >= 0) { m.beginEdit(); m.remove (hit); changed(); }
        return;
    }
    if (tool == Tool::Cut)
    {
        if (auto* r = m.find (hit))
            if (t - r->start > SelectionManager::minLength && r->end - t > SelectionManager::minLength)
            { m.beginEdit(); m.split (hit, t); changed(); }
        return;
    }
    if (handle != Drag::None) { drag = handle; dragId = m.selectedId; }
    else if (tool == Tool::Draw) { drag = Drag::Create; m.selectedId = -1; m.clearRange(); }
    else if (hit >= 0)
    {
        drag = Drag::MoveRegion; dragId = m.selectedId = hit; m.clearRange();
        if (tool == Tool::Select) drag = Drag::None; // seleccionar no desplaza
    }
    else if (tool == Tool::Select) { drag = Drag::Range; m.selectedId = -1; m.clearRange(); }
    else m.selectedId = -1;

    if (auto* r = m.find (dragId >= 0 ? dragId : m.selectedId))
    {
        grabStart = r->start; grabEnd = r->end; currentFx = r->type;
    }
    changed();
}

void WaveformEditor::mouseDrag (const juce::MouseEvent& e)
{
    auto& m = processor.model;
    const double t = timeFor (e.position.x);
    auto push = [&] { if (! undoPushed) { m.beginEdit(); undoPushed = true; } };
    switch (drag)
    {
        case Drag::Pan:
            viewStart = (e.position.x - overviewArea().getX()) / overviewArea().getWidth() * total() - length() / 2;
            clampView(); break;
        case Drag::Seek:
            processor.preview.clearRange(); processor.preview.position = t;
            if (processor.preview.playing) processor.preview.play (t);
            else ++processor.preview.seekCounter;
            break;
        case Drag::Range: m.rangeStart = juce::jmin (anchor, t); m.rangeEnd = juce::jmax (anchor, t); break;
        case Drag::Create:
            if (std::abs (xFor (t) - xFor (anchor)) < 4 && dragId < 0) break;
            if (dragId < 0) { push(); dragId = m.add (currentFx, anchor, t); }
            else m.setTimes (dragId, juce::jmin (anchor, t), juce::jmax (anchor, t));
            break;
        case Drag::ResizeStart: push(); m.setTimes (dragId, juce::jmin (t, grabEnd - SelectionManager::minLength), grabEnd); break;
        case Drag::ResizeEnd:   push(); m.setTimes (dragId, grabStart, juce::jmax (t, grabStart + SelectionManager::minLength)); break;
        case Drag::MoveRegion:
        {
            if (std::abs (e.getDistanceFromDragStartX()) < 3 && ! undoPushed) break;
            push();
            const double len = grabEnd - grabStart, s = juce::jlimit (0.0, juce::jmax (0.0, total() - len), grabStart + t - anchor);
            m.setTimes (dragId, s, s + len);
            break;
        }
        case Drag::None: break;
    }
    repaint();
}

void WaveformEditor::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Drag::Create && dragId < 0 && ! e.mouseWasDraggedSinceMouseDown())
    {
        const int hit = regionAt (e.position);       // un clic con el lapiz selecciona
        if (hit >= 0) { processor.model.selectedId = hit; currentFx = processor.model.find (hit)->type; }
    }
    drag = Drag::None;
    changed();
}

void WaveformEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (overviewArea().contains (e.position)) showAll();
}

void WaveformEditor::mouseMove (const juce::MouseEvent& e)
{
    using C = juce::MouseCursor;
    if (! waveArea().contains (e.position)) setMouseCursor (C::NormalCursor);
    else if (handleAt (e.position) != Drag::None && tool != Tool::Cut && tool != Tool::Erase) setMouseCursor (C::LeftRightResizeCursor);
    else setMouseCursor (tool == Tool::Draw ? C::CrosshairCursor : tool == Tool::Move ? C::DraggingHandCursor
                         : tool == Tool::Cut ? C::IBeamCursor : tool == Tool::Erase ? C::PointingHandCursor : C::NormalCursor);
}

void WaveformEditor::zoom (double factor, double around)
{
    const double old = length(), next = juce::jlimit (juce::jmin (0.2, total()), total(), old * factor);
    viewStart = around - (around - viewStart) * next / old;
    viewLen = next;
    clampView(); repaint();
}

void WaveformEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        viewStart -= (std::abs (w.deltaX) > 0 ? w.deltaX : w.deltaY) * length() * 0.5;
        clampView(); repaint();
    }
    else zoom (std::pow (0.6, w.deltaY * 2.0), timeFor (e.position.x));
}

void WaveformEditor::tick()
{
    const double cur = processor.getCursorSeconds();
    if (processor.preview.playing && drag == Drag::None && (cur < viewStart || cur > viewStart + length()))
    { viewStart = cur - length() * 0.05; clampView(); }
    repaint();
}
