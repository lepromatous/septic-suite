#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <map>
#include <string>
#include <string_view>

// Helpers that keep parameter declarations short and consistent across the
// suite: units in the label, sensible skews, readable value text.
namespace septic::params
{
using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
using Range = juce::NormalisableRange<float>;

inline juce::ParameterID id (const char* name) { return { name, 1 }; }

inline auto decibels (const char* name, const char* label, float min, float max, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (
        id (name), label, Range (min, max, 0.1f), def,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
            [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
}

/// The 0-10 knob every amp has.
inline auto knob (const char* name, const char* label, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (
        id (name), label, Range (0.0f, 10.0f, 0.01f), def,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 1); }));
}

inline auto amount (const char* name, const char* label, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (
        id (name), label, Range (0.0f, 1.0f, 0.001f), def,
        juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (
            [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }));
}

inline auto hertz (const char* name, const char* label, float min, float max, float def)
{
    Range range (min, max, 1.0f);
    range.setSkewForCentre (std::sqrt (min * max));
    return std::make_unique<juce::AudioParameterFloat> (
        id (name), label, range, def,
        juce::AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (
            [] (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }));
}

inline auto milliseconds (const char* name, const char* label, float min, float max, float def)
{
    Range range (min, max, 1.0f);
    range.setSkewForCentre (std::sqrt (std::max (min, 1.0f) * max));
    return std::make_unique<juce::AudioParameterFloat> (
        id (name), label, range, def,
        juce::AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (
            [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; }));
}

inline auto bipolar (const char* name, const char* label, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (
        id (name), label, Range (-1.0f, 1.0f, 0.01f), def,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 2); }));
}

inline auto toggle (const char* name, const char* label, bool def)
{
    return std::make_unique<juce::AudioParameterBool> (id (name), label, def);
}

inline auto choice (const char* name, const char* label, juce::StringArray options, int def)
{
    return std::make_unique<juce::AudioParameterChoice> (id (name), label, options, def);
}

/// Raw parameter values, resolved once when the processor is built so the
/// audio thread only does allocation-free lookups.
class Reader
{
public:
    explicit Reader (juce::AudioProcessorValueTreeState& state)
    {
        for (auto* parameter : state.processor.getParameters())
            if (auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
                values.emplace (withID->paramID.toStdString(), state.getRawParameterValue (withID->paramID));
    }

    float get (std::string_view name) const
    {
        const auto found = values.find (name);
        jassert (found != values.end());
        return found != values.end() ? found->second->load() : 0.0f;
    }

    bool on (std::string_view name) const { return get (name) >= 0.5f; }
    int index (std::string_view name) const { return juce::roundToInt (get (name)); }

private:
    std::map<std::string, std::atomic<float>*, std::less<>> values;
};
} // namespace septic::params
