// Offline renderer for listening tests and A/B comparisons. Runs a WAV file
// through Septic Rig or Septic Throat (built from this source tree, so no
// install is needed) or through any installed Audio Unit / VST3, such as a
// commercial amp sim to compare against.
//
//   SepticRender --plugin rig --preset 2 --in di.wav --out rig.wav
//   SepticRender --plugin rig --set gain=8 --set channel=1 --in di.wav --out rig.wav
//   SepticRender --plugin "Fortin Nameless Suite X" --in di.wav --out nameless.wav
//   SepticRender --plugin "Fortin Nameless Suite X" --params      (list parameters)
//   SepticRender --plugin rig --presets                           (list factory presets)

#include "Rig/RigProcessor.h"
#include "Throat/ThroatProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
constexpr int blockSize = 512;

juce::AudioBuffer<float> readWav (const juce::File& file, double& rate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return {};
    rate = reader->sampleRate;
    juce::AudioBuffer<float> buffer (static_cast<int> (reader->numChannels), static_cast<int> (reader->lengthInSamples));
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);
    return buffer;
}

void writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double rate)
{
    file.deleteFile();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    if (stream == nullptr)
        return;
    const auto options = juce::AudioFormatWriterOptions {}
                             .withSampleRate (rate)
                             .withNumChannels (buffer.getNumChannels())
                             .withBitsPerSample (24);
    if (auto writer = format.createWriterFor (stream, options))
        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

std::unique_ptr<juce::AudioPluginInstance> loadExternal (const juce::String& name, double rate, juce::String& error)
{
    juce::AudioPluginFormatManager formats;
    juce::addDefaultFormatsToManager (formats);
    juce::KnownPluginList list;
    for (auto* format : formats.getFormats())
    {
        for (const auto& path : format->searchPathsForPlugins (format->getDefaultLocationsToSearch(), true, false))
        {
            if (! path.containsIgnoreCase (name) && ! format->getNameOfPluginFromIdentifier (path).containsIgnoreCase (name))
                continue;
            juce::OwnedArray<juce::PluginDescription> found;
            list.scanAndAddFile (path, true, found, *format);
            for (auto* description : found)
                if (description->name.containsIgnoreCase (name))
                    if (auto instance = formats.createPluginInstance (*description, rate, blockSize, error))
                    {
                        std::cerr << "loaded " << description->pluginFormatName << " " << description->name << "\n";
                        return instance;
                    }
        }
    }
    if (error.isEmpty())
        error = "no plugin named \"" + name + "\" found";
    return nullptr;
}

bool setByName (juce::AudioProcessor& processor, const juce::String& assignment)
{
    const auto key = assignment.upToFirstOccurrenceOf ("=", false, false).trim();
    const auto valueText = assignment.fromFirstOccurrenceOf ("=", false, false).trim();
    for (auto* parameter : processor.getParameters())
    {
        auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter);
        const bool matches = (withID != nullptr && withID->paramID == key) || parameter->getName (100) == key;
        if (! matches)
            continue;
        // Real units for our own ranged parameters; normalised 0-1 (or the
        // parameter's own text) for anything else.
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter); ranged != nullptr && withID != nullptr
                                                                                && dynamic_cast<juce::AudioPluginInstance*> (&processor) == nullptr)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (valueText.getFloatValue()));
        else if (valueText.endsWithChar ('n'))
            parameter->setValueNotifyingHost (valueText.dropLastCharacters (1).getFloatValue());
        else
            parameter->setValueNotifyingHost (parameter->getValueForText (valueText));
        return true;
    }
    std::cerr << "no parameter " << key << "\n";
    return false;
}

