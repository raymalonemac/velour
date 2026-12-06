// Velour — light neumorphism look & feel
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Neu
{
    // palette: soft cool-grey surface, teal -> violet accent
    inline const juce::Colour bg        { 0xffe4e9f1 };
    inline const juce::Colour bgDeep    { 0xffdbe1eb }; // inset surfaces
    inline const juce::Colour shadow    { 0xffa3b1c6 };
    inline const juce::Colour light     { 0xffffffff };
    inline const juce::Colour groove    { 0xffcdd5e2 };
    inline const juce::Colour text      { 0xff5a6478 };
    inline const juce::Colour textSoft  { 0xff8b95a8 };
    inline const juce::Colour teal      { 0xff14b8a6 };
    inline const juce::Colour turquoise { 0xff2dd4bf };
    inline const juce::Colour violet    { 0xff8b5cf6 };

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    // Soft "raised" element: dark shadow bottom-right, light shadow top-left.
    inline void drawRaised (juce::Graphics& g, const juce::Path& p, int blur = 16, int dist = 7)
    {
        juce::DropShadow (shadow.withAlpha (0.55f), blur, { dist, dist }).drawForPath (g, p);
        juce::DropShadow (light.withAlpha (0.95f), blur, { -dist, -dist }).drawForPath (g, p);
        const auto b = p.getBounds();
        g.setGradientFill (juce::ColourGradient (bg.brighter (0.03f), b.getTopLeft(),
                                                 bg.darker (0.03f), b.getBottomRight(), false));
        g.fillPath (p);
    }

    // Soft "pressed in" element: inner shadows on the inside edges.
    inline void drawInset (juce::Graphics& g, const juce::Path& p, int blur = 12, int dist = 5)
    {
        g.setColour (bgDeep);
        g.fillPath (p);

        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (p);

        juce::Path frame;
        frame.addRectangle (p.getBounds().expanded (60.0f));
        frame.addPath (p);
        frame.setUsingNonZeroWinding (false);

        juce::DropShadow (shadow.withAlpha (0.6f), blur, { dist, dist }).drawForPath (g, frame);
        juce::DropShadow (light.withAlpha (0.9f), blur, { -dist, -dist }).drawForPath (g, frame);
    }

    inline juce::Path roundRect (juce::Rectangle<float> r, float corner)
    {
        juce::Path p;
        p.addRoundedRectangle (r, corner);
        return p;
    }

    inline juce::ColourGradient accentGradient (juce::Rectangle<float> r)
    {
        return juce::ColourGradient (teal, r.getBottomLeft(), violet, r.getTopRight(), false);
    }
}

class NeuLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NeuLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, Neu::bg);
        setColour (juce::PopupMenu::textColourId, Neu::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Neu::teal.withAlpha (0.18f));
        setColour (juce::PopupMenu::highlightedTextColourId, Neu::text.darker (0.4f));
        setColour (juce::TooltipWindow::backgroundColourId, Neu::bg);
        setColour (juce::TooltipWindow::textColourId, Neu::text);
        setColour (juce::TooltipWindow::outlineColourId, Neu::shadow.withAlpha (0.4f));
    }

    // Knob = groove ring + gradient value arc + raised cap with an accent dot.
    // Value text is drawn under the knob. Set slider.getProperties()["bipolar"] = true
    // for arcs that start at 12 o'clock.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider& s) override
    {
        const float textH = 18.0f;
        auto area  = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h - textH);
        const float d = juce::jmin (area.getWidth(), area.getHeight());
        auto knob  = area.withSizeKeepingCentre (d, d).reduced (4.0f);
        const auto c = knob.getCentre();
        const float r = knob.getWidth() * 0.5f;
        const float ang = a0 + pos * (a1 - a0);
        const float ringW = juce::jmax (3.0f, r * 0.09f);
        const float ringR = r - ringW;

        // groove
        juce::Path track;
        track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, a0, a1, true);
        g.setColour (Neu::groove);
        g.strokePath (track, juce::PathStrokeType (ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // value arc
        const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        if (std::abs (ang - from) > 0.01f)
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
            g.setGradientFill (Neu::accentGradient (knob));
            g.strokePath (arc, juce::PathStrokeType (ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // raised cap
        const float capR = ringR - ringW * 2.2f;
        juce::Path cap;
        cap.addEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
        Neu::drawRaised (g, cap, juce::roundToInt (capR * 0.45f), juce::jmax (2, juce::roundToInt (capR * 0.14f)));

        g.setColour (Neu::light.withAlpha (0.7f));
        g.drawEllipse (cap.getBounds().reduced (0.5f), 1.0f);

        // indicator dot
        const float dotR = juce::jmax (2.5f, capR * 0.09f);
        const auto dot = c.getPointOnCircumference (capR * 0.72f, ang);
        g.setColour (s.isEnabled() ? Neu::teal.interpolatedWith (Neu::violet, pos) : Neu::textSoft);
        g.fillEllipse (dot.x - dotR, dot.y - dotR, dotR * 2.0f, dotR * 2.0f);

        // value
        g.setColour (s.isMouseOverOrDragging() ? Neu::text.darker (0.3f) : Neu::text);
        g.setFont (Neu::font (12.5f));
        g.drawText (s.getTextFromValue (s.getValue()),
                    juce::Rectangle<float> ((float) x, (float) (y + h) - textH, (float) w, textH),
                    juce::Justification::centred);
    }

    // Toggle pill: raised when off, pressed-in with accent text when on.
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool over, bool down) override
    {
        if ((bool) b.getProperties().getWithDefault ("flat", false))
        {
            if (over || down)
            {
                g.setColour (Neu::light.withAlpha (down ? 0.2f : 0.35f));
                g.fillRoundedRectangle (b.getLocalBounds().toFloat().reduced (4.0f, 10.0f), 14.0f);
            }
            return;
        }

        auto r = b.getLocalBounds().toFloat().reduced (8.0f);
        auto p = Neu::roundRect (r, r.getHeight() * 0.5f);

        if (b.getToggleState() || down)
            Neu::drawInset (g, p, 8, 3);
        else
            Neu::drawRaised (g, p, 10, 4);

        if (over)
        {
            g.setColour (Neu::light.withAlpha (0.25f));
            g.fillPath (p);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().reduced (8);
        if ((bool) b.getProperties().getWithDefault ("flat", false))
        {
            g.setFont (Neu::font (14.0f, b.getButtonText().length() > 1));
            g.setColour (Neu::text);
            g.drawText (b.getButtonText(), r, juce::Justification::centred);
            return;
        }
        g.setFont (Neu::font (11.5f, true).withExtraKerningFactor (0.12f));
        g.setColour (b.getToggleState() ? ((bool) b.getProperties().getWithDefault ("warn", false) ? Neu::violet : Neu::teal) : Neu::textSoft);
        g.drawText (b.getButtonText(), r, juce::Justification::centred);
    }

    juce::Font getPopupMenuFont() override { return Neu::font (14.0f); }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (Neu::bg);
        g.setColour (Neu::shadow.withAlpha (0.35f));
        g.drawRect (0, 0, w, h);
    }
};
