#pragma once

#include "Common/Parameters.h"
#include "Common/PresetManager.h"
#include "DSP/GuitarDSP.h"
#include "DSP/VocalDSP.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

/// Septic Throat: gate, compression and de-essing, pitch-shifted voices for
/// gutturals and squeals, throat distortion and crushing, doubling, echo and
/// reverb.
class ThroatProcessor : public juce::AudioProcessor
{
public:
    ThroatProcessor();
    ~ThroatProcessor() override = default;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static std::vector<septic::FactoryPreset> factoryPresets();

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Septic Throat"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return presets.getNumFactoryPresets(); }
    int getCurrentProgram() override { return std::max (0, std::min (presets.getCurrentIndex(), getNumPrograms() - 1)); }
    void setCurrentProgram (int index) override { presets.load (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;
    septic::PresetManager presets;
    std::atomic<float> inputLevel { 0.0f }, outputLevel { 0.0f };

private:
    void updateDSP();

    septic::params::Reader read;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> mono, reverbBuffer;

    septic::Biquad lowCut, lowCut2, highCut, highCut2;
    septic::NoiseGate gate;
    septic::Compressor compressor;
    septic::DeEsser deEsser;
    septic::PitchShifter gutShifter, demonShifter, wraithShifter;
    septic::Biquad gutTone, demonTone, wraithTone;
    septic::FryDistortion fry;
    septic::Crusher crusher;
    septic::Doubler doubler;
    septic::TapeDelay delay;
    juce::Reverb reverb;
    septic::DelayLine reverbPreDelay;
    septic::Biquad reverbLowCut, reverbHighCut;
    septic::Smoothed inputGain, outputGain, gutMix, demonMix, wraithMix, doubleMix, delayBlend, reverbBlend;

    double sampleRate = 48000.0;
    float lastLowCut = -1.0f, lastHighCut = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThroatProcessor)
};
