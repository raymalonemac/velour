#include "PluginEditor.h"

namespace
{
    constexpr int W = 880, H = 596;
}

VelourEditor::VelourEditor (VelourProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (display);

    addKnob (lo,        ParamID::lo,        "LO LIMIT",  "Lowest frequency that gets processed (drag the teal handle in the display too)");
    addKnob (attack,    ParamID::attack,    "ATTACK",    "How fast the reduction clamps down");
    addKnob (spread,    ParamID::spread,    "SPREAD",    "Width of the reference envelope: low = narrow, surgical; high = broad, smoother");
    addKnob (amount,    ParamID::amount,    "AMOUNT",    "How much of each detected resonance is removed");
    addKnob (focus,     ParamID::focus,     "FOCUS",     "Selectivity: low = catches anything above the envelope, high = only sharp peaks");
    addKnob (release,   ParamID::release,   "RELEASE",   "How fast the reduction lets go");
    addKnob (hi,        ParamID::hi,        "HI LIMIT",  "Highest frequency that gets processed (drag the violet handle in the display too)");
    addKnob (lookahead, ParamID::lookahead, "LOOKAHEAD", "How far ahead of the playhead the detector looks, so cuts land before harsh transients");
    addKnob (mix,       ParamID::mix,       "MIX",       "Dry / processed balance");
    addKnob (output,    ParamID::output,    "OUTPUT",    "Output gain", true);

    for (auto* b : { &deltaButton, &bypassButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    bypassButton.getProperties().set ("warn", true);
    deltaButton.setTooltip ("Listen only to what is being removed");
    bypassButton.setTooltip ("Bypass (latency stays the same)");
    deltaAtt  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ParamID::delta, deltaButton);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ParamID::bypass, bypassButton);

    for (auto* b : { &prevPreset, &nextPreset, &presetName })
    {
        b->getProperties().set ("flat", true);
        addAndMakeVisible (*b);
    }
    prevPreset.onClick = [this] { stepPreset (-1); };
    nextPreset.onClick = [this] { stepPreset (+1); };
    presetName.onClick = [this]
    {
        juce::PopupMenu m;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            m.addItem (i + 1, proc.getProgramName (i), true, i == proc.getCurrentProgram());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetName).withMinimumWidth (presetName.getWidth()),
                         [this] (int r) { if (r > 0) { proc.setCurrentProgram (r - 1); timerCallback(); } });
    };

    setSize (W, H);
    startTimerHz (10);
    timerCallback();
}

VelourEditor::~VelourEditor()
{
    setLookAndFeel (nullptr);
}

void VelourEditor::addKnob (Knob& k, const char* paramId, const juce::String& name, const juce::String& tip, bool bipolar)
{
    k.name = name;
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k.slider.setMouseDragSensitivity (220);
    k.slider.setTooltip (tip);
    k.slider.getProperties().set ("bipolar", bipolar);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k.slider);

    if (auto* param = proc.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    addAndMakeVisible (k.slider);
}

void VelourEditor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    timerCallback();
}

void VelourEditor::timerCallback()
{
    const int stamp = proc.presetChanged.load();
    if (stamp != lastPresetStamp)
    {
        lastPresetStamp = stamp;
        presetName.setButtonText (proc.getProgramName (proc.getCurrentProgram()));
    }
}

void VelourEditor::resized()
{
    displayBounds = { 24, 84, W - 48, 236 };
    display.setBounds (displayBounds);

    presetBounds = { 392, 20, 264, 44 };
    prevPreset.setBounds (presetBounds.getX() + 4, presetBounds.getY() - 4, 44, 52);
    nextPreset.setBounds (presetBounds.getRight() - 48, presetBounds.getY() - 4, 44, 52);
    presetName.setBounds (presetBounds.getX() + 44, presetBounds.getY() - 4, presetBounds.getWidth() - 88, 52);

    deltaButton.setBounds  (668, 16, 100, 52);
    bypassButton.setBounds (764, 16, 100, 52);

    // main knob row — Amount is the big one in the middle
    knobPanel = { 24, 340, W - 48, 144 };
    Knob* row[] = { &lo, &attack, &spread, &amount, &focus, &release, &hi };
    const int small = 106, big = 140;
    int x = knobPanel.getX() + (knobPanel.getWidth() - (6 * small + big)) / 2;
    for (auto* k : row)
    {
        const bool isBig = (k == &amount);
        const int w = isBig ? big : small;
        const int h = isBig ? 118 : 100;
        k->slider.setBounds (x, knobPanel.getBottom() - h - 8, w, h);
        x += w;
    }

    // footer: small knobs, label on the left
    footerPanel = { 24, 500, W - 48, 76 };
    Knob* foot[] = { &lookahead, &mix, &output };
    int fx = footerPanel.getRight() - 3 * 176 - 8;
    for (auto* k : foot)
    {
        k->slider.setBounds (fx + 92, footerPanel.getY() + 2, 76, 72);
        fx += 176;
    }

    background = {};
}

