#pragma once

#include "Common/Parameters.h"
#include "Common/PresetManager.h"
#include "DSP/GuitarDSP.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

/// Septic Rig: gate, Rot pedal, three-channel amp, cab, EQ, delay and
/// reverb, voiced for low-tuned death metal, sludge and crust.
class RigProcessor : public juce::AudioProcessor,
                     private juce::Timer
{
public:
    RigProcessor();
    ~RigProcessor() override { stopTimer(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static std::vector<septic::FactoryPreset> factoryPresets();

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Septic Rig"; }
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

    /// Loads a cabinet impulse response (WAV/AIFF) for the "User IR" cab.
    bool loadImpulseResponse (const juce::File& file);
    juce::String getImpulseResponseName() const;

    juce::AudioProcessorValueTreeState apvts;
    septic::PresetManager presets;
    std::atomic<float> inputLevel { 0.0f }, outputLevel { 0.0f };

private:
    void updateDSP();
    void timerCallback() override;
    void loadBuiltInCab (int model);

    septic::params::Reader read;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> mono;
    std::vector<float> gateGains;

    septic::NoiseGate gate;
    septic::Biquad tightFilter, rumbleFilter;
    septic::SubOctave subOctave;
    septic::RotPedal rot;
    septic::AmpModel amp;
    juce::dsp::Convolution builtInCab, userCab;
    std::array<std::vector<float>, septic::CabImpulse::modelCount> cabImpulses;
    std::atomic<int> wantedCab { 0 };
    int loadedCab = -1;
    juce::CriticalSection cabLock; // prepareToPlay against the timer, never the audio thread
    septic::Biquad cabMicPeak, cabMicShelf, cabLowCut, cabHighCut, cabHighCut2;
    float lastMic = -9.0f, lastCabLowCut = -1.0f, lastCabHighCut = -1.0f;
    septic::PostEQ eq;
    septic::TapeDelay delay;
    juce::Reverb reverb;
    septic::DelayLine reverbPreDelay;
    septic::Biquad reverbLowCut, reverbHighCut;
    juce::AudioBuffer<float> reverbBuffer;
    septic::Smoothed inputGain, outputGain, subLevel, delayBlend, reverbBlend;

    double sampleRate = 48000.0, oversampledRate = 192000.0;
    float lastTight = -1.0f;
    bool userIRLoaded = false;
    juce::String irPath;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigProcessor)
};
