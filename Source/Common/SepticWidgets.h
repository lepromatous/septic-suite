#pragma once

#include "PresetManager.h"
#include "SepticLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace septic
{
using APVTS = juce::AudioProcessorValueTreeState;

/// A rotary knob with its name above and its value below.
class Knob : public juce::Component
{
public:
    Knob (APVTS& state, const juce::String& parameterID, const juce::String& label);

    /// Renames the knob (the amp's Gain reads "Drive" on a capture).
    void setLabel (const juce::String& label);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Slider slider;
    juce::String name;
    juce::Label value;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

/// A vertical fader with a caption: the EQ bands.
class Fader : public juce::Component
{
public:
    Fader (APVTS& state, const juce::String& parameterID, const juce::String& label);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Slider slider;
    juce::String name;
    juce::Label value;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

/// Section on/off switch, drawn as a stomp LED.
class Switch : public juce::Component
{
public:
    Switch (APVTS& state, const juce::String& parameterID, const juce::String& label);
    void resized() override { button.setBounds (getLocalBounds()); }

private:
    juce::ToggleButton button;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

/// A row of buttons for a choice parameter (amp channel, pedal mode).
class ChoiceButtons : public juce::Component
{
public:
    ChoiceButtons (APVTS& state, const juce::String& parameterID);
    void resized() override;

private:
    void select (int index);

    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::AudioParameterChoice* parameter = nullptr;
};

/// A drop-down for a choice parameter (cab model).
class ChoiceMenu : public juce::Component
{
public:
    ChoiceMenu (APVTS& state, const juce::String& parameterID);
    void resized() override { box.setBounds (getLocalBounds()); }

private:
    juce::ComboBox box;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

/// A titled, grimy section of the faceplate. Children are laid out by the
/// editor inside contentArea().
class Panel : public juce::Component
{
public:
    explicit Panel (juce::String title, int seed = 1);

    void paint (juce::Graphics&) override;
    juce::Rectangle<int> contentArea() const;

    /// A switch in the title bar, for sections that can be bypassed.
    void setHeaderComponent (juce::Component* component);
    void resized() override;

private:
    juce::String title;
    int seed;
    juce::Component* header = nullptr;
};

/// Peak meter fed by an atomic the processor writes.
class LevelMeter : public juce::Component, private juce::Timer
{
public:
    LevelMeter (std::atomic<float>& source, juce::String caption);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    std::atomic<float>& source;
    juce::String caption;
    float shown = 0.0f, peakHold = 0.0f;
    int holdFrames = 0;
};

/// Preset menu with previous/next, save and delete.
class PresetBar : public juce::Component
{
public:
    explicit PresetBar (PresetManager& manager);
    ~PresetBar() override;
    void resized() override;

private:
    void refresh();
    void step (int delta);
    void save();
    void remove();

    PresetManager& presets;
    juce::ComboBox box;
    juce::TextButton previous { "<" }, next { ">" }, saveButton { "SAVE" }, deleteButton { "DEL" };
    std::unique_ptr<juce::AlertWindow> dialog;
};

/// The strip across the top of each plugin: logo, presets, meters.
class Header : public juce::Component
{
public:
    Header (juce::String subtitle, PresetManager& presets, std::atomic<float>& inputLevel, std::atomic<float>& outputLevel);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::String subtitle;
    PresetBar presetBar;
    LevelMeter inputMeter, outputMeter;
};
} // namespace septic
