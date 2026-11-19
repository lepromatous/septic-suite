#include "RigEditor.h"

#include "BinaryData.h"

/// The TONE3000 logo as a button: always there, always one click away.
class RigEditor::Tone3000Button : public juce::Button
{
public:
    Tone3000Button() : juce::Button ("Browse TONE3000")
    {
        logo = juce::ImageCache::getFromMemory (BinaryData::TONE3000logo_png, BinaryData::TONE3000logo_pngSize);
        setTooltip ("Find amp captures, pedals and cab IRs on TONE3000");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto area = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (septic::colours::panel.brighter (over ? 0.12f : 0.0f).darker (down ? 0.2f : 0.0f));
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (over ? septic::colours::bile : septic::colours::edge);
        g.drawRoundedRectangle (area, 5.0f, 1.2f);
        auto inner = area.reduced (10.0f, 6.0f);
        g.setColour (septic::colours::dim);
        g.setFont (septic::SepticLookAndFeel::labelFont (10.5f));
        g.drawText ("FIND TONES ON", inner.removeFromTop (12.0f), juce::Justification::centred);
        g.drawImage (logo, inner.reduced (0.0f, 2.0f), juce::RectanglePlacement::centred);
    }

private:
    juce::Image logo;
};

RigEditor::RigEditor (RigProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      header ("Rig", p.presets, p.inputLevel, p.outputLevel),
      gateOn (p.apvts, "gateOn", "ON"),
      cabOn (p.apvts, "cabOn", "ON"),
      delayOn (p.apvts, "delayOn", "ON"),
      reverbOn (p.apvts, "reverbOn", "ON"),
      gateThreshold (p.apvts, "gateThreshold", "Threshold"),
      gateRelease (p.apvts, "gateRelease", "Release"),
      rotMode (p.apvts, "rotMode"),
      rotDrive (p.apvts, "rotDrive", "Drive"),
      rotTone (p.apvts, "rotTone", "Tone"),
      rotLevel (p.apvts, "rotLevel", "Level"),
      tight (p.apvts, "tight", "Tight"),
      sub (p.apvts, "sub", "Sub"),
      channel (p.apvts, "channel"),
      gain (p.apvts, "gain", "Gain"),
      bass (p.apvts, "bass", "Bass"),
      mid (p.apvts, "mid", "Mid"),
      treble (p.apvts, "treble", "Treble"),
      presence (p.apvts, "presence", "Presence"),
      depth (p.apvts, "depth", "Depth"),
      master (p.apvts, "master", "Master"),
      sag (p.apvts, "sag", "Sag"),
      cabModel (p.apvts, "cab"),
      mic (p.apvts, "mic", "Mic"),
      cabLowCut (p.apvts, "cabLowCut", "Low Cut"),
      cabHighCut (p.apvts, "cabHighCut", "High Cut"),
      thump (p.apvts, "eqThump", "Thump"),
      mud (p.apvts, "eqMud", "Mud"),
      gut (p.apvts, "eqGut", "Gut"),
      bite (p.apvts, "eqBite", "Bite"),
      fizz (p.apvts, "eqFizz", "Fizz"),
      delayTime (p.apvts, "delayTime", "Time"),
      delayFeedback (p.apvts, "delayFeedback", "Repeats"),
      delayMix (p.apvts, "delayMix", "Mix"),
      reverbSize (p.apvts, "reverbSize", "Size"),
      reverbPreDelay (p.apvts, "reverbPreDelay", "Pre-delay"),
      reverbMix (p.apvts, "reverbMix", "Mix"),
      input (p.apvts, "input", "Input"),
      output (p.apvts, "output", "Output"),
      tone3000Button (std::make_unique<Tone3000Button>()),
      ampCard (p, RigProcessor::Slot::amp, [this] (RigProcessor::Slot s, int id) { openBrowser (s, id); },
               [this] (RigProcessor::Slot s) { browser.redownload (s); }),
      pedalCard (p, RigProcessor::Slot::pedal, [this] (RigProcessor::Slot s, int id) { openBrowser (s, id); },
                 [this] (RigProcessor::Slot s) { browser.redownload (s); }),
      cabCard (p, RigProcessor::Slot::cab, [this] (RigProcessor::Slot s, int id) { openBrowser (s, id); },
               [this] (RigProcessor::Slot s) { browser.redownload (s); }),
      browser (p)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (header);

    for (auto* panel : { &gatePanel, &rotPanel, &ampPanel, &cabPanel, &eqPanel, &delayPanel, &reverbPanel, &levelPanel })
        addAndMakeVisible (panel);

    gatePanel.setHeaderComponent (&gateOn);
    cabPanel.setHeaderComponent (&cabOn);
    delayPanel.setHeaderComponent (&delayOn);
    reverbPanel.setHeaderComponent (&reverbOn);

    for (auto* c : std::initializer_list<juce::Component*> { &gateThreshold, &gateRelease })
        gatePanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &rotMode, &rotDrive, &rotTone, &rotLevel, &tight, &sub, &pedalCard })
        rotPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &channel, &gain, &bass, &mid, &treble, &presence, &depth, &master, &sag, &ampCard })
        ampPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &cabModel, &cabCard, &mic, &cabLowCut, &cabHighCut })
        cabPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &thump, &mud, &gut, &bite, &fizz })
        eqPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &delayTime, &delayFeedback, &delayMix })
        delayPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &reverbSize, &reverbPreDelay, &reverbMix })
        reverbPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &input, &output })
        levelPanel.addAndMakeVisible (c);

    addAndMakeVisible (*tone3000Button);
    tone3000Button->onClick = [this] { browser.openFor (RigProcessor::Slot::amp); };
    addChildComponent (browser);

    processor.onSourcesChanged = [safe = juce::Component::SafePointer<RigEditor> (this)] {
        if (safe != nullptr)
            safe->refreshCards();
    };
    startTimerHz (10);

    setResizable (true, true);
    setResizeLimits (1080, 660, 1620, 990);
    getConstrainer()->setFixedAspectRatio (1180.0 / 720.0);
    setSize (1180, 720);
}

