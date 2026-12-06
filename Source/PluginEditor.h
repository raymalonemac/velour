#pragma once

#include "PluginProcessor.h"
#include "UI/NeuLookAndFeel.h"
#include "UI/SpectrumDisplay.h"

class VelourEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VelourEditor (VelourProcessor&);
    ~VelourEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::String name;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void addKnob (Knob& k, const char* paramId, const juce::String& name, const juce::String& tip, bool bipolar = false);
    void rebuildBackground (float scale);
    void timerCallback() override;
    void stepPreset (int delta);

    VelourProcessor& proc;
    NeuLookAndFeel lnf;
    SpectrumDisplay display;

    Knob lo, attack, spread, amount, focus, release, hi, lookahead, mix, output;

    juce::TextButton deltaButton { "DELTA" }, bypassButton { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> deltaAtt, bypassAtt;

    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, presetName;
    int lastPresetStamp = -1;

    juce::Rectangle<int> displayBounds, knobPanel, footerPanel, presetBounds;
    juce::Image background;
    float bgScale = 1.0f;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelourEditor)
};
