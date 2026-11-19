#pragma once

#include "Capture/CaptureSlot.h"
#include "Common/Parameters.h"
#include "Common/PresetManager.h"
#include "DSP/GuitarDSP.h"
#include "Tone3000/Tone3000Api.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

/// One TONE3000 connection and its worker threads, shared by every Septic
/// Rig in the session.
struct Tone3000Service
{
    Tone3000Service();
    septic::t3k::Client client;
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("TONE3000").withNumberOfThreads (3) };

    /// Tone pictures and avatars, kept in memory while the plugin is open.
    juce::Image cachedImage (const juce::String& url);
    void storeImage (const juce::String& url, const juce::Image& image);

    /// Where a downloaded model lives on disk.
    static juce::File modelFile (int toneId, int modelId, const juce::String& format);

private:
    juce::CriticalSection imageLock;
    std::map<juce::String, juce::Image> images;
};

/// Septic Rig: gate, Rot pedal, amp (three modelled channels plus NAM
/// captures), cab, EQ, delay and reverb, voiced for low-tuned death metal,
/// sludge and crust.
class RigProcessor : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::Timer
{
public:
    /// The three places a capture or IR can go.
    enum class Slot { amp = 0, pedal, cab };

    /// What fills a slot: shown on the faceplate (with creator credit) and
    /// saved with the session.
    struct SlotSource
    {
        juce::String title, gear, format, creator, license, modelName, imageUrl, toneUrl, path;
        int toneId = 0, modelId = 0;

        bool isEmpty() const { return path.isEmpty(); }
        bool fromTone3000() const { return toneId > 0; }
        bool fileMissing() const { return path.isNotEmpty() && ! juce::File (path).existsAsFile(); }
        juce::ValueTree toTree (int slot) const;
        static SlotSource fromTree (const juce::ValueTree&);
    };

    static constexpr int captureChannel = 3;
    static constexpr int captureRotMode = 4;

    RigProcessor();
    ~RigProcessor() override;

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

    /// Fills a slot from a file (.nam for amp/pedal, WAV/AIFF for cab).
    /// Safe from any thread; heavy, so prefer a background thread.
    bool loadSlot (Slot slot, const juce::File& file, SlotSource source, juce::String& error);
    void clearSlot (Slot slot);
    SlotSource getSource (Slot slot) const;

    /// Called on the message thread whenever a slot changes.
    std::function<void()> onSourcesChanged;

    /// Runs work that touches this processor (downloading, loading models)
    /// on its own thread, which is stopped before the processor goes away.
    void runInBackground (std::function<void()> job);

    juce::SharedResourcePointer<Tone3000Service> tone3000;

    juce::AudioProcessorValueTreeState apvts;
    septic::PresetManager presets;
    std::atomic<float> inputLevel { 0.0f }, outputLevel { 0.0f };

private:
    void updateDSP();
    void handleAsyncUpdate() override;
    void sourcesChanged();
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

    septic::CaptureSlot ampCapture, pedalCapture;
    septic::Biquad captureBass, captureMid, captureTreble, capturePresence;
    septic::Smoothed captureDrive, captureLevel, pedalLevel;
    std::atomic<int> wantedLatency { 0 };

    mutable juce::CriticalSection sourceLock;
    std::array<SlotSource, 3> sources;

    double sampleRate = 48000.0, oversampledRate = 192000.0;
    float lastTight = -1.0f;
    std::atomic<bool> userIRLoaded { false };
    juce::String irPath;

    // Declared last so it is destroyed first: no load can outlive us.
    juce::ThreadPool loader { juce::ThreadPoolOptions().withThreadName ("Septic Rig loader").withNumberOfThreads (1) };

    JUCE_DECLARE_WEAK_REFERENCEABLE (RigProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigProcessor)
};
