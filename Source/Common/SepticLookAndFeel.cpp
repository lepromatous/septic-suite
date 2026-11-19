#include "SepticLookAndFeel.h"

namespace septic
{
SepticLookAndFeel::SepticLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colours::background);
    setColour (juce::Label::textColourId, colours::bone);
    setColour (juce::Slider::textBoxTextColourId, colours::bone);
    setColour (juce::ComboBox::backgroundColourId, colours::panel);
    setColour (juce::ComboBox::textColourId, colours::bone);
    setColour (juce::ComboBox::outlineColourId, colours::edge);
    setColour (juce::ComboBox::arrowColourId, colours::bile);
    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::textColourId, colours::bone);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::bile.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId, colours::background);
    setColour (juce::TextButton::buttonColourId, colours::panelLight);
    setColour (juce::TextButton::buttonOnColourId, colours::bile);
    setColour (juce::TextButton::textColourOffId, colours::bone);
    setColour (juce::TextButton::textColourOnId, colours::background);
    setColour (juce::TextEditor::backgroundColourId, colours::panel);
    setColour (juce::TextEditor::textColourId, colours::bone);
    setColour (juce::TextEditor::outlineColourId, colours::edge);
    setColour (juce::AlertWindow::backgroundColourId, colours::panel);
    setColour (juce::AlertWindow::textColourId, colours::bone);
    setColour (juce::AlertWindow::outlineColourId, colours::edge);
}

juce::Font SepticLookAndFeel::titleFont (float height)
{
    // Impact ships with macOS and Windows; elsewhere the bold default stands in.
    return juce::Font (juce::FontOptions ("Impact", height, juce::Font::plain).withFallbacks ({ "Arial Black", "Helvetica" }));
}

juce::Font SepticLookAndFeel::labelFont (float height)
{
    return juce::Font (juce::FontOptions (height, juce::Font::bold));
}

juce::Image SepticLookAndFeel::grime (int width, int height, int seed)
{
    static std::map<juce::String, juce::Image> cache;
    const auto key = juce::String (width) + "x" + juce::String (height) + "/" + juce::String (seed);
    if (auto found = cache.find (key); found != cache.end())
        return found->second;

    juce::Image image (juce::Image::ARGB, std::max (1, width), std::max (1, height), true);
    juce::Graphics g (image);
    juce::Random random (static_cast<juce::int64> (seed) * 7919 + 17);

    // Stains: big soft blotches of rust and bile.
    for (int i = 0; i < 9; ++i)
    {
        const float r = random.nextFloat() * static_cast<float> (std::max (width, height)) * 0.35f + 30.0f;
        const float cx = random.nextFloat() * static_cast<float> (width);
        const float cy = random.nextFloat() * static_cast<float> (height);
        const auto colour = (random.nextBool() ? colours::rust : colours::bile).withAlpha (0.07f + random.nextFloat() * 0.06f);
        juce::ColourGradient stain (colour, cx, cy, colour.withAlpha (0.0f), cx + r, cy, true);
        g.setGradientFill (stain);
        g.fillEllipse (cx - r, cy - r * 0.7f, r * 2.0f, r * 1.4f);
    }

    // Speckles.
    const int specks = width * height / 55;
    for (int i = 0; i < specks; ++i)
    {
        const float x = random.nextFloat() * static_cast<float> (width);
        const float y = random.nextFloat() * static_cast<float> (height);
        const float s = random.nextFloat() * 1.6f + 0.4f;
        g.setColour ((random.nextBool() ? juce::Colours::black : colours::bone).withAlpha (random.nextFloat() * 0.18f));
        g.fillEllipse (x, y, s, s);
    }

    // Scratches.
    for (int i = 0; i < 14; ++i)
    {
        const float x = random.nextFloat() * static_cast<float> (width);
        const float y = random.nextFloat() * static_cast<float> (height);
        const float len = 10.0f + random.nextFloat() * 60.0f;
        const float angle = random.nextFloat() * juce::MathConstants<float>::pi;
        g.setColour (colours::bone.withAlpha (0.05f + random.nextFloat() * 0.05f));
        g.drawLine (x, y, x + std::cos (angle) * len, y + std::sin (angle) * len, 0.6f);
    }

    cache[key] = image;
    return image;
}

