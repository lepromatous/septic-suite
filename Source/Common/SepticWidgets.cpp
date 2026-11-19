#include "SepticWidgets.h"

namespace septic
{
// ---------------------------------------------------------------- Knob

Knob::Knob (APVTS& state, const juce::String& parameterID, const juce::String& label) : name (label.toUpperCase())
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (220);
    addAndMakeVisible (slider);

    value.setJustificationType (juce::Justification::centred);
    value.setFont (SepticLookAndFeel::labelFont (12.0f));
    value.setColour (juce::Label::textColourId, colours::dim);
    value.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (value);

    attachment = std::make_unique<APVTS::SliderAttachment> (state, parameterID, slider);
    if (auto* parameter = state.getParameter (parameterID))
        slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    slider.onValueChange = [this] { value.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification); };
    slider.onValueChange();
    slider.setTitle (label);
}

void Knob::setLabel (const juce::String& label)
{
    if (name == label.toUpperCase())
        return;
    name = label.toUpperCase();
    slider.setTitle (label);
    repaint();
}

void Knob::paint (juce::Graphics& g)
{
    g.setColour (colours::bone);
    g.setFont (SepticLookAndFeel::labelFont (12.5f));
    g.drawText (name, getLocalBounds().removeFromTop (16), juce::Justification::centred);
}

void Knob::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (16);
    value.setBounds (area.removeFromBottom (16));
    slider.setBounds (area);
}

// ---------------------------------------------------------------- Fader

Fader::Fader (APVTS& state, const juce::String& parameterID, const juce::String& label) : name (label.toUpperCase())
{
    slider.setSliderStyle (juce::Slider::LinearVertical);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (slider);

    value.setJustificationType (juce::Justification::centred);
    value.setFont (SepticLookAndFeel::labelFont (11.5f));
    value.setColour (juce::Label::textColourId, colours::dim);
    value.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (value);

    attachment = std::make_unique<APVTS::SliderAttachment> (state, parameterID, slider);
    if (auto* parameter = state.getParameter (parameterID))
        slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    slider.onValueChange = [this] { value.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification); };
    slider.onValueChange();
    slider.setTitle (label);
}

void Fader::paint (juce::Graphics& g)
{
    g.setColour (colours::bone);
    g.setFont (SepticLookAndFeel::labelFont (12.0f));
    g.drawText (name, getLocalBounds().removeFromTop (16), juce::Justification::centred);
}

void Fader::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (16);
    value.setBounds (area.removeFromBottom (16));
    slider.setBounds (area.reduced (0, 4));
}

// ---------------------------------------------------------------- Switch

Switch::Switch (APVTS& state, const juce::String& parameterID, const juce::String& label)
{
    button.setButtonText (label);
    addAndMakeVisible (button);
    attachment = std::make_unique<APVTS::ButtonAttachment> (state, parameterID, button);
}

// ---------------------------------------------------------------- ChoiceButtons

ChoiceButtons::ChoiceButtons (APVTS& state, const juce::String& parameterID)
{
    parameter = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (parameterID));
    jassert (parameter != nullptr);
    if (parameter == nullptr)
        return;

    for (int i = 0; i < parameter->choices.size(); ++i)
    {
        auto* button = buttons.add (new juce::TextButton (parameter->choices[i].toUpperCase()));
        button->setClickingTogglesState (false);
        button->onClick = [this, i] { select (i); };
        addAndMakeVisible (button);
    }

    attachment = std::make_unique<juce::ParameterAttachment> (*parameter, [this] (float v) {
        const int index = juce::roundToInt (v);
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == index, juce::dontSendNotification);
    });
    attachment->sendInitialUpdate();
}

void ChoiceButtons::select (int index)
{
    if (attachment != nullptr)
        attachment->setValueAsCompleteGesture (static_cast<float> (index));
}

void ChoiceButtons::resized()
{
    auto area = getLocalBounds();
    const int n = std::max (1, buttons.size());
    const int w = area.getWidth() / n;
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (i == n - 1 ? area : area.removeFromLeft (w).withTrimmedRight (4));
}

// ---------------------------------------------------------------- ChoiceMenu

ChoiceMenu::ChoiceMenu (APVTS& state, const juce::String& parameterID)
{
    if (auto* parameter = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (parameterID)))
        box.addItemList (parameter->choices, 1);
    addAndMakeVisible (box);
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, parameterID, box);
}

