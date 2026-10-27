#include "ThroatProcessor.h"
#include "ThroatEditor.h"

ThroatProcessor::ThroatProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SepticThroat", createLayout()),
      presets (apvts, factoryPresets(), "Throat"),
      read (apvts)
{
}

juce::AudioProcessorValueTreeState::ParameterLayout ThroatProcessor::createLayout()
{
    using namespace septic::params;
    Layout layout;

    layout.add (decibels ("input", "Input", -24.0f, 24.0f, 0.0f));
    layout.add (hertz ("lowCut", "Low Cut", 20.0f, 1000.0f, 90.0f));
    layout.add (hertz ("highCut", "High Cut", 1000.0f, 20000.0f, 16000.0f));

    layout.add (toggle ("gateOn", "Gate", true));
    layout.add (decibels ("gateThreshold", "Gate Threshold", -90.0f, -20.0f, -50.0f));
    layout.add (milliseconds ("gateRelease", "Gate Release", 10.0f, 600.0f, 120.0f));

    layout.add (amount ("crush", "Crush", 0.45f));
    layout.add (amount ("deEss", "De-ess", 0.3f));

    layout.add (amount ("gut", "Gut", 0.0f));
    layout.add (amount ("demon", "Demon", 0.0f));
    layout.add (amount ("wraith", "Wraith", 0.0f));

    layout.add (amount ("fry", "Fry", 0.25f));
    layout.add (amount ("crust", "Crust", 0.0f));
    layout.add (amount ("double", "Double", 0.15f));

    layout.add (toggle ("delayOn", "Echo", false));
    layout.add (milliseconds ("delayTime", "Echo Time", 40.0f, 1500.0f, 360.0f));
    layout.add (amount ("delayFeedback", "Echo Feedback", 0.3f));
    layout.add (amount ("delayMix", "Echo Mix", 0.2f));

    layout.add (toggle ("reverbOn", "Crypt", true));
    layout.add (amount ("reverbSize", "Crypt Size", 0.55f));
    layout.add (milliseconds ("reverbPreDelay", "Crypt Pre-delay", 0.0f, 200.0f, 40.0f));
    layout.add (amount ("reverbMix", "Crypt Mix", 0.12f));

    layout.add (decibels ("output", "Output", -36.0f, 12.0f, 0.0f));
    return layout;
}

std::vector<septic::FactoryPreset> ThroatProcessor::factoryPresets()
{
    return {
        { "Gutter Growl", "Death metal low growl: an octave-down shadow and grit under the voice.",
          { { "crush", 0.6f }, { "gut", 0.5f }, { "fry", 0.45f }, { "double", 0.25f }, { "reverbMix", 0.1f } } },

        { "Cavern Possession", "Something crawled out of the pit: two sub voices, a wet cave.",
          { { "crush", 0.6f }, { "gut", 0.75f }, { "demon", 0.4f }, { "fry", 0.35f }, { "highCut", 9000.0f },
            { "reverbSize", 0.8f }, { "reverbPreDelay", 70.0f }, { "reverbMix", 0.3f } } },

        { "Pig Squeal", "Slam squeals: pitched up, shredded and gurgling.",
          { { "crush", 0.7f }, { "wraith", 0.55f }, { "fry", 0.65f }, { "crust", 0.15f }, { "lowCut", 200.0f },
            { "reverbMix", 0.08f } } },

        { "Crust Shout", "D-beat vocals through a blown PA horn, slapback echo.",
          { { "crush", 0.75f }, { "fry", 0.7f }, { "crust", 0.4f }, { "lowCut", 280.0f }, { "highCut", 6500.0f },
            { "delayOn", 1 }, { "delayTime", 115.0f }, { "delayFeedback", 0.15f }, { "delayMix", 0.25f },
            { "reverbOn", 0 } } },

        { "Sermon of Rot", "Doom chant: doubled wide, a fifth below, a long dark hall.",
          { { "crush", 0.45f }, { "demon", 0.35f }, { "gut", 0.2f }, { "double", 0.6f }, { "fry", 0.15f },
            { "delayOn", 1 }, { "delayTime", 520.0f }, { "delayFeedback", 0.35f }, { "delayMix", 0.15f },
            { "reverbSize", 0.85f }, { "reverbMix", 0.35f } } },

        { "Dry Scream", "Black and death metal highs: compressed, raspy, de-essed hard.",
          { { "crush", 0.7f }, { "deEss", 0.55f }, { "fry", 0.4f }, { "double", 0.2f }, { "reverbMix", 0.08f } } },
    };
}

