#pragma once
#include <JuceHeader.h>

namespace ui
{
const juce::Colour bg (0xff08080b), panel (0xff0f0f15), card (0xff14141d), line (0xff2a2a38),
                   text (0xffe9e9f4), dim (0xff9a9ac0), violet (0xff9d86f5), blue (0xff36a8ff), green (0xff4be38a),
                   wave (0xffa9a6d6);

inline juce::Font font (float h, bool bold = false) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
inline void box (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour border, float radius = 14, float w = 1.5f)
{
    g.setColour (fill); g.fillRoundedRectangle (r, radius);
    g.setColour (border); g.drawRoundedRectangle (r, radius, w);
}

enum class Icon { None, Pencil, Cursor, Move, Cut, Erase, Undo, Redo, Play, Stop, Repeat, Clear, Dot, Menu, Left, Right, Star };

inline juce::Path iconPath (Icon i) // caja 24x24, se dibuja con trazo
{
    juce::Path p;
    switch (i)
    {
        case Icon::Pencil: p.startNewSubPath (4, 20); p.lineTo (5, 15); p.lineTo (16, 4); p.lineTo (20, 8); p.lineTo (9, 19); p.closeSubPath(); break;
        case Icon::Cursor: p.startNewSubPath (6, 3); p.lineTo (19, 14); p.lineTo (13, 14); p.lineTo (16, 21); p.lineTo (13, 22); p.lineTo (10, 15); p.lineTo (6, 19); p.closeSubPath(); break;
        case Icon::Move:   p.addArrow ({ 12, 12, 12, 2 }, 1.0f, 6, 4); p.addArrow ({ 12, 12, 12, 22 }, 1.0f, 6, 4);
                           p.addArrow ({ 12, 12, 2, 12 }, 1.0f, 6, 4); p.addArrow ({ 12, 12, 22, 12 }, 1.0f, 6, 4); break;
        case Icon::Cut:    p.addEllipse (3, 3, 6, 6); p.addEllipse (3, 15, 6, 6); p.startNewSubPath (8, 8); p.lineTo (21, 19); p.startNewSubPath (8, 16); p.lineTo (21, 5); break;
        case Icon::Erase:  p.startNewSubPath (3, 15); p.lineTo (13, 5); p.lineTo (21, 13); p.lineTo (15, 19); p.lineTo (7, 19); p.closeSubPath(); p.startNewSubPath (8, 10); p.lineTo (16, 18); break;
        case Icon::Undo:   p.startNewSubPath (9, 4); p.lineTo (4, 9); p.lineTo (9, 14); p.startNewSubPath (4, 9); p.lineTo (15, 9); p.cubicTo (22, 9, 22, 20, 14, 20); break;
        case Icon::Redo:   p.startNewSubPath (15, 4); p.lineTo (20, 9); p.lineTo (15, 14); p.startNewSubPath (20, 9); p.lineTo (9, 9); p.cubicTo (2, 9, 2, 20, 10, 20); break;
        case Icon::Play:   p.addTriangle (6, 4, 6, 20, 20, 12); break;
        case Icon::Stop:   p.addRectangle (6, 6, 12, 12); break;
        case Icon::Repeat: p.startNewSubPath (4, 12); p.lineTo (4, 7); p.lineTo (19, 7); p.startNewSubPath (16, 3); p.lineTo (20, 7); p.lineTo (16, 11);
                           p.startNewSubPath (20, 12); p.lineTo (20, 17); p.lineTo (5, 17); p.startNewSubPath (8, 13); p.lineTo (4, 17); p.lineTo (8, 21); break;
        case Icon::Clear:  p.addCentredArc (12, 12, 8, 8, 0, -1.0f, 4.2f, true); p.startNewSubPath (3, 3); p.lineTo (5, 9); p.lineTo (11, 7); break;
        case Icon::Menu:   for (float y : { 6.0f, 12.0f, 18.0f }) { p.startNewSubPath (3, y); p.lineTo (21, y); } break;
        case Icon::Left:   p.addTriangle (16, 5, 16, 19, 7, 12); break;
        case Icon::Right:  p.addTriangle (8, 5, 8, 19, 17, 12); break;
        case Icon::Star:   p.addStar ({ 12, 12 }, 5, 4.5f, 10.5f); break;
        case Icon::Dot:    p.addEllipse (6, 6, 12, 12); break;
        case Icon::None:   break;
    }
    return p;
}

struct Pill : juce::Button
{
    Pill (const juce::String& label, Icon i = Icon::None) : juce::Button (label), icon (i) { setButtonText (label); }
    Icon icon; juce::Colour accent = violet, textColour = ui::text; bool showText = true, flat = false; float fontSize = 19;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.5f);
        const bool on = getToggleState();
        if (! flat)
            box (g, r, on ? accent : card.brighter (over ? 0.12f : 0.0f).darker (down ? 0.3f : 0.0f), on ? accent.brighter (0.3f) : line, 12);
        const auto col = (on && ! flat ? juce::Colour (0xff0b0b14) : textColour).withMultipliedAlpha (isEnabled() ? 1.0f : 0.35f);
        g.setColour (col);
        const auto f = font (fontSize, true);
        const float tw = showText ? juce::GlyphArrangement::getStringWidth (f, getButtonText()) : 0.0f;
        const float iw = icon == Icon::None ? 0.0f : 24.0f, gap = (iw > 0 && tw > 0) ? 8.0f : 0.0f;
        float x = r.getCentreX() - (tw + iw + gap) / 2;
        if (iw > 0)
        {
            auto p = iconPath (icon);
            p.applyTransform (juce::AffineTransform::translation (x, r.getCentreY() - 12));
            if (icon == Icon::Dot) { g.setColour (green.withMultipliedAlpha (on || flat ? 1.0f : 0.8f)); g.fillPath (p); g.setColour (col); }
            else if (icon == Icon::Left || icon == Icon::Right || icon == Icon::Play || icon == Icon::Stop) g.fillPath (p);
            else { if (icon == Icon::Star && on) g.fillPath (p); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            x += iw + gap;
        }
        if (showText) { g.setFont (f); g.drawText (getButtonText(), juce::Rectangle<float> (x, r.getY(), tw + 2, r.getHeight()), juce::Justification::centredLeft, false); }
    }
};