// ---------------------------------------------------------------- Panel

Panel::Panel (juce::String panelTitle, int panelSeed) : title (std::move (panelTitle)), seed (panelSeed) {}

void Panel::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (2.0f);
    juce::ColourGradient fill (colours::panelLight, 0.0f, area.getY(), colours::panel, 0.0f, area.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (area, 6.0f);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (area, 6.0f);
    g.reduceClipRegion (clip);
    g.drawImageAt (SepticLookAndFeel::grime (getWidth(), getHeight(), seed), 0, 0);
    g.restoreState();

    g.setColour (colours::edge);
    g.drawRoundedRectangle (area, 6.0f, 1.5f);

    // Title plate.
    auto titleArea = getLocalBounds().reduced (10, 6).removeFromTop (24);
    g.setColour (colours::rust);
    g.fillRect (titleArea.removeFromLeft (4).reduced (0, 3));
    g.setColour (colours::bone);
    g.setFont (SepticLookAndFeel::titleFont (19.0f).withExtraKerningFactor (0.12f));
    g.drawText (title, titleArea.withTrimmedLeft (8), juce::Justification::centredLeft);

    // Screws in the corners.
    for (auto corner : { area.getTopLeft(), area.getTopRight(), area.getBottomLeft(), area.getBottomRight() })
    {
        const auto c = corner + juce::Point<float> (corner.x < area.getCentreX() ? 9.0f : -9.0f, corner.y < area.getCentreY() ? 9.0f : -9.0f);
        g.setColour (juce::Colour (0xff3a382f));
        g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawLine (c.x - 2.5f, c.y - 1.5f, c.x + 2.5f, c.y + 1.5f, 1.2f);
    }
}

juce::Rectangle<int> Panel::contentArea() const
{
    return getLocalBounds().reduced (12, 10).withTrimmedTop (28);
}

void Panel::setHeaderComponent (juce::Component* component)
{
    header = component;
    if (header != nullptr)
        addAndMakeVisible (header);
    resized();
}

void Panel::resized()
{
    if (header != nullptr)
        header->setBounds (getLocalBounds().reduced (12, 8).removeFromTop (22).removeFromRight (58));
}

// ---------------------------------------------------------------- LevelMeter

LevelMeter::LevelMeter (std::atomic<float>& levelSource, juce::String meterCaption)
    : source (levelSource), caption (std::move (meterCaption))
{
    startTimerHz (30);
}

void LevelMeter::timerCallback()
{
    const float level = source.exchange (0.0f);
    shown = std::max (level, shown * 0.86f);
    if (level >= peakHold)
    {
        peakHold = level;
        holdFrames = 45;
    }
    else if (--holdFrames <= 0)
    {
        peakHold *= 0.93f;
    }
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (colours::dim);
    g.setFont (SepticLookAndFeel::labelFont (10.5f));
    g.drawText (caption, area.removeFromBottom (13.0f), juce::Justification::centred);

    const auto bar = area.reduced (area.getWidth() * 0.25f, 2.0f);
    g.setColour (colours::track);
    g.fillRoundedRectangle (bar, 2.0f);

    auto proportion = [] (float gain) {
        const float db = juce::Decibels::gainToDecibels (gain, -60.0f);
        return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    };
    const float p = proportion (shown);
    const auto filled = bar.withTop (bar.getBottom() - bar.getHeight() * p);
    juce::ColourGradient fill (colours::bile, 0.0f, bar.getBottom(), colours::blood, 0.0f, bar.getY(), false);
    fill.addColour (0.82, colours::toxic);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (filled, 2.0f);

    const float hold = bar.getBottom() - bar.getHeight() * proportion (peakHold);
    g.setColour (peakHold >= 0.99f ? colours::blood.brighter (0.4f) : colours::bone);
    g.fillRect (bar.getX(), hold, bar.getWidth(), 1.6f);
}

// ---------------------------------------------------------------- PresetBar

