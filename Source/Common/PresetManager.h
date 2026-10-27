#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace septic
{
/// A factory preset: a name and the parameters it changes, in real units
/// (dB, Hz, 0-10). Anything not listed goes back to its default.
struct FactoryPreset
{
    juce::String name;
    juce::String description;
    std::vector<std::pair<juce::String, float>> values;
};

/// Factory presets plus the user's own, saved as XML in
/// ~/Library/Application Support/Septic Suite/<plugin>/ (macOS) or the
/// equivalent folder elsewhere.
class PresetManager
{
public:
    PresetManager (juce::AudioProcessorValueTreeState& state, std::vector<FactoryPreset> factory, juce::String folderName);

    int getNumFactoryPresets() const { return static_cast<int> (factory.size()); }
    const FactoryPreset& getFactoryPreset (int index) const { return factory[static_cast<size_t> (index)]; }

    /// Factory names first, then user presets.
    juce::StringArray getAllNames() const;
    bool isUserPreset (int index) const { return index >= getNumFactoryPresets(); }

    void load (int index);
    int getCurrentIndex() const { return current; }
    juce::String getCurrentName() const;

    /// Saves the current settings; replaces a user preset of the same name.
    bool saveUserPreset (const juce::String& name);
    bool deleteUserPreset (int index);

    juce::File getUserFolder() const;

    /// Called on the message thread whenever the list or selection changes.
    std::function<void()> onChange;

    /// Remembers the selection inside the plugin state, so a session reopens
    /// showing the preset it was saved with.
    void writeTo (juce::ValueTree& tree) const;
    void readFrom (const juce::ValueTree& tree);

private:
    void loadFactory (const FactoryPreset& preset);
    void refreshUserList();
    void changed();

    juce::AudioProcessorValueTreeState& apvts;
    std::vector<FactoryPreset> factory;
    juce::String folder;
    juce::Array<juce::File> userFiles;
    int current = 0;
};
} // namespace septic