void listParameters (juce::AudioProcessor& processor)
{
    int index = 0;
    for (auto* parameter : processor.getParameters())
    {
        auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter);
        std::cout << index++ << "\t" << (withID != nullptr ? withID->paramID : juce::String()) << "\t" << parameter->getName (100)
                  << "\t" << parameter->getValue() << "\t" << parameter->getCurrentValueAsText() << "\n";
    }
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;

    juce::String pluginName = "rig", inPath, outPath, statePath, saveStatePath;
    int preset = -1;
    double gainDb = 0.0;
    bool listParams = false, listPresets = false;
    juce::StringArray assignments;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        auto next = [&] { return i + 1 < argc ? juce::String (argv[++i]) : juce::String(); };
        if (a == "--plugin") pluginName = next();
        else if (a == "--in") inPath = next();
        else if (a == "--out") outPath = next();
        else if (a == "--preset") preset = next().getIntValue();
        else if (a == "--set") assignments.add (next());
        else if (a == "--gain") gainDb = next().getDoubleValue();
        else if (a == "--state") statePath = next();
        else if (a == "--save-state") saveStatePath = next();
        else if (a == "--params") listParams = true;
        else if (a == "--presets") listPresets = true;
        else if (a == "--dump-cabs")
        {
            // Writes each built-in cab's impulse response, for inspection.
            const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (next());
            folder.createDirectory();
            for (int model = 0; model < septic::CabImpulse::modelCount; ++model)
            {
                const auto ir = septic::CabImpulse::generate (static_cast<septic::CabImpulse::Model> (model), 48000.0);
                juce::AudioBuffer<float> buffer (1, static_cast<int> (ir.size()));
                buffer.copyFrom (0, 0, ir.data(), static_cast<int> (ir.size()));
                writeWav (folder.getChildFile ("cab" + juce::String (model) + ".wav"), buffer, 48000.0);
            }
            return 0;
        }
        else
        {
            std::cerr << "unknown argument " << a << "\n";
            return 2;
        }
    }

    const auto cwd = juce::File::getCurrentWorkingDirectory();
    double rate = 48000.0;
    juce::AudioBuffer<float> input;
    if (inPath.isNotEmpty())
    {
        input = readWav (cwd.getChildFile (inPath), rate);
        if (input.getNumSamples() == 0)
        {
            std::cerr << "could not read " << inPath << "\n";
            return 1;
        }
    }

    std::unique_ptr<juce::AudioProcessor> processor;
    septic::PresetManager* presets = nullptr;
    if (pluginName == "rig")
    {
        auto rig = std::make_unique<RigProcessor>();
        presets = &rig->presets;
        processor = std::move (rig);
    }
    else if (pluginName == "throat")
    {
        auto throat = std::make_unique<ThroatProcessor>();
        presets = &throat->presets;
        processor = std::move (throat);
    }
    else
    {
        juce::String error;
        processor = loadExternal (pluginName, rate, error);
        if (processor == nullptr)
        {
            std::cerr << error << "\n";
            return 1;
        }
    }

    if (listPresets && presets != nullptr)
    {
        for (int p = 0; p < presets->getNumFactoryPresets(); ++p)
            std::cout << p << "\t" << presets->getFactoryPreset (p).name << "\n";
        return 0;
    }

    if (statePath.isNotEmpty())
    {
        juce::MemoryBlock state;
        cwd.getChildFile (statePath).loadFileAsData (state);
        processor->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    }
    if (preset >= 0)
    {
        if (presets != nullptr)
            presets->load (preset);
        else
            processor->setCurrentProgram (preset);
    }
    for (const auto& assignment : assignments)
        setByName (*processor, assignment);

    if (listParams)
    {
        listParameters (*processor);
        return 0;
    }
    if (input.getNumSamples() == 0 || outPath.isEmpty())
    {
        std::cerr << "need --in and --out\n";
        return 2;
    }

    // Mono in, stereo out: how a guitar or vocal track feeds an insert.
    const int inputs = 1, outputs = 2;
    auto layout = processor->getBusesLayout();
    if (! layout.inputBuses.isEmpty())
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
    if (! layout.outputBuses.isEmpty())
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (! processor->setBusesLayout (layout))
    {
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        processor->setBusesLayout (layout);
    }
    const int channelsIn = processor->getTotalNumInputChannels();
    const int channels = std::max ({ channelsIn, processor->getTotalNumOutputChannels(), outputs });
    juce::ignoreUnused (inputs);

    processor->setRateAndBufferSizeDetails (rate, blockSize);
    processor->setNonRealtime (true);
    processor->prepareToPlay (rate, blockSize);
    const int latency = processor->getLatencySamples();

    // Commercial plugins load IRs and models on background threads: give
    // them time, and a second of silence, before the take starts.
    juce::Thread::sleep (1500);
    juce::AudioBuffer<float> block (channels, blockSize);
    juce::MidiBuffer midi;
    for (int i = 0; i < static_cast<int> (rate) / blockSize; ++i)
    {
        block.clear();
        processor->processBlock (block, midi);
    }

    const float inGain = static_cast<float> (septic::dbToGain (gainDb));
    const int tail = static_cast<int> (rate * 1.0);
    const int total = input.getNumSamples() + tail + latency;
    juce::AudioBuffer<float> rendered (outputs, total);
    for (int start = 0; start < total; start += blockSize)
    {
        const int n = std::min (blockSize, total - start);
        juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), channels, n);
        view.clear();
        for (int c = 0; c < std::max (1, channelsIn); ++c)
            if (start < input.getNumSamples())
                view.addFrom (c, 0, input, 0, start, std::min (n, input.getNumSamples() - start), inGain);
        processor->processBlock (view, midi);
        for (int c = 0; c < outputs; ++c)
            rendered.copyFrom (c, start, view, std::min (c, processor->getTotalNumOutputChannels() - 1), 0, n);
    }
    processor->releaseResources();

    juce::AudioBuffer<float> aligned (outputs, total - latency);
    for (int c = 0; c < outputs; ++c)
        aligned.copyFrom (c, 0, rendered, c, latency, total - latency);
    writeWav (cwd.getChildFile (outPath), aligned, rate);

    if (saveStatePath.isNotEmpty())
    {
        juce::MemoryBlock state;
        processor->getStateInformation (state);
        cwd.getChildFile (saveStatePath).replaceWithData (state.getData(), state.getSize());
    }
    std::cerr << "wrote " << outPath << " (latency " << latency << ")\n";
    return 0;
}
