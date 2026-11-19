#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <memory>

namespace nam
{
class DSP;
}

namespace septic
{
/// One Neural Amp Modeler capture, playable in real time.
///
/// Models are loaded and reset off the audio thread, then swapped in under a
/// spin lock the audio thread only ever *tries* to take, so loading a new
/// capture never blocks playback. Most captures are trained at 48 kHz and
/// only run at that rate; at any other host rate the slot resamples in and
/// out around the model, adding a small fixed latency.
class CaptureSlot
{
public:
    struct Info
    {
        juce::String name;
        double trainedRate = 48000.0;
        bool resampled = false;
        bool hasLoudness = false;
        double loudnessDb = 0.0;
    };

    CaptureSlot();
    ~CaptureSlot();

    /// Call from prepareToPlay. Re-prepares a loaded model for the new rate.
    void prepare (double hostRate, int maximumBlockSize);

    /// Loads a .nam file. Message or background thread; may take a moment.
    bool load (const juce::File& file, juce::String& error);
    void clear();

    bool isLoaded() const;
    Info getInfo() const;
    juce::File getFile() const;

    /// Extra latency, in host samples, while a resampled model is loaded.
    int getLatencySamples() const;

    /// Processes mono audio in place. Passes audio through untouched when no
    /// model is loaded or a swap is in progress. Output is normalised so
    /// every capture lands near -18 dBFS for a typical guitar.
    void process (float* samples, int numSamples);

private:
    struct Model;
    std::unique_ptr<Model> build (const juce::File& file, juce::String& error) const;

    mutable juce::SpinLock lock;
    std::unique_ptr<Model> model;
    double hostRate = 48000.0;
    int maxBlock = 512;
};
} // namespace septic
