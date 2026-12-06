// Velour — live spectrum + gain-reduction display with draggable Lo/Hi limits
#pragma once

#include "NeuLookAndFeel.h"
#include "../PluginProcessor.h"

class SpectrumDisplay : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumDisplay (VelourProcessor& p) : proc (p)
    {
        setOpaque (false);
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = plotArea();
        const float baseY = r.getY() + r.getHeight() * 0.36f;
        const float redH  = r.getBottom() - 14.0f - baseY;

        // frequency grid
        g.setFont (Neu::font (10.0f));
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float x = xForHz (f);
            g.setColour (Neu::shadow.withAlpha (0.18f));
            g.drawVerticalLine (juce::roundToInt (x), r.getY(), r.getBottom() - 14.0f);
            g.setColour (Neu::textSoft);
            g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (x - 20.0f, r.getBottom() - 13.0f, 40.0f, 12.0f), juce::Justification::centred);
        }

        const int n = (int) inCol.size();
        const float floorY = r.getBottom() - 14.0f;

        // input spectrum (soft violet hill)
        {
            std::vector<juce::Point<float>> pts;
            for (int i = 0; i < n; i += kStep)
            {
                const float v = juce::jlimit (0.0f, 1.0f, (inCol[(size_t) i] + 90.0f) / 90.0f);
                pts.push_back ({ r.getX() + (float) i, floorY - v * (r.getHeight() - 20.0f) * 0.9f });
            }
            auto spec = splinePath (pts);
            auto fill = spec;
            fill.lineTo (pts.back().x, floorY);
            fill.lineTo (pts.front().x, floorY);
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (Neu::violet.withAlpha (0.16f), r.getX(), r.getY(),
                                                     Neu::violet.withAlpha (0.03f), r.getX(), r.getBottom(), false));
            g.fillPath (fill);
            g.setColour (Neu::violet.withAlpha (0.22f));
            g.strokePath (spec, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // out-of-band shading
        const float xl = xForHz (loHz()), xh = xForHz (hiHz());
        g.setColour (Neu::bgDeep.withAlpha (0.65f));
        g.fillRect (juce::Rectangle<float> (r.getX(), r.getY(), xl - r.getX(), r.getHeight() - 14.0f));
        g.fillRect (juce::Rectangle<float> (xh, r.getY(), r.getRight() - xh, r.getHeight() - 14.0f));

        // zero-reduction baseline
        g.setColour (Neu::textSoft.withAlpha (0.55f));
        g.drawHorizontalLine (juce::roundToInt (baseY), r.getX(), r.getRight());

        // gain reduction (teal curtain hanging from the baseline)
        {
            std::vector<juce::Point<float>> pts;
            for (int i = 0; i < n; i += kStep)
                pts.push_back ({ r.getX() + (float) i, baseY + juce::jlimit (0.0f, 1.0f, redCol[(size_t) i] / 24.0f) * redH });

            auto line = splinePath (pts);
            auto fill = line;
            fill.lineTo (pts.back().x, baseY);
            fill.lineTo (pts.front().x, baseY);
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (Neu::turquoise.withAlpha (0.10f), r.getX(), baseY,
                                                     Neu::teal.withAlpha (0.45f), r.getX(), baseY + redH * 0.6f, false));
            g.fillPath (fill);
            g.setGradientFill (juce::ColourGradient (Neu::teal, r.getX(), 0.0f, Neu::violet, r.getRight(), 0.0f, false));
            g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // dB scale for the reduction
        g.setColour (Neu::textSoft);
        g.setFont (Neu::font (10.0f));
        for (int db : { 6, 12, 18 })
        {
            const float y = baseY + (float) db / 24.0f * redH;
            g.setColour (Neu::shadow.withAlpha (0.15f));
            g.drawHorizontalLine (juce::roundToInt (y), r.getX(), r.getRight());
            g.setColour (Neu::textSoft);
            g.drawText ("-" + juce::String (db), juce::Rectangle<float> (r.getRight() - 30.0f, y - 12.0f, 28.0f, 11.0f),
                        juce::Justification::centredRight);
        }

        // limit handles
        drawHandle (g, xl, Neu::teal, dragging == Handle::lo || hover == Handle::lo, r);
        drawHandle (g, xh, Neu::violet, dragging == Handle::hi || hover == Handle::hi, r);

        // readout
        g.setColour (Neu::text);
        g.setFont (Neu::font (11.0f, true).withExtraKerningFactor (0.08f));
        g.drawText ("GR  " + juce::String (-maxRed, 1) + " dB",
                    juce::Rectangle<float> (r.getX() + 8.0f, r.getY() + 6.0f, 120.0f, 14.0f), juce::Justification::left);
    }

    void resized() override
    {
        const int w = juce::jmax (1, (int) plotArea().getWidth());
        inCol.assign ((size_t) w, -120.0f);
        redCol.assign ((size_t) w, 0.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto h = handleAt (e.position.x);
        if (h != hover) { hover = h; repaint(); }
        setMouseCursor (h != Handle::none ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseExit (const juce::MouseEvent&) override { hover = Handle::none; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = handleAt (e.position.x);
        if (auto* p = paramFor (dragging)) p->beginChangeGesture();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (auto* p = paramFor (dragging))
            p->setValueNotifyingHost (p->convertTo0to1 (hzForX (e.position.x)));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (auto* p = paramFor (dragging)) p->endChangeGesture();
        dragging = Handle::none;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (auto* p = paramFor (handleAt (e.position.x)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
    }

private:
    enum class Handle { none, lo, hi };
    static constexpr int kStep = 3; // px between spline control points

    // Catmull-Rom through the points, emitted as cubic Béziers -> fluid curve
    static juce::Path splinePath (const std::vector<juce::Point<float>>& p)
    {
        juce::Path path;
        if (p.empty()) return path;
        path.startNewSubPath (p[0]);
        for (size_t i = 0; i + 1 < p.size(); ++i)
        {
            const auto p0 = p[i > 0 ? i - 1 : i], p1 = p[i], p2 = p[i + 1], p3 = p[i + 2 < p.size() ? i + 2 : i + 1];
            path.cubicTo (p1 + (p2 - p0) / 6.0f, p2 - (p3 - p1) / 6.0f, p2);
        }
        return path;
    }

    // Gaussian-ish blur across columns (three box passes)
    static void blur (std::vector<float>& v, std::vector<float>& tmp, int radius)
    {
        const int n = (int) v.size();
        tmp.resize ((size_t) n);
        for (int pass = 0; pass < 3; ++pass)
        {
            float acc = 0.0f;
            int count = 0;
            for (int i = -radius; i < n + radius; ++i)
            {
                const int add = i + radius, rem = i - radius - 1;
                if (add < n) { acc += v[(size_t) juce::jmax (0, add)]; ++count; }
                if (rem >= 0) { acc -= v[(size_t) rem]; --count; }
                if (i >= 0 && i < n) tmp[(size_t) i] = acc / (float) juce::jmax (1, count);
            }
            v.swap (tmp);
        }
    }

    juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (14.0f, 10.0f); }

    float xForHz (float f) const
    {
        const auto r = plotArea();
        return r.getX() + r.getWidth() * std::log (f / 20.0f) / std::log (1000.0f);
    }

    float hzForX (float x) const
    {
        const auto r = plotArea();
        return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth()));
    }

    float loHz() const { return proc.apvts.getRawParameterValue (ParamID::lo)->load(); }
    float hiHz() const { return proc.apvts.getRawParameterValue (ParamID::hi)->load(); }

    Handle handleAt (float x) const
    {
        const float dl = std::abs (x - xForHz (loHz())), dh = std::abs (x - xForHz (hiHz()));
        if (juce::jmin (dl, dh) > 12.0f) return Handle::none;
        return dl < dh ? Handle::lo : Handle::hi;
    }

    juce::RangedAudioParameter* paramFor (Handle h) const
    {
        if (h == Handle::lo) return proc.apvts.getParameter (ParamID::lo);
        if (h == Handle::hi) return proc.apvts.getParameter (ParamID::hi);
        return nullptr;
    }

    void drawHandle (juce::Graphics& g, float x, juce::Colour c, bool active, juce::Rectangle<float> r)
    {
        const float dash[] = { 3.0f, 4.0f };
        g.setColour (c.withAlpha (active ? 0.9f : 0.5f));
        g.drawDashedLine (juce::Line<float> (x, r.getY() + 2.0f, x, r.getBottom() - 16.0f), dash, 2, active ? 1.6f : 1.0f);

        const float rad = active ? 7.0f : 5.5f;
        const float y = r.getBottom() - 30.0f;
        juce::Path knob;
        knob.addEllipse (x - rad, y - rad, rad * 2.0f, rad * 2.0f);
        Neu::drawRaised (g, knob, 6, 2);
        g.setColour (c);
        g.fillEllipse (x - rad * 0.55f, y - rad * 0.55f, rad * 1.1f, rad * 1.1f);

        if (active)
        {
            const float hz = (c == Neu::teal) ? loHz() : hiHz();
            const juce::String t = hz >= 1000.0f ? juce::String (hz / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
            g.setFont (Neu::font (11.0f, true));
            g.setColour (Neu::text);
            const bool leftSide = x > r.getCentreX();
            g.drawText (t, juce::Rectangle<float> (leftSide ? x - 76.0f : x + 8.0f, y - 7.0f, 68.0f, 14.0f),
                        leftSide ? juce::Justification::right : juce::Justification::left);
        }
    }

    void timerCallback() override
    {
        auto& s = proc.suppressor;
        const int nb = s.meterNumBins.load();
        const double sr = s.getSampleRate();
        const int fft = s.getFftSize();
        if (nb <= 2 || sr <= 0.0 || inCol.empty()) return;

        const auto r = plotArea();
        const int n = (int) inCol.size();
        frameIn.resize ((size_t) n);
        frameRed.resize ((size_t) n);

        auto readIn  = [&s] (int b) { return s.meterInputDb[b].load (std::memory_order_relaxed); };
        auto readRed = [&s] (int b) { return s.meterReductionDb[b].load (std::memory_order_relaxed); };

        for (int i = 0; i < n; ++i)
        {
            const float f0 = hzForX (r.getX() + (float) i - 0.5f), f1 = hzForX (r.getX() + (float) i + 0.5f);
            const float fb0 = f0 * (float) fft / (float) sr, fb1 = f1 * (float) fft / (float) sr;

            float in, red;
            if (fb1 - fb0 < 1.0f)
            {
                // column narrower than a bin: interpolate between bins (no staircase)
                const float fb = juce::jlimit (1.0f, (float) (nb - 2), 0.5f * (fb0 + fb1));
                const int b = (int) fb;
                const float t = fb - (float) b;
                const float sm = t * t * (3.0f - 2.0f * t); // smoothstep
                in  = readIn (b)  + (readIn (b + 1)  - readIn (b))  * sm;
                red = readRed (b) + (readRed (b + 1) - readRed (b)) * sm;
            }
            else
            {
                // column wider than a bin: average power, keep the deepest cut
                const int b0 = juce::jlimit (1, nb - 1, (int) std::ceil (fb0));
                const int b1 = juce::jlimit (b0, nb - 1, (int) std::floor (fb1));
                float p = 0.0f; red = 0.0f;
                for (int b = b0; b <= b1; ++b)
                {
                    p += std::pow (10.0f, readIn (b) * 0.1f);
                    red = juce::jmax (red, readRed (b));
                }
                in = 10.0f * std::log10 (p / (float) (b1 - b0 + 1) + 1.0e-12f);
            }
            frameIn[(size_t) i] = in;
            frameRed[(size_t) i] = red;
        }

        blur (frameIn,  tmp, 5);
        blur (frameRed, tmp, 1);

        for (int i = 0; i < n; ++i)
        {
            auto& ic = inCol[(size_t) i];
            const float in = frameIn[(size_t) i];
            ic += (in - ic) * (in > ic ? 0.6f : 0.15f);
            auto& rc = redCol[(size_t) i];
            const float red = frameRed[(size_t) i];
            rc += (red - rc) * (red > rc ? 0.5f : 0.2f);
        }

        const float m = s.meterMaxReductionDb.load();
        maxRed = m > maxRed ? m : maxRed + (m - maxRed) * 0.1f;
        repaint();
    }

    VelourProcessor& proc;
    std::vector<float> inCol, redCol, frameIn, frameRed, tmp;
    float maxRed = 0.0f;
    Handle hover = Handle::none, dragging = Handle::none;
};