void VelourEditor::rebuildBackground (float scale)
{
    bgScale = scale;
    background = juce::Image (juce::Image::ARGB, juce::roundToInt (W * scale), juce::roundToInt (H * scale), true);
    juce::Graphics g (background);
    g.addTransform (juce::AffineTransform::scale (scale));

    g.fillAll (Neu::bg);

    // logo: raised disc with a gradient ring
    {
        juce::Path disc;
        disc.addEllipse (28.0f, 24.0f, 36.0f, 36.0f);
        Neu::drawRaised (g, disc, 10, 4);
        g.setGradientFill (Neu::accentGradient ({ 28.0f, 24.0f, 36.0f, 36.0f }));
        g.drawEllipse (36.0f, 32.0f, 20.0f, 20.0f, 3.0f);
    }

    // wordmark
    g.setGradientFill (juce::ColourGradient (Neu::teal, 78.0f, 0.0f, Neu::violet, 230.0f, 0.0f, false));
    g.setFont (Neu::font (26.0f, true).withExtraKerningFactor (0.32f));
    g.drawText ("VELOUR", juce::Rectangle<int> (78, 20, 220, 28), juce::Justification::left);
    g.setColour (Neu::textSoft);
    g.setFont (Neu::font (10.0f, true).withExtraKerningFactor (0.3f));
    g.drawText ("LOOKAHEAD RESONANCE BALM", juce::Rectangle<int> (80, 48, 260, 14), juce::Justification::left);

    // preset pill
    Neu::drawInset (g, Neu::roundRect (presetBounds.toFloat(), 22.0f), 8, 3);
    g.setColour (Neu::textSoft);
    g.setFont (Neu::font (9.0f, true).withExtraKerningFactor (0.25f));
    g.drawText ("PRESET", presetBounds.withY (presetBounds.getBottom() + 2).withHeight (12), juce::Justification::centred);

    // display well
    Neu::drawInset (g, Neu::roundRect (displayBounds.toFloat(), 22.0f), 16, 6);

    // knob panel
    Neu::drawRaised (g, Neu::roundRect (knobPanel.toFloat(), 26.0f), 22, 9);
    g.setFont (Neu::font (10.5f, true).withExtraKerningFactor (0.22f));
    for (auto* k : { &lo, &attack, &spread, &amount, &focus, &release, &hi })
    {
        g.setColour (k == &amount ? Neu::text : Neu::textSoft);
        const auto b = k->slider.getBounds();
        g.drawText (k->name, juce::Rectangle<int> (b.getX(), knobPanel.getY() + 10, b.getWidth(), 14), juce::Justification::centred);
    }

    // footer
    Neu::drawRaised (g, Neu::roundRect (footerPanel.toFloat(), 22.0f), 16, 6);
    g.setColour (Neu::text);
    g.setFont (Neu::font (12.0f, true).withExtraKerningFactor (0.04f));
    g.drawText ("Designed by Ray Malone 2026", juce::Rectangle<int> (footerPanel.getX() + 24, footerPanel.getY() + 20, 240, 18),
                juce::Justification::centredLeft);
    g.setFont (Neu::font (10.5f, true).withExtraKerningFactor (0.22f));
    for (auto* k : { &lookahead, &mix, &output })
    {
        const auto b = k->slider.getBounds();
        g.setColour (Neu::textSoft);
        g.drawText (k->name, juce::Rectangle<int> (b.getX() - 96, b.getY(), 94, b.getHeight() - 18),
                    juce::Justification::centredRight);
    }
}

void VelourEditor::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! background.isValid() || std::abs (scale - bgScale) > 0.01f)
        rebuildBackground (scale);

    g.drawImage (background, getLocalBounds().toFloat());

    // latency readout (depends on sample rate, so drawn live)
    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    const double ms = 1000.0 * proc.suppressor.getLatencySamples() / sr;
    g.setColour (Neu::textSoft);
    g.setFont (Neu::font (11.0f));
    g.drawText ("Latency " + juce::String (ms, 1) + " ms",
                juce::Rectangle<int> (footerPanel.getX() + 24, footerPanel.getY() + 40, 180, 16), juce::Justification::centredLeft);
}