struct Look : juce::LookAndFeel_V4
{
    Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, card);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, violet.darker (0.4f));
        setColour (juce::Slider::textBoxTextColourId, text);
    }
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto b = juce::Rectangle<int> (x, y, w, h).toFloat();
        const float R = juce::jmin (b.getWidth(), b.getHeight()) / 2 - 3, cx = b.getCentreX(), cy = b.getCentreY();
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
        for (int i = 0; i <= 14; ++i)
        {
            const float t = (float) i / 14, a = a0 + t * (a1 - a0);
            g.setColour (t <= pos + 0.001f ? accent : line);
            g.fillEllipse (cx + std::sin (a) * R - 2.6f, cy - std::cos (a) * R - 2.6f, 5.2f, 5.2f);
        }
        const float r = R * 0.73f;
        g.setColour (juce::Colour (0xff05050a)); g.fillEllipse (cx - r - 3, cy - r - 1, 2 * r + 6, 2 * r + 7);
        g.setColour (accent.withAlpha (0.55f)); g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 2.0f);
        const float m = r * 0.82f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9dbe2), cx - m, cy - m, juce::Colour (0xff5a5d68), cx + m, cy + m, false));
        g.fillEllipse (cx - m, cy - m, 2 * m, 2 * m);
        const float a = a0 + pos * (a1 - a0), dx = std::sin (a), dy = -std::cos (a);
        g.setColour (juce::Colour (0xff101018)); g.drawLine (cx + dx * m * 0.2f, cy + dy * m * 0.2f, cx + dx * m * 0.9f, cy + dy * m * 0.9f, 4.0f);
        g.setColour (juce::Colours::white);     g.drawLine (cx + dx * m * 0.9f, cy + dy * m * 0.9f, cx + dx * r, cy + dy * r, 4.0f);
    }
};
}
