#include "RigEditor.h"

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
      output (p.apvts, "output", "Output")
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
    for (auto* c : std::initializer_list<juce::Component*> { &rotMode, &rotDrive, &rotTone, &rotLevel, &tight, &sub })
        rotPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &channel, &gain, &bass, &mid, &treble, &presence, &depth, &master, &sag })
        ampPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &cabModel, &loadIR, &irName, &mic, &cabLowCut, &cabHighCut })
        cabPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &thump, &mud, &gut, &bite, &fizz })
        eqPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &delayTime, &delayFeedback, &delayMix })
        delayPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &reverbSize, &reverbPreDelay, &reverbMix })
        reverbPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &input, &output })
        levelPanel.addAndMakeVisible (c);

    irName.setText (processor.getImpulseResponseName(), juce::dontSendNotification);
    irName.setFont (septic::SepticLookAndFeel::labelFont (12.0f));
    irName.setColour (juce::Label::textColourId, septic::colours::dim);
    irName.setJustificationType (juce::Justification::centredLeft);
    loadIR.onClick = [this] { chooseImpulseResponse(); };

    setResizable (true, true);
    setResizeLimits (1080, 660, 1620, 990);
    getConstrainer()->setFixedAspectRatio (1180.0 / 720.0);
    setSize (1180, 720);
}

RigEditor::~RigEditor()
{
    setLookAndFeel (nullptr);
}

void RigEditor::chooseImpulseResponse()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a cabinet impulse response", juce::File(), "*.wav;*.aif;*.aiff");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<RigEditor> (this)] (const juce::FileChooser& fc) {
                              if (safe == nullptr)
                                  return;
                              const auto file = fc.getResult();
                              if (file.existsAsFile() && safe->processor.loadImpulseResponse (file))
                              {
                                  safe->irName.setText (safe->processor.getImpulseResponseName(), juce::dontSendNotification);
                                  if (auto* parameter = safe->processor.apvts.getParameter ("cab"))
                                      parameter->setValueNotifyingHost (parameter->convertTo0to1 (4.0f));
                              }
                          });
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
    {
        auto a = rotPanel.contentArea();
        rotMode.setBounds (a.removeFromTop (30));
        a.removeFromTop (8);
        auto knobs1 = a.removeFromTop (a.getHeight() / 2);
        row (knobs1, { &rotDrive, &rotTone, &rotLevel });
        row (a.reduced (40, 0), { &tight, &sub });
    }
    {
        auto a = ampPanel.contentArea();
        channel.setBounds (a.removeFromTop (30).withTrimmedLeft (a.getWidth() / 4).withTrimmedRight (a.getWidth() / 4));
        a.removeFromTop (8);
        auto knobs1 = a.removeFromTop (a.getHeight() / 2);
        row (knobs1, { &gain, &bass, &mid, &treble });
        row (a, { &presence, &depth, &master, &sag });
    }
    {
        auto a = cabPanel.contentArea();
        auto line = a.removeFromTop (28);
        cabModel.setBounds (line.removeFromLeft (170));
        line.removeFromLeft (8);
        loadIR.setBounds (line);
        irName.setBounds (a.removeFromTop (22));
        a.removeFromTop (6);
        row (a.withTrimmedBottom (20), { &mic, &cabLowCut, &cabHighCut });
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
