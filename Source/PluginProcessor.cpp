#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    struct Preset
    {
        const char* name;
        float lo, hi, attack, release, spread, focus, amount, lookahead, mix, output;
    };

    const Preset presets[] =
    {
        //  name                 lo     hi       atk   rel   spr  foc  amt  look  mix  out
        { "Default",            200,  16000,     5,   80,   50,  40,  50,   5,  100,  0 },
        { "Vocal De-Harsh",    1500,  12000,     3,   60,   45,  35,  60,   5,  100,  0 },
        { "Gentle Master",      400,  18000,    10,  150,   70,  55,  30,  10,  100,  0 },
        { "Cymbal Balm",      4000,  18000,     1,   50,   40,  30,  65,  10,  100,  0 },
        { "Guitar Fizz",       2500,  10000,     2,   70,   35,  30,  70,   5,  100,  0 },
        { "Synth Lead",         800,   8000,     4,   90,   30,  25,  55,   5,  100,  0 },
        { "Boxy Low-Mids",      150,   2000,    15,  200,   60,  40,  50,  15,  100,  0 },
        { "Transient Catcher", 1000,  16000,   0.5,   40,   50,  30,  60,  20,  100,  0 },
    };
    constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));

    juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    }

    juce::String hzText (float v, int)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                            : juce::String (juce::roundToInt (v)) + " Hz";
    }
}

VelourProcessor::VelourProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VELOUR", createLayout())
{
    pLo      = apvts.getRawParameterValue (ParamID::lo);
    pHi      = apvts.getRawParameterValue (ParamID::hi);
    pAttack  = apvts.getRawParameterValue (ParamID::attack);
    pRelease = apvts.getRawParameterValue (ParamID::release);
    pSpread  = apvts.getRawParameterValue (ParamID::spread);
    pFocus   = apvts.getRawParameterValue (ParamID::focus);
    pAmount  = apvts.getRawParameterValue (ParamID::amount);
    pLook    = apvts.getRawParameterValue (ParamID::lookahead);
    pMix     = apvts.getRawParameterValue (ParamID::mix);
    pOut     = apvts.getRawParameterValue (ParamID::output);
    pDelta   = apvts.getRawParameterValue (ParamID::delta);
    pBypass  = apvts.getRawParameterValue (ParamID::bypass);

    suppressor.prepare (48000.0, 2);
}

juce::AudioProcessorValueTreeState::ParameterLayout VelourProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto hz  = AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText);
    auto ms  = AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (
                   [] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + " ms"; });
    auto pct = AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (
                   [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
    auto db  = AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
                   [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; });

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::lo, 1 },        "Lo Limit",  skewed (20.0f, 2000.0f, 200.0f),     200.0f,   hz));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::hi, 1 },        "Hi Limit",  skewed (2000.0f, 20000.0f, 8000.0f), 16000.0f, hz));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::attack, 1 },    "Attack",    skewed (0.5f, 50.0f, 5.0f),          5.0f,     ms));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::release, 1 },   "Release",   skewed (10.0f, 500.0f, 80.0f),       80.0f,    ms));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::spread, 1 },    "Spread",    NormalisableRange<float> (0.0f, 100.0f), 50.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::focus, 1 },     "Focus",     NormalisableRange<float> (0.0f, 100.0f), 40.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::amount, 1 },    "Amount",    NormalisableRange<float> (0.0f, 100.0f), 50.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::lookahead, 1 }, "Lookahead", NormalisableRange<float> (0.0f, velour::ResonanceSuppressor::kMaxLookaheadMs), 5.0f, ms));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::mix, 1 },       "Mix",       NormalisableRange<float> (0.0f, 100.0f), 100.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::output, 1 },    "Output",    NormalisableRange<float> (-12.0f, 12.0f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool>  (ParameterID { ParamID::delta, 1 },     "Delta",     false));
    l.add (std::make_unique<AudioParameterBool>  (ParameterID { ParamID::bypass, 1 },    "Bypass",    false));
    return l;
}

void VelourProcessor::prepareToPlay (double sampleRate, int)
{
    suppressor.prepare (sampleRate, juce::jmax (1, getTotalNumOutputChannels()));
    setLatencySamples (suppressor.getLatencySamples());
    outGain.reset (sampleRate, 0.05);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
}

bool VelourProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

juce::AudioProcessorParameter* VelourProcessor::getBypassParameter() const
{
    return apvts.getParameter (ParamID::bypass);
}

void VelourProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    velour::SuppressorParams p;
    p.loHz        = pLo->load();
    p.hiHz        = pHi->load();
    p.attackMs    = pAttack->load();
    p.releaseMs   = pRelease->load();
    p.spread      = pSpread->load() * 0.01f;
    p.focus       = pFocus->load() * 0.01f;
    p.amount      = pAmount->load() * 0.01f;
    p.lookaheadMs = pLook->load();
    p.mix         = pMix->load() * 0.01f;
    p.delta       = pDelta->load() > 0.5f;
    p.bypass      = pBypass->load() > 0.5f;
    suppressor.setParams (p);

    suppressor.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());

    outGain.setTargetValue (p.bypass ? 1.0f : juce::Decibels::decibelsToGain (pOut->load()));
    outGain.applyGain (buffer, buffer.getNumSamples());
}

juce::AudioProcessorEditor* VelourProcessor::createEditor()
{
    return new VelourEditor (*this);
}

int VelourProcessor::getNumPrograms() { return numPresets; }

const juce::String VelourProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numPresets) ? presets[index].name : "";
}

void VelourProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets))
        return;

    currentPreset = index;
    const auto& pr = presets[index];

    auto set = [this] (const char* id, float v)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (v));
    };

    set (ParamID::lo, pr.lo);           set (ParamID::hi, pr.hi);
    set (ParamID::attack, pr.attack);   set (ParamID::release, pr.release);
    set (ParamID::spread, pr.spread);   set (ParamID::focus, pr.focus);
    set (ParamID::amount, pr.amount);   set (ParamID::lookahead, pr.lookahead);
    set (ParamID::mix, pr.mix);         set (ParamID::output, pr.output);

    ++presetChanged;
}

void VelourProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VelourProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentPreset = juce::jlimit (0, numPresets - 1, (int) state.getProperty ("preset", 0));
            apvts.replaceState (state);
            ++presetChanged;
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VelourProcessor();
}
