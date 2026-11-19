#pragma once

#include "Common/SepticWidgets.h"
#include "RigProcessor.h"
#include "ToneBrowser.h"

class RigEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RigEditor (RigProcessor&);
    ~RigEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /// For tests and screenshots.
    ToneBrowser& getToneBrowser() { return browser; }

private:
    void timerCallback() override;
    void openBrowser (RigProcessor::Slot slot, int toneId);
    void refreshCards();

    RigProcessor& processor;
    septic::SepticLookAndFeel lookAndFeel;
    septic::Header header;

    septic::Panel gatePanel { "GATE", 3 }, rotPanel { "ROT", 5 }, ampPanel { "AMP", 7 }, cabPanel { "CAB", 11 },
        eqPanel { "EQ", 13 }, delayPanel { "DRIP", 17 }, reverbPanel { "SEWER", 19 }, levelPanel { "LEVELS", 23 };

    septic::Switch gateOn, cabOn, delayOn, reverbOn;
    septic::Knob gateThreshold, gateRelease;
    septic::ChoiceButtons rotMode;
    septic::Knob rotDrive, rotTone, rotLevel, tight, sub;
    septic::ChoiceButtons channel;
    septic::Knob gain, bass, mid, treble, presence, depth, master, sag;
    septic::ChoiceMenu cabModel;
    septic::Knob mic, cabLowCut, cabHighCut;
    septic::Fader thump, mud, gut, bite, fizz;
    septic::Knob delayTime, delayFeedback, delayMix;
    septic::Knob reverbSize, reverbPreDelay, reverbMix;
    septic::Knob input, output;

    /// The persistent way into TONE3000, in the header.
    class Tone3000Button;
    std::unique_ptr<Tone3000Button> tone3000Button;
    CaptureCard ampCard, pedalCard, cabCard;
    int shownChannel = -1, shownRotMode = -1;

    // Last, so it sits on top of everything.
    ToneBrowser browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigEditor)
};
