#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace septic
{
/// The suite's palette: rot, rust, bile and bone.
namespace colours
{
    const juce::Colour background { 0xff0a0b08 };
    const juce::Colour panel { 0xff15160f };
    const juce::Colour panelLight { 0xff1f2016 };
    const juce::Colour edge { 0xff3b2a18 };
    const juce::Colour bile { 0xff9fbf2a };
    const juce::Colour toxic { 0xffcde64e };
    const juce::Colour rust { 0xffb4521f };
    const juce::Colour blood { 0xff8e1b12 };
    const juce::Colour bone { 0xffddd3b6 };
    const juce::Colour dim { 0xff8a8470 };
    const juce::Colour track { 0xff26271c };
} // namespace colours

class SepticLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SepticLookAndFeel();

    static juce::Font titleFont (float height);
    static juce::Font labelFont (float height);

    /// Speckles, stains and scratches, generated once per size and reused.
    static juce::Image grime (int width, int height, int seed);

    /// The dripping SEPTIC logo, with a subtitle (RIG, THROAT) beside it.
    static void drawLogo (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& subtitle);

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float minPos,
                           float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
};
} // namespace septic
