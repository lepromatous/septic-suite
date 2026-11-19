#include "CaptureSlot.h"

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"

#include <cmath>

namespace septic
{
namespace
{
constexpr double targetLoudnessDb = -18.0;
/// Host samples of delay that keep the two resampling stages fed.
constexpr int bridgeLatency = 48;

/// A first-in first-out buffer that is only ever touched by one thread.
struct Fifo
{
    std::vector<float> data;
    int count = 0;

    void reserve (int size) { data.assign (static_cast<size_t> (size), 0.0f); count = 0; }
    float* end() { return data.data() + count; }
    int space() const { return static_cast<int> (data.size()) - count; }

    void push (const float* source, int n)
    {
        n = std::min (n, space());
        std::copy (source, source + n, end());
        count += n;
    }

    void consume (int n)
    {
        n = std::min (n, count);
        std::copy (data.begin() + n, data.begin() + count, data.begin());
        count -= n;
    }
};
} // namespace

struct CaptureSlot::Model
{
    std::unique_ptr<nam::DSP> dsp;
    Info info;
    juce::File file;
    double outputGain = 1.0;

    // Resampling bridge, used when the host rate differs from the model's.
    juce::LagrangeInterpolator toModel, fromModel;
    Fifo hostIn, modelIn, modelOut, hostOut;
    std::vector<float> scratch;

    void prepare (double rate, int block)
    {
        const double trained = info.trainedRate > 0.0 ? info.trainedRate : rate;
        info.resampled = dsp->SupportsArbitrarySampleRate() ? false : std::abs (trained - rate) > 1.0;
        const double modelRate = info.resampled ? trained : rate;
        const int modelBlock = static_cast<int> (std::ceil (block * modelRate / rate)) + 16;
        dsp->Reset (modelRate, modelBlock * 2);

        const int size = (block + modelBlock) * 4 + 256;
        hostIn.reserve (size);
        modelIn.reserve (size);
        modelOut.reserve (size);
        hostOut.reserve (size);
        scratch.assign (static_cast<size_t> (size), 0.0f);
        toModel.reset();
        fromModel.reset();
        std::vector<float> silence (static_cast<size_t> (bridgeLatency), 0.0f);
        hostOut.push (silence.data(), bridgeLatency);
    }

    void run (float* io, int n, double rate)
    {
        float* in[] = { io };
        if (! info.resampled)
        {
            float* out[] = { scratch.data() };
            dsp->process (in, out, n);
            for (int i = 0; i < n; ++i)
                io[i] = static_cast<float> (scratch[static_cast<size_t> (i)] * outputGain);
            return;
        }

        const double modelRate = info.trainedRate;
        hostIn.push (io, n);

        // Host rate to model rate. Lagrange looks a few samples ahead, so
        // always leave some input behind.
        const double up = rate / modelRate;
        const int produce = static_cast<int> (std::floor ((hostIn.count - 6) / up)) - 1;
        if (produce > 0 && produce <= modelIn.space())
        {
            const int used = toModel.process (up, hostIn.data.data(), modelIn.end(), produce);
            modelIn.count += produce;
            hostIn.consume (used);
        }

        // The model itself.
        if (modelIn.count > 0 && modelIn.count <= modelOut.space())
        {
            float* modelInput[] = { modelIn.data.data() };
            float* modelOutput[] = { modelOut.end() };
            dsp->process (modelInput, modelOutput, modelIn.count);
            modelOut.count += modelIn.count;
            modelIn.count = 0;
        }

        // Back to the host rate.
        const double down = modelRate / rate;
        const int back = static_cast<int> (std::floor ((modelOut.count - 6) / down)) - 1;
        if (back > 0 && back <= hostOut.space())
        {
            const int used = fromModel.process (down, modelOut.data.data(), hostOut.end(), back);
            hostOut.count += back;
            modelOut.consume (used);
        }

        const int available = std::min (n, hostOut.count);
        for (int i = 0; i < available; ++i)
            io[i] = static_cast<float> (hostOut.data[static_cast<size_t> (i)] * outputGain);
        for (int i = available; i < n; ++i)
            io[i] = 0.0f;
        hostOut.consume (available);
    }
};

CaptureSlot::CaptureSlot() = default;
CaptureSlot::~CaptureSlot() = default;

std::unique_ptr<CaptureSlot::Model> CaptureSlot::build (const juce::File& file, juce::String& error) const
{
    if (! file.existsAsFile())
    {
        error = "File not found: " + file.getFullPathName();
        return nullptr;
    }
    try
    {
        auto loaded = std::make_unique<Model>();
        loaded->dsp = nam::get_dsp (std::filesystem::path (file.getFullPathName().toStdString()));
        if (loaded->dsp == nullptr)
        {
            error = "This file isn't a NAM model this version can play.";
            return nullptr;
        }
        if (loaded->dsp->NumInputChannels() != 1 || loaded->dsp->NumOutputChannels() != 1)
        {
            error = "Only mono-in, mono-out captures are supported.";
            return nullptr;
        }
        loaded->file = file;
        loaded->info.name = file.getFileNameWithoutExtension();
        loaded->info.trainedRate = loaded->dsp->GetExpectedSampleRate() > 0.0 ? loaded->dsp->GetExpectedSampleRate() : 48000.0;
        loaded->info.hasLoudness = loaded->dsp->HasLoudness();
        if (loaded->info.hasLoudness)
        {
            loaded->info.loudnessDb = loaded->dsp->GetLoudness();
            loaded->outputGain = std::pow (10.0, (targetLoudnessDb - loaded->info.loudnessDb) / 20.0);
        }
        loaded->prepare (hostRate, maxBlock);
        return loaded;
    }
    catch (const std::exception& e)
    {
        error = juce::String ("Couldn't load the capture: ") + e.what();
        return nullptr;
    }
}

void CaptureSlot::prepare (double rate, int block)
{
    const juce::SpinLock::ScopedLockType scoped (lock);
    hostRate = rate;
    maxBlock = std::max (1, block);
    if (model != nullptr)
        model->prepare (hostRate, maxBlock);
}

bool CaptureSlot::load (const juce::File& file, juce::String& error)
{
    auto fresh = build (file, error);
    if (fresh == nullptr)
        return false;
    {
        const juce::SpinLock::ScopedLockType scoped (lock);
        std::swap (model, fresh);
    }
    // The old model is freed here, outside the lock and off the audio thread.
    return true;
}

void CaptureSlot::clear()
{
    std::unique_ptr<Model> old;
    const juce::SpinLock::ScopedLockType scoped (lock);
    std::swap (model, old);
}

bool CaptureSlot::isLoaded() const
{
    const juce::SpinLock::ScopedLockType scoped (lock);
    return model != nullptr;
}

CaptureSlot::Info CaptureSlot::getInfo() const
{
    const juce::SpinLock::ScopedLockType scoped (lock);
    return model != nullptr ? model->info : Info {};
}

juce::File CaptureSlot::getFile() const
{
    const juce::SpinLock::ScopedLockType scoped (lock);
    return model != nullptr ? model->file : juce::File();
}

int CaptureSlot::getLatencySamples() const
{
    const juce::SpinLock::ScopedLockType scoped (lock);
    return model != nullptr && model->info.resampled ? bridgeLatency : 0;
}

void CaptureSlot::process (float* samples, int numSamples)
{
    const juce::SpinLock::ScopedTryLockType scoped (lock);
    if (! scoped.isLocked() || model == nullptr)
        return;
    for (int start = 0; start < numSamples; start += maxBlock)
        model->run (samples + start, std::min (maxBlock, numSamples - start), hostRate);
}
} // namespace septic