const juce::String ThroatProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets.getNumFactoryPresets()) ? presets.getFactoryPreset (index).name : juce::String();
}

bool ThroatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo())
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void ThroatProcessor::prepareToPlay (double newSampleRate, int maximumBlockSize)
{
    sampleRate = newSampleRate;
    const auto maxBlock = static_cast<size_t> (std::max (1, maximumBlockSize));

    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing (maxBlock);
    setLatencySamples (juce::roundToInt (oversampling->getLatencyInSamples()));

    mono.setSize (1, static_cast<int> (maxBlock));
    reverbBuffer.setSize (2, static_cast<int> (maxBlock));

    lastLowCut = lastHighCut = -1.0f;
    gate.prepare (sampleRate);
    compressor.prepare (sampleRate);
    deEsser.prepare (sampleRate);
    for (auto* shifter : { &gutShifter, &demonShifter, &wraithShifter })
        shifter->prepare (sampleRate);
    gutShifter.setSemitones (-12.0);
    demonShifter.setSemitones (-7.0);
    wraithShifter.setSemitones (12.0);
    gutTone.setLowPass (sampleRate, 2300.0, 0.6);
    demonTone.setLowPass (sampleRate, 3200.0, 0.6);
    wraithTone.setHighPass (sampleRate, 350.0, 0.6);
    fry.prepare (sampleRate * 2.0);
    crusher.reset();
    doubler.prepare (sampleRate);
    delay.prepare (sampleRate);
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    reverbPreDelay.prepare (static_cast<int> (sampleRate * 0.25));
    reverbLowCut.setHighPass (sampleRate, 220.0, 0.7071);
    reverbHighCut.setLowPass (sampleRate, 6500.0, 0.7071);

    for (auto* s : { &inputGain, &outputGain, &gutMix, &demonMix, &wraithMix, &doubleMix, &delayBlend, &reverbBlend })
        s->prepare (sampleRate, 30.0);

    updateDSP();
    inputGain.snap (septic::dbToGain (read.get ("input")));
    outputGain.snap (septic::dbToGain (read.get ("output")));
    gutMix.snap (read.get ("gut"));
    demonMix.snap (read.get ("demon"));
    wraithMix.snap (read.get ("wraith"));
    doubleMix.snap (read.get ("double"));
    delayBlend.snap (read.on ("delayOn") ? 1.0 : 0.0);
    reverbBlend.snap (read.on ("reverbOn") ? read.get ("reverbMix") : 0.0);
    delay.snap();
}

void ThroatProcessor::updateDSP()
{
    const float low = read.get ("lowCut");
    if (! juce::approximatelyEqual (low, lastLowCut))
    {
        lowCut.setHighPass (sampleRate, low, 0.7071);
        lowCut2.setHighPass (sampleRate, low, 0.7071);
        lastLowCut = low;
    }
    const float high = read.get ("highCut");
    if (! juce::approximatelyEqual (high, lastHighCut))
    {
        highCut.setLowPass (sampleRate, high, 0.7071);
        highCut2.setLowPass (sampleRate, high, 0.7071);
        lastHighCut = high;
    }

    gate.setParameters (read.get ("gateThreshold"), read.get ("gateRelease"));
    compressor.setAmount (read.get ("crush"));
    deEsser.setAmount (read.get ("deEss"));
    fry.setAmount (read.get ("fry"));
    crusher.setAmount (read.get ("crust"));
    delay.setParameters (read.get ("delayTime"), read.get ("delayFeedback"), read.get ("delayMix"));

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.5f + 0.49f * read.get ("reverbSize");
    rp.damping = 0.6f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    reverb.setParameters (rp);

    inputGain.setTarget (septic::dbToGain (read.get ("input")));
    outputGain.setTarget (septic::dbToGain (read.get ("output")));
    gutMix.setTarget (read.get ("gut"));
    demonMix.setTarget (read.get ("demon"));
    wraithMix.setTarget (read.get ("wraith"));
    doubleMix.setTarget (read.get ("double"));
    delayBlend.setTarget (read.on ("delayOn") ? 1.0 : 0.0);
    reverbBlend.setTarget (read.on ("reverbOn") ? read.get ("reverbMix") : 0.0);
}

void ThroatProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inputs = getTotalNumInputChannels();
    const int outputs = getTotalNumOutputChannels();
    if (n == 0 || oversampling == nullptr)
        return;
    if (n > mono.getNumSamples())
        prepareToPlay (sampleRate, n);

    updateDSP();
    const bool gateOn = read.on ("gateOn");
    const double preDelaySamples = read.get ("reverbPreDelay") * 0.001 * sampleRate;

    // Clean-up, dynamics and the pitched voices.
    auto* m = mono.getWritePointer (0);
    float inPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float sum = 0.0f;
        for (int c = 0; c < inputs; ++c)
            sum += buffer.getReadPointer (c)[i];
        const double x = (inputs > 0 ? sum / static_cast<float> (inputs) : 0.0f) * inputGain.next();
        inPeak = std::max (inPeak, static_cast<float> (std::abs (x)));

        double y = lowCut2.process (lowCut.process (x));
        if (gateOn)
            y *= gate.process (y);
        y = deEsser.process (compressor.process (y));

        const double gutAmount = gutMix.next(), demonAmount = demonMix.next(), wraithAmount = wraithMix.next();
        const double gutVoice = gutTone.process (gutShifter.process (y));
        const double demonVoice = demonTone.process (demonShifter.process (y));
        const double wraithVoice = wraithTone.process (wraithShifter.process (y));
        y = y + 1.1 * gutAmount * gutVoice + 0.9 * demonAmount * demonVoice + 0.8 * wraithAmount * wraithVoice;
        m[i] = static_cast<float> (y);
    }
    inputLevel.store (std::max (inputLevel.load(), inPeak));

    // Throat distortion at 2x.
    {
        juce::dsp::AudioBlock<float> block (mono);
        auto sub = block.getSubsetChannelBlock (0, 1).getSubBlock (0, static_cast<size_t> (n));
        auto up = oversampling->processSamplesUp (sub);
        auto* os = up.getChannelPointer (0);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
            os[i] = static_cast<float> (fry.process (os[i]));
        oversampling->processSamplesDown (sub);
    }

    auto* outL = buffer.getWritePointer (0);
    auto* outR = outputs > 1 ? buffer.getWritePointer (1) : nullptr;
    auto* revL = reverbBuffer.getWritePointer (0);
    auto* revR = reverbBuffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        double y = crusher.process (m[i]);
        y = highCut2.process (highCut.process (y));

        double left = y, right = y;
        doubler.process (y, doubleMix.next(), left, right);

        const double delayAmount = delayBlend.next();
        double wetL = 0.0, wetR = 0.0;
        delay.process (delayAmount > 0.0001 ? y : 0.0, wetL, wetR);
        left += wetL * delayAmount;
        right += wetR * delayAmount;

        reverbPreDelay.push (static_cast<float> (left + right) * 0.5f);
        const double send = reverbHighCut.process (reverbLowCut.process (reverbPreDelay.read (std::max (0.0, preDelaySamples))));
        revL[i] = revR[i] = static_cast<float> (send);
        outL[i] = static_cast<float> (left);
        if (outR != nullptr)
            outR[i] = static_cast<float> (right);
    }

    reverb.processStereo (revL, revR, n);

    float outPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const double wet = reverbBlend.next();
        const double level = outputGain.next();
        const double l = septic::softLimit ((outL[i] * (1.0 - wet * 0.3) + revL[i] * wet * 0.7) * level);
        outL[i] = static_cast<float> (l);
        outPeak = std::max (outPeak, static_cast<float> (std::abs (l)));
        if (outR != nullptr)
        {
            const double r = septic::softLimit ((outR[i] * (1.0 - wet * 0.3) + revR[i] * wet * 0.7) * level);
            outR[i] = static_cast<float> (r);
            outPeak = std::max (outPeak, static_cast<float> (std::abs (r)));
        }
    }
    for (int c = 2; c < outputs; ++c)
        buffer.clear (c, 0, n);
    outputLevel.store (std::max (outputLevel.load(), outPeak));
}

void ThroatProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto state = apvts.copyState();
    presets.writeTo (state);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, data);
}

void ThroatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.hasType (apvts.state.getType()))
            return;
        apvts.replaceState (state);
        presets.readFrom (state);
    }
}

juce::AudioProcessorEditor* ThroatProcessor::createEditor()
{
    return new ThroatEditor (*this);
}

#ifndef SEPTIC_TESTS
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThroatProcessor();
}
#endif