void SepticLookAndFeel::drawLogo (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& subtitle)
{
    const float height = area.getHeight();
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (titleFont (height * 0.9f), "SEPTIC", area.getX(), area.getY() + height * 0.78f);
    juce::Path text;
    glyphs.createPath (text);
    const auto bounds = text.getBounds();

    // Drips hang off the bottom of the letters.
    juce::Random random (666);
    juce::Path drips;
    for (int i = 0; i < 9; ++i)
    {
        const float x = bounds.getX() + 6.0f + random.nextFloat() * (bounds.getWidth() - 12.0f);
        const float w = 2.5f + random.nextFloat() * 3.5f;
        const float len = height * (0.08f + random.nextFloat() * 0.32f);
        const float top = bounds.getBottom() - 3.0f;
        drips.addRoundedRectangle (x, top, w, len, w * 0.5f);
        drips.addEllipse (x - w * 0.25f, top + len - w * 0.6f, w * 1.5f, w * 1.6f);
    }

    juce::ColourGradient fill (colours::toxic, 0.0f, bounds.getY(), colours::bile.darker (0.8f), 0.0f,
                               bounds.getBottom() + height * 0.4f, false);
    fill.addColour (0.55, colours::bile);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillPath (text, juce::AffineTransform::translation (2.0f, 3.0f));
    g.setGradientFill (fill);
    g.fillPath (text);
    g.fillPath (drips);

    g.setColour (colours::rust);
    g.setFont (titleFont (height * 0.42f));
    g.drawText (subtitle.toUpperCase(), juce::Rectangle<float> (bounds.getRight() + 10.0f, area.getY() + height * 0.3f, 200.0f, height * 0.5f),
                juce::Justification::centredLeft);
}

void SepticLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                          float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
    const float radius = std::min (area.getWidth(), area.getHeight()) * 0.5f;
    const auto centre = area.getCentre();
    const float arcRadius = radius - 2.0f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Track and value arc.
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::track);
    g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float from = bipolar ? startAngle + static_cast<float> (slider.valueToProportionOfLength (0.0)) * (endAngle - startAngle)
                               : startAngle;
    juce::Path value;
    value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, std::min (from, angle), std::max (from, angle), true);
    g.setColour (slider.isEnabled() ? colours::bile : colours::dim);
    g.strokePath (value, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Knob body: corroded metal.
    const float body = radius * 0.72f;
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (centre.x - body + 1.5f, centre.y - body + 3.0f, body * 2.0f, body * 2.0f);
    juce::ColourGradient metal (juce::Colour (0xff4a463b), centre.x - body * 0.4f, centre.y - body * 0.6f,
                                juce::Colour (0xff121310), centre.x + body * 0.6f, centre.y + body, true);
    g.setGradientFill (metal);
    g.fillEllipse (centre.x - body, centre.y - body, body * 2.0f, body * 2.0f);
    g.setColour (colours::rust.withAlpha (0.55f));
    g.drawEllipse (centre.x - body, centre.y - body, body * 2.0f, body * 2.0f, 1.4f);

    // Knurling.
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    for (int i = 0; i < 24; ++i)
    {
        const float a = static_cast<float> (i) / 24.0f * juce::MathConstants<float>::twoPi;
        const auto p1 = centre.getPointOnCircumference (body * 0.86f, a);
        const auto p2 = centre.getPointOnCircumference (body * 0.98f, a);
        g.drawLine ({ p1, p2 }, 1.0f);
    }

    // Pointer.
    const auto tip = centre.getPointOnCircumference (body * 0.85f, angle);
    const auto base = centre.getPointOnCircumference (body * 0.25f, angle);
    g.setColour (colours::bone);
    g.drawLine ({ base, tip }, 2.6f);
}

void SepticLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                          float, float, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0, 0, style, slider);
        return;
    }
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float cx = area.getCentreX();
    g.setColour (colours::track);
    g.fillRoundedRectangle (cx - 2.5f, area.getY(), 5.0f, area.getHeight(), 2.5f);

    const float zero = static_cast<float> (y) + static_cast<float> (height) * (1.0f - static_cast<float> (slider.valueToProportionOfLength (0.0)));
    g.setColour (colours::bile);
    g.fillRoundedRectangle (cx - 2.5f, std::min (zero, sliderPos), 5.0f, std::abs (zero - sliderPos), 2.5f);

    const juce::Rectangle<float> thumb (cx - 11.0f, sliderPos - 5.0f, 22.0f, 10.0f);
    g.setColour (juce::Colour (0xff35332b));
    g.fillRoundedRectangle (thumb, 2.0f);
    g.setColour (colours::bone);
    g.drawLine (thumb.getX() + 3.0f, sliderPos, thumb.getRight() - 3.0f, sliderPos, 1.6f);
}

void SepticLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    // A stomp LED: lit bile green when the section is in.
    const auto area = button.getLocalBounds().toFloat();
    const float d = std::min (area.getHeight(), 16.0f);
    const juce::Rectangle<float> led (area.getX() + 2.0f, area.getCentreY() - d * 0.5f, d, d);
    const bool on = button.getToggleState();
    if (on)
    {
        g.setColour (colours::toxic.withAlpha (0.25f));
        g.fillEllipse (led.expanded (4.0f));
    }
    g.setColour (on ? colours::toxic : juce::Colour (0xff2a2b22));
    g.fillEllipse (led);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawEllipse (led, 1.2f);

    g.setColour (highlighted ? colours::bone : colours::bone.withAlpha (0.85f));
    g.setFont (labelFont (13.0f));
    g.drawText (button.getButtonText(), area.withTrimmedLeft (d + 8.0f), juce::Justification::centredLeft);
}

void SepticLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    const auto area = button.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = button.getToggleState();
    auto fill = on ? colours::bile : colours::panelLight;
    if (highlighted) fill = fill.brighter (0.08f);
    if (down) fill = fill.darker (0.15f);
    g.setColour (fill);
    g.fillRoundedRectangle (area, 3.0f);
    g.setColour (on ? colours::toxic : colours::edge);
    g.drawRoundedRectangle (area, 3.0f, 1.2f);
}

void SepticLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    g.setColour (button.getToggleState() ? colours::background : colours::bone);
    // Shrink to fit rather than squash or truncate (five pedal modes in a row).
    auto font = getTextButtonFont (button, button.getHeight());
    const auto available = static_cast<float> (button.getWidth() - 8);
    while (font.getHeight() > 9.0f && juce::GlyphArrangement::getStringWidth (font, button.getButtonText()) > available)
        font = font.withHeight (font.getHeight() - 0.5f);
    g.setFont (font);
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.85f);
}

juce::Font SepticLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return titleFont (std::min (17.0f, static_cast<float> (buttonHeight) * 0.6f)).withExtraKerningFactor (0.06f);
}

void SepticLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<int> (width, height).toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (area, 3.0f);
    g.setColour (box.hasKeyboardFocus (false) ? colours::bile : colours::edge);
    g.drawRoundedRectangle (area, 3.0f, 1.2f);

    juce::Path arrow;
    const float ax = area.getRight() - 16.0f, ay = area.getCentreY();
    arrow.addTriangle (ax - 5.0f, ay - 3.0f, ax + 5.0f, ay - 3.0f, ax, ay + 4.0f);
    g.setColour (colours::bile);
    g.fillPath (arrow);
}

juce::Font SepticLookAndFeel::getComboBoxFont (juce::ComboBox&) { return labelFont (14.0f); }
juce::Font SepticLookAndFeel::getPopupMenuFont() { return labelFont (15.0f); }

void SepticLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (colours::panel);
    g.setColour (colours::edge);
    g.drawRect (0, 0, width, height, 1);
}
} // namespace septic