PresetBar::PresetBar (PresetManager& manager) : presets (manager)
{
    addAndMakeVisible (box);
    addAndMakeVisible (previous);
    addAndMakeVisible (next);
    addAndMakeVisible (saveButton);
    addAndMakeVisible (deleteButton);
    box.setTextWhenNothingSelected ("Presets");
    box.onChange = [this] {
        const int index = box.getSelectedItemIndex();
        if (index >= 0 && index != presets.getCurrentIndex())
            presets.load (index);
        deleteButton.setEnabled (presets.isUserPreset (presets.getCurrentIndex()));
    };
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    saveButton.onClick = [this] { save(); };
    deleteButton.onClick = [this] { remove(); };
    presets.onChange = [safe = juce::Component::SafePointer<PresetBar> (this)] {
        if (safe != nullptr)
            safe->refresh();
    };
    refresh();
}

PresetBar::~PresetBar()
{
    presets.onChange = nullptr;
}

void PresetBar::refresh()
{
    box.clear (juce::dontSendNotification);
    const auto names = presets.getAllNames();
    const int factoryCount = presets.getNumFactoryPresets();
    for (int i = 0; i < names.size(); ++i)
    {
        if (i == factoryCount)
            box.addSectionHeading ("Your presets");
        box.addItem (names[i], i + 1);
    }
    box.setSelectedItemIndex (presets.getCurrentIndex(), juce::dontSendNotification);
    deleteButton.setEnabled (presets.isUserPreset (presets.getCurrentIndex()));
}

void PresetBar::step (int delta)
{
    const int count = presets.getAllNames().size();
    if (count > 0)
        presets.load ((presets.getCurrentIndex() + delta + count) % count);
}

void PresetBar::save()
{
    dialog = std::make_unique<juce::AlertWindow> ("Save preset", "Name this tone:", juce::MessageBoxIconType::NoIcon, this);
    dialog->addTextEditor ("name", presets.isUserPreset (presets.getCurrentIndex()) ? presets.getCurrentName() : juce::String());
    dialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result) {
        if (result == 1 && dialog != nullptr)
            presets.saveUserPreset (dialog->getTextEditorContents ("name"));
        dialog.reset();
    }));
}

void PresetBar::remove()
{
    const int index = presets.getCurrentIndex();
    if (! presets.isUserPreset (index))
        return;
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Delete preset",
                                        "Delete \"" + presets.getCurrentName() + "\"?", "Delete", "Cancel", this,
                                        juce::ModalCallbackFunction::create ([this, index] (int result) {
                                            if (result == 1)
                                                presets.deleteUserPreset (index);
                                        }));
}

void PresetBar::resized()
{
    auto area = getLocalBounds();
    deleteButton.setBounds (area.removeFromRight (52));
    area.removeFromRight (6);
    saveButton.setBounds (area.removeFromRight (60));
    area.removeFromRight (10);
    next.setBounds (area.removeFromRight (30));
    area.removeFromRight (4);
    previous.setBounds (area.removeFromLeft (30));
    area.removeFromLeft (4);
    box.setBounds (area);
}

// ---------------------------------------------------------------- Header

Header::Header (juce::String sub, PresetManager& presets, std::atomic<float>& inputLevel, std::atomic<float>& outputLevel)
    : subtitle (std::move (sub)), presetBar (presets), inputMeter (inputLevel, "IN"), outputMeter (outputLevel, "OUT")
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (inputMeter);
    addAndMakeVisible (outputMeter);
}

void Header::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    juce::ColourGradient fill (juce::Colour (0xff11120d), 0.0f, 0.0f, colours::background, 0.0f, area.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRect (area);
    g.drawImageAt (SepticLookAndFeel::grime (getWidth(), getHeight(), 99), 0, 0);
    g.setColour (colours::rust.withAlpha (0.6f));
    g.fillRect (area.withTop (area.getBottom() - 2.0f));

    SepticLookAndFeel::drawLogo (g, getLocalBounds().toFloat().reduced (18.0f, 8.0f).withWidth (360.0f).withTrimmedBottom (10.0f), subtitle);
}

void Header::resized()
{
    auto area = getLocalBounds().reduced (14, 10);
    outputMeter.setBounds (area.removeFromRight (30));
    area.removeFromRight (4);
    inputMeter.setBounds (area.removeFromRight (30));
    area.removeFromRight (18);
    const int presetWidth = std::min (440, area.getWidth() / 2);
    presetBar.setBounds (area.removeFromRight (presetWidth).withSizeKeepingCentre (presetWidth, 30));
}
} // namespace septic
