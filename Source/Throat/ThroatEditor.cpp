#include "ThroatEditor.h"

ThroatEditor::ThroatEditor (ThroatProcessor& p)
    : AudioProcessorEditor (p),
      header ("Throat", p.presets, p.inputLevel, p.outputLevel),
      gateOn (p.apvts, "gateOn", "ON"),
      delayOn (p.apvts, "delayOn", "ON"),
      reverbOn (p.apvts, "reverbOn", "ON"),
      lowCut (p.apvts, "lowCut", "Low Cut"),
      highCut (p.apvts, "highCut", "High Cut"),
      gateThreshold (p.apvts, "gateThreshold", "Threshold"),
      gateRelease (p.apvts, "gateRelease", "Release"),
      crush (p.apvts, "crush", "Squash"),
      deEss (p.apvts, "deEss", "De-ess"),
      gut (p.apvts, "gut", "Gut -12"),
      demon (p.apvts, "demon", "Demon -7"),
      wraith (p.apvts, "wraith", "Wraith +12"),
      fry (p.apvts, "fry", "Fry"),
      crust (p.apvts, "crust", "Crust"),
      doubler (p.apvts, "double", "Double"),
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
    for (auto* panel : { &cleanPanel, &gatePanel, &dynamicsPanel, &voicesPanel, &filthPanel, &delayPanel, &reverbPanel, &levelPanel })
        addAndMakeVisible (panel);

    gatePanel.setHeaderComponent (&gateOn);
    delayPanel.setHeaderComponent (&delayOn);
    reverbPanel.setHeaderComponent (&reverbOn);

    for (auto* c : std::initializer_list<juce::Component*> { &lowCut, &highCut })
        cleanPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &gateThreshold, &gateRelease })
        gatePanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &crush, &deEss })
        dynamicsPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &gut, &demon, &wraith })
        voicesPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &fry, &crust, &doubler })
        filthPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &delayTime, &delayFeedback, &delayMix })
        delayPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &reverbSize, &reverbPreDelay, &reverbMix })
        reverbPanel.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &input, &output })
        levelPanel.addAndMakeVisible (c);

    setResizable (true, true);
    setResizeLimits (920, 560, 1520, 925);
    getConstrainer()->setFixedAspectRatio (1060.0 / 646.0);
    setSize (1060, 646);
}

ThroatEditor::~ThroatEditor()
{
    setLookAndFeel (nullptr);
}

void ThroatEditor::paint (juce::Graphics& g)
{
    g.fillAll (septic::colours::background);
    g.drawImageAt (septic::SepticLookAndFeel::grime (getWidth(), getHeight(), 77), 0, 0);
}

namespace
{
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

void ThroatEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / 1060.0f;
    auto bounds = juce::Rectangle<int> (0, 0, 1060, 646);

    header.setBounds (bounds.removeFromTop (92));
    bounds.reduce (10, 10);
    auto top = bounds.removeFromTop (262);
    bounds.removeFromTop (10);
    auto bottom = bounds;

    cleanPanel.setBounds (top.removeFromLeft (230));
    top.removeFromLeft (10);
    gatePanel.setBounds (top.removeFromLeft (230));
    top.removeFromLeft (10);
    dynamicsPanel.setBounds (top.removeFromLeft (230));
    top.removeFromLeft (10);
    voicesPanel.setBounds (top);

    filthPanel.setBounds (bottom.removeFromLeft (330));
    bottom.removeFromLeft (10);
    delayPanel.setBounds (bottom.removeFromLeft (250));
    bottom.removeFromLeft (10);
    reverbPanel.setBounds (bottom.removeFromLeft (250));
    bottom.removeFromLeft (10);
    levelPanel.setBounds (bottom);

    row (cleanPanel.contentArea().reduced (0, 20), { &lowCut, &highCut });
    row (gatePanel.contentArea().reduced (0, 20), { &gateThreshold, &gateRelease });
    row (dynamicsPanel.contentArea().reduced (0, 20), { &crush, &deEss });
    row (voicesPanel.contentArea().reduced (0, 20), { &gut, &demon, &wraith });
    row (filthPanel.contentArea().reduced (0, 20), { &fry, &crust, &doubler });
    row (delayPanel.contentArea().reduced (0, 20), { &delayTime, &delayFeedback, &delayMix });
    row (reverbPanel.contentArea().reduced (0, 20), { &reverbSize, &reverbPreDelay, &reverbMix });
    {
        auto a = levelPanel.contentArea();
        input.setBounds (a.removeFromTop (a.getHeight() / 2).reduced (4, 2));
        output.setBounds (a.reduced (4, 2));
    }

    for (auto* c : getChildren())
        c->setTransform (juce::AffineTransform::scale (scale));
}
