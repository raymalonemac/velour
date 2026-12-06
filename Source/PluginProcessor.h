#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/ResonanceSuppressor.h"

namespace ParamID
{
    inline constexpr auto lo        = "lo";
    inline constexpr auto hi        = "hi";
    inline constexpr auto attack    = "attack";
    inline constexpr auto release   = "release";
    inline constexpr auto spread    = "spread";
    inline constexpr auto focus     = "focus";
    inline constexpr auto amount    = "amount";
    inline constexpr auto lookahead = "lookahead";
    inline constexpr auto mix       = "mix";
    inline constexpr auto output    = "output";
    inline constexpr auto delta     = "delta";
    inline constexpr auto bypass    = "bypass";
}

class VelourProcessor : public juce::AudioProcessor
{
public:
    VelourProcessor();
    ~VelourProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorParameter* getBypassParameter() const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    velour::ResonanceSuppressor suppressor;
    std::atomic<int> presetChanged { 0 }; // bumped so the editor can refresh the preset name

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::SmoothedValue<float> outGain;
    int currentPreset = 0;

    std::atomic<float>* pLo; std::atomic<float>* pHi; std::atomic<float>* pAttack;
    std::atomic<float>* pRelease; std::atomic<float>* pSpread; std::atomic<float>* pFocus;
    std::atomic<float>* pAmount; std::atomic<float>* pLook; std::atomic<float>* pMix;
    std::atomic<float>* pOut; std::atomic<float>* pDelta; std::atomic<float>* pBypass;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelourProcessor)
};
