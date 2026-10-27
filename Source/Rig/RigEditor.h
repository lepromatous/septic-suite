#pragma once

#include "Common/SepticWidgets.h"
#include "RigProcessor.h"

class RigEditor : public juce::AudioProcessorEditor
{
public:
    explicit RigEditor (RigProcessor&);
    ~RigEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void chooseImpulseResponse();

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
    juce::TextButton loadIR { "LOAD IR" };
    juce::Label irName;
    septic::Knob mic, cabLowCut, cabHighCut;
    septic::Fader thump, mud, gut, bite, fizz;
    septic::Knob delayTime, delayFeedback, delayMix;
    septic::Knob reverbSize, reverbPreDelay, reverbMix;
    septic::Knob input, output;

    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigEditor)
};