RigEditor::~RigEditor()
{
    processor.onSourcesChanged = nullptr;
    setLookAndFeel (nullptr);
}

void RigEditor::openBrowser (RigProcessor::Slot slot, int toneId)
{
    if (toneId > 0)
        browser.openTone (toneId, slot);
    else
        browser.openFor (slot);
}

void RigEditor::refreshCards()
{
    ampCard.refresh();
    pedalCard.refresh();
    cabCard.refresh();
}

void RigEditor::timerCallback()
{
    // Capture mode swaps knobs for the capture card: re-lay out on change.
    const int ch = static_cast<int> (processor.apvts.getRawParameterValue ("channel")->load());
    const int rot = static_cast<int> (processor.apvts.getRawParameterValue ("rotMode")->load());
    if (ch != shownChannel || rot != shownRotMode)
        resized();
}

void RigEditor::paint (juce::Graphics& g)
{
    g.fillAll (septic::colours::background);
    g.drawImageAt (septic::SepticLookAndFeel::grime (getWidth(), getHeight(), 42), 0, 0);
}

namespace
{
/// Lays components out left to right in equal cells.
void row (juce::Rectangle<int> area, std::initializer_list<juce::Component*> items, int gap = 6)
{
    const int n = static_cast<int> (items.size());
    const int w = (area.getWidth() - gap * (n - 1)) / n;
    for (auto* item : items)
    {
        item->setBounds (area.removeFromLeft (w));
        area.removeFromLeft (gap);
    }
}
} // namespace

