#pragma once

#include "Common/SepticWidgets.h"
#include "ThroatProcessor.h"

class ThroatEditor : public juce::AudioProcessorEditor
{
public:
    explicit ThroatEditor (ThroatProcessor&);
    ~ThroatEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    septic::SepticLookAndFeel lookAndFeel;
    septic::Header header;

    septic::Panel cleanPanel { "THROAT", 3 }, gatePanel { "GATE", 5 }, dynamicsPanel { "CRUSH", 7 },
        voicesPanel { "VOICES", 11 }, filthPanel { "FILTH", 13 }, delayPanel { "ECHO", 17 }, reverbPanel { "CRYPT", 19 },
        levelPanel { "LEVELS", 23 };

    septic::Switch gateOn, delayOn, reverbOn;
    septic::Knob lowCut, highCut, gateThreshold, gateRelease, crush, deEss;
    septic::Knob gut, demon, wraith, fry, crust, doubler;
    septic::Knob delayTime, delayFeedback, delayMix, reverbSize, reverbPreDelay, reverbMix, input, output;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThroatEditor)
};