void RigEditor::resized()
{
    // Everything is laid out on a 1180 x 720 grid and scaled.
    const float scale = static_cast<float> (getWidth()) / 1180.0f;
    auto bounds = juce::Rectangle<int> (0, 0, 1180, 720);

    header.setBounds (bounds.removeFromTop (92));
    tone3000Button->setBounds (400, 22, 200, 50);
    browser.setBounds (0, 0, 1180, 720);
    bounds.reduce (10, 10);
    auto top = bounds.removeFromTop (300);
    bounds.removeFromTop (10);
    auto bottom = bounds;

    gatePanel.setBounds (top.removeFromLeft (170));
    top.removeFromLeft (10);
    rotPanel.setBounds (top.removeFromLeft (330));
    top.removeFromLeft (10);
    ampPanel.setBounds (top);

    cabPanel.setBounds (bottom.removeFromLeft (310));
    bottom.removeFromLeft (10);
    eqPanel.setBounds (bottom.removeFromLeft (290));
    bottom.removeFromLeft (10);
    delayPanel.setBounds (bottom.removeFromLeft (172));
    bottom.removeFromLeft (10);
    reverbPanel.setBounds (bottom.removeFromLeft (172));
    bottom.removeFromLeft (10);
    levelPanel.setBounds (bottom);

    {
        auto a = gatePanel.contentArea();
        gateThreshold.setBounds (a.removeFromTop (a.getHeight() / 2).reduced (8, 2));
        gateRelease.setBounds (a.reduced (8, 2));
    }
    shownChannel = static_cast<int> (processor.apvts.getRawParameterValue ("channel")->load());
    shownRotMode = static_cast<int> (processor.apvts.getRawParameterValue ("rotMode")->load());
    const bool ampIsCapture = shownChannel == RigProcessor::captureChannel;
    const bool rotIsCapture = shownRotMode == RigProcessor::captureRotMode;
    {
        auto a = rotPanel.contentArea();
        rotMode.setBounds (a.removeFromTop (30));
        a.removeFromTop (8);
        auto knobs1 = a.removeFromTop (a.getHeight() / 2);
        rotDrive.setVisible (! rotIsCapture);
        rotTone.setVisible (! rotIsCapture);
        pedalCard.setVisible (rotIsCapture);
        if (rotIsCapture)
        {
            pedalCard.setBounds (knobs1.reduced (0, 4));
            row (a, { &rotLevel, &tight, &sub });
        }
        else
        {
            row (knobs1, { &rotDrive, &rotTone, &rotLevel });
            row (a.reduced (40, 0), { &tight, &sub });
        }
    }
    {
        auto a = ampPanel.contentArea();
        channel.setBounds (a.removeFromTop (30).withTrimmedLeft (a.getWidth() / 6).withTrimmedRight (a.getWidth() / 6));
        a.removeFromTop (8);
        auto knobs1 = a.removeFromTop (a.getHeight() / 2);
        depth.setVisible (! ampIsCapture);
        sag.setVisible (! ampIsCapture);
        ampCard.setVisible (ampIsCapture);
        gain.setLabel (ampIsCapture ? "Drive" : "Gain");
        master.setLabel (ampIsCapture ? "Level" : "Master");
        if (ampIsCapture)
        {
            ampCard.setBounds (knobs1.reduced (0, 4));
            row (a, { &gain, &bass, &mid, &treble, &presence, &master });
        }
        else
        {
            row (knobs1, { &gain, &bass, &mid, &treble });
            row (a, { &presence, &depth, &master, &sag });
        }
    }
    {
        auto a = cabPanel.contentArea();
        cabModel.setBounds (a.removeFromTop (28));
        a.removeFromTop (6);
        cabCard.setBounds (a.removeFromTop (84));
        a.removeFromTop (4);
        row (a, { &mic, &cabLowCut, &cabHighCut });
    }
    row (eqPanel.contentArea(), { &thump, &mud, &gut, &bite, &fizz }, 4);
    {
        auto a = delayPanel.contentArea();
        const int h = a.getHeight() / 3;
        delayTime.setBounds (a.removeFromTop (h));
        delayFeedback.setBounds (a.removeFromTop (h));
        delayMix.setBounds (a);
    }
    {
        auto a = reverbPanel.contentArea();
        const int h = a.getHeight() / 3;
        reverbSize.setBounds (a.removeFromTop (h));
        reverbPreDelay.setBounds (a.removeFromTop (h));
        reverbMix.setBounds (a);
    }
    {
        auto a = levelPanel.contentArea();
        input.setBounds (a.removeFromTop (a.getHeight() / 2).reduced (6, 4));
        output.setBounds (a.reduced (6, 4));
    }

    for (auto* c : getChildren())
        c->setTransform (juce::AffineTransform::scale (scale));
}
