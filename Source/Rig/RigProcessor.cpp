#include "RigProcessor.h"
#include "RigEditor.h"

namespace
{
constexpr int oversamplingStages = 3; // 2^3 = 8x

const juce::StringArray rotModes { "Off", "Tight", "Chainsaw", "Filth", "Capture" };
const juce::StringArray channels { "Sludge", "Death", "Crust", "Capture" };
const juce::StringArray cabinets { "4x12 Cesspool", "4x12 Bog", "2x12 Gutter", "1x15 Tar Pit", "User IR" };
const juce::Identifier irPathProperty { "impulseResponse" };
const juce::Identifier slotsType { "Slots" }, slotType { "Slot" };

#ifndef SEPTIC_T3K_CLIENT_ID
 #define SEPTIC_T3K_CLIENT_ID ""
#endif
} // namespace

// ---------------------------------------------------------------- TONE3000

Tone3000Service::Tone3000Service()
    : client (SEPTIC_T3K_CLIENT_ID, septic::t3k::SessionStore (septic::t3k::SessionStore::defaultFile()))
{
}

juce::Image Tone3000Service::cachedImage (const juce::String& url)
{
    const juce::ScopedLock scoped (imageLock);
    const auto found = images.find (url);
    return found != images.end() ? found->second : juce::Image();
}

void Tone3000Service::storeImage (const juce::String& url, const juce::Image& image)
{
    const juce::ScopedLock scoped (imageLock);
    if (images.size() > 400)
        images.clear();
    images[url] = image;
}

juce::File Tone3000Service::modelFile (int toneId, int modelId, const juce::String& format)
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Septic Suite").getChildFile ("TONE3000").getChildFile ("Loaded")
        .getChildFile (juce::String (toneId) + "-" + juce::String (modelId) + (format == "ir" ? ".wav" : ".nam"));
}

juce::ValueTree RigProcessor::SlotSource::toTree (int slot) const
{
    juce::ValueTree tree (slotType);
    tree.setProperty ("slot", slot, nullptr);
    tree.setProperty ("path", path, nullptr);
    tree.setProperty ("title", title, nullptr);
    tree.setProperty ("gear", gear, nullptr);
    tree.setProperty ("format", format, nullptr);
    tree.setProperty ("creator", creator, nullptr);
    tree.setProperty ("license", license, nullptr);
    tree.setProperty ("modelName", modelName, nullptr);
    tree.setProperty ("imageUrl", imageUrl, nullptr);
    tree.setProperty ("toneUrl", toneUrl, nullptr);
    tree.setProperty ("toneId", toneId, nullptr);
    tree.setProperty ("modelId", modelId, nullptr);
    return tree;
}

RigProcessor::SlotSource RigProcessor::SlotSource::fromTree (const juce::ValueTree& tree)
{
    SlotSource s;
    s.path = tree["path"].toString();
    s.title = tree["title"].toString();
    s.gear = tree["gear"].toString();
    s.format = tree["format"].toString();
    s.creator = tree["creator"].toString();
    s.license = tree["license"].toString();
    s.modelName = tree["modelName"].toString();
    s.imageUrl = tree["imageUrl"].toString();
    s.toneUrl = tree["toneUrl"].toString();
    s.toneId = static_cast<int> (tree["toneId"]);
    s.modelId = static_cast<int> (tree["modelId"]);
    return s;
}

RigProcessor::RigProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SepticRig", createLayout()),
      presets (apvts, factoryPresets(), "Rig"),
      read (apvts)
{
    // Create the weak-reference anchor now, on this thread, so loader
    // threads only ever read it.
    juce::WeakReference<RigProcessor> anchor (this);
    startTimerHz (20);
}

RigProcessor::~RigProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    loader.removeAllJobs (true, 10000);
}

void RigProcessor::runInBackground (std::function<void()> job)
{
    loader.addJob (std::move (job));
}

juce::AudioProcessorValueTreeState::ParameterLayout RigProcessor::createLayout()
{
    using namespace septic::params;
    Layout layout;

    layout.add (decibels ("input", "Input", -24.0f, 24.0f, 0.0f));
    layout.add (toggle ("gateOn", "Gate", true));
    layout.add (decibels ("gateThreshold", "Gate Threshold", -96.0f, -20.0f, -58.0f));
    layout.add (milliseconds ("gateRelease", "Gate Release", 5.0f, 500.0f, 45.0f));

    layout.add (choice ("rotMode", "Rot Mode", rotModes, 1));
    layout.add (knob ("rotDrive", "Rot Drive", 1.5f));
    layout.add (knob ("rotTone", "Rot Tone", 5.0f));
    layout.add (decibels ("rotLevel", "Rot Level", -12.0f, 12.0f, 6.0f));
    layout.add (hertz ("tight", "Tight", 20.0f, 400.0f, 90.0f));
    layout.add (amount ("sub", "Sub Octave", 0.0f));

    layout.add (choice ("channel", "Amp Channel", channels, 1));
    layout.add (knob ("gain", "Gain", 7.0f));
    layout.add (knob ("bass", "Bass", 5.5f));
    layout.add (knob ("mid", "Mid", 5.0f));
    layout.add (knob ("treble", "Treble", 6.0f));
    layout.add (knob ("presence", "Presence", 5.5f));
    layout.add (knob ("depth", "Depth", 5.0f));
    layout.add (knob ("master", "Master", 5.0f));
    layout.add (knob ("sag", "Sag", 4.0f));

    layout.add (toggle ("cabOn", "Cab", true));
    layout.add (choice ("cab", "Cabinet", cabinets, 0));
    layout.add (bipolar ("mic", "Mic Position", 0.0f));
    layout.add (hertz ("cabLowCut", "Cab Low Cut", 20.0f, 200.0f, 45.0f));
    layout.add (hertz ("cabHighCut", "Cab High Cut", 3000.0f, 20000.0f, 11000.0f));

    layout.add (decibels ("eqThump", "Thump", -12.0f, 12.0f, 0.0f));
    layout.add (decibels ("eqMud", "Mud", -12.0f, 12.0f, 0.0f));
    layout.add (decibels ("eqGut", "Gut", -12.0f, 12.0f, 0.0f));
    layout.add (decibels ("eqBite", "Bite", -12.0f, 12.0f, 0.0f));
    layout.add (decibels ("eqFizz", "Fizz", -12.0f, 12.0f, 0.0f));

    layout.add (toggle ("delayOn", "Drip", false));
    layout.add (milliseconds ("delayTime", "Drip Time", 40.0f, 1500.0f, 420.0f));
    layout.add (amount ("delayFeedback", "Drip Feedback", 0.3f));
    layout.add (amount ("delayMix", "Drip Mix", 0.2f));

    layout.add (toggle ("reverbOn", "Sewer", false));
    layout.add (amount ("reverbSize", "Sewer Size", 0.6f));
    layout.add (milliseconds ("reverbPreDelay", "Sewer Pre-delay", 0.0f, 200.0f, 25.0f));
    layout.add (amount ("reverbMix", "Sewer Mix", 0.15f));

    layout.add (decibels ("output", "Output", -36.0f, 12.0f, -6.0f));
    return layout;
}

std::vector<septic::FactoryPreset> RigProcessor::factoryPresets()
{
    // Values are in the units the knobs show. Rot modes: 0 Off, 1 Tight,
    // 2 Chainsaw, 3 Filth. Channels: 0 Sludge, 1 Death, 2 Crust. Cabs: 0
    // Cesspool, 1 Bog, 2 Gutter, 3 Tar Pit.
    return {
        { "Morbid Dirge", "Old-school death metal: boosted Death channel, mids left in to cut.",
          { { "rotMode", 1 }, { "rotDrive", 1.0f }, { "rotLevel", 8.0f }, { "tight", 100.0f },
            { "channel", 1 }, { "gain", 7.0f }, { "bass", 5.5f }, { "mid", 6.0f }, { "treble", 6.0f }, { "presence", 5.0f },
            { "cab", 0 }, { "eqThump", 1.5f }, { "eqMud", -2.0f } } },

        { "Stockholm Sewer", "The Swedish chainsaw: every pedal knob dimed into a crunchy amp.",
          { { "rotMode", 2 }, { "rotDrive", 8.5f }, { "rotTone", 6.0f }, { "rotLevel", 0.0f }, { "tight", 70.0f },
            { "channel", 2 }, { "gain", 4.5f }, { "bass", 5.5f }, { "mid", 5.0f }, { "treble", 5.5f }, { "presence", 5.0f },
            { "cab", 0 }, { "eqMud", -2.0f }, { "eqBite", 1.0f } } },

        { "Swamp Crawl", "Sludge: a fat, saggy amp pushed by a starved fuzz into a 15.",
          { { "rotMode", 3 }, { "rotDrive", 5.0f }, { "rotTone", 7.0f }, { "rotLevel", 0.0f }, { "tight", 60.0f },
            { "channel", 0 }, { "gain", 6.5f }, { "bass", 5.0f }, { "mid", 6.0f }, { "treble", 6.5f }, { "presence", 6.5f },
            { "depth", 5.0f }, { "sag", 7.0f }, { "cab", 3 }, { "mic", 0.3f }, { "eqThump", 1.0f }, { "eqMud", -1.5f },
            { "eqBite", 2.0f }, { "reverbOn", 1 }, { "reverbMix", 0.1f } } },

        { "Slam Pit", "Brutal slam and tech death: very tight lows, hard gate, scooped a touch.",
          { { "rotMode", 1 }, { "rotDrive", 0.0f }, { "rotLevel", 10.0f }, { "tight", 140.0f },
            { "channel", 1 }, { "gain", 8.0f }, { "bass", 6.0f }, { "mid", 4.5f }, { "treble", 5.5f }, { "presence", 5.5f },
            { "depth", 6.0f }, { "gateThreshold", -50.0f }, { "gateRelease", 25.0f }, { "cab", 1 },
            { "eqThump", 2.5f }, { "eqMud", -3.0f }, { "eqBite", 1.0f } } },

        { "D-Beat Plague", "Crust punk: raw, ragged, mid-forward and nasty.",
          { { "rotMode", 3 }, { "rotDrive", 3.5f }, { "rotTone", 8.0f }, { "rotLevel", 2.0f }, { "tight", 60.0f },
            { "channel", 2 }, { "gain", 7.0f }, { "bass", 6.5f }, { "mid", 4.5f }, { "treble", 7.0f }, { "presence", 6.5f },
            { "depth", 6.5f }, { "cab", 0 }, { "eqMud", -2.0f }, { "eqBite", 4.0f }, { "reverbOn", 1 }, { "reverbSize", 0.3f }, { "reverbMix", 0.08f } } },

        { "Funeral Bell", "Funeral doom: sub octave under a huge saggy amp, long dark echoes.",
          { { "rotMode", 1 }, { "rotDrive", 2.0f }, { "rotLevel", 4.0f }, { "tight", 55.0f }, { "sub", 0.25f },
            { "channel", 0 }, { "gain", 6.0f }, { "bass", 5.0f }, { "mid", 5.5f }, { "treble", 6.0f }, { "presence", 6.0f }, { "sag", 6.0f },
            { "cab", 3 }, { "delayOn", 1 }, { "delayTime", 640.0f }, { "delayFeedback", 0.45f }, { "delayMix", 0.2f },
            { "reverbOn", 1 }, { "reverbSize", 0.85f }, { "reverbPreDelay", 60.0f }, { "reverbMix", 0.28f } } },

        { "Cavern Doom", "Cavernous death-doom: Sludge channel, a touch of sub, wet room.",
          { { "rotMode", 1 }, { "rotDrive", 1.0f }, { "rotLevel", 6.0f }, { "tight", 70.0f }, { "sub", 0.15f },
            { "channel", 0 }, { "gain", 7.5f }, { "bass", 6.0f }, { "mid", 5.0f }, { "depth", 6.5f },
            { "cab", 1 }, { "reverbOn", 1 }, { "reverbSize", 0.75f }, { "reverbMix", 0.2f } } },

        { "Rotting Crunch", "Lower gain: rhythm crunch and crust chords.",
          { { "rotMode", 0 }, { "channel", 2 }, { "gain", 4.0f }, { "bass", 6.0f }, { "mid", 4.5f }, { "treble", 6.0f },
            { "depth", 6.0f }, { "cab", 1 } } },

        { "Mass Grave", "Modern death metal wall: tight boost, a heavy low end and a 4x12 with deep lows.",
          { { "rotMode", 1 }, { "rotDrive", 0.5f }, { "rotLevel", 9.0f }, { "tight", 110.0f },
            { "channel", 1 }, { "gain", 7.5f }, { "bass", 6.5f }, { "mid", 5.0f }, { "treble", 5.5f }, { "presence", 5.0f },
            { "depth", 7.0f }, { "cab", 1 }, { "eqThump", 2.5f }, { "eqMud", -2.5f } } },

        { "Frostbitten", "Second-wave black metal: thin, cold and saturated, for tremolo picking.",
          { { "rotMode", 1 }, { "rotDrive", 3.0f }, { "rotTone", 6.5f }, { "rotLevel", 6.0f }, { "tight", 140.0f },
            { "channel", 1 }, { "gain", 8.5f }, { "bass", 4.0f }, { "mid", 4.5f }, { "treble", 6.5f }, { "presence", 6.5f },
            { "depth", 3.5f }, { "cab", 0 }, { "mic", 0.4f }, { "eqMud", -2.0f }, { "eqGut", -2.0f }, { "eqBite", 1.5f },
            { "reverbOn", 1 }, { "reverbSize", 0.8f }, { "reverbPreDelay", 30.0f }, { "reverbMix", 0.18f } } },

        { "Necro Hiss", "Raw necro black metal: fuzz into a cranked amp, buzzing and lo-fi.",
          { { "rotMode", 3 }, { "rotDrive", 6.0f }, { "rotTone", 7.5f }, { "rotLevel", 0.0f }, { "tight", 160.0f },
            { "channel", 2 }, { "gain", 8.0f }, { "bass", 4.0f }, { "mid", 3.5f }, { "treble", 7.0f }, { "presence", 6.5f },
            { "depth", 3.0f }, { "cab", 2 }, { "mic", 0.5f }, { "eqMud", -2.0f }, { "eqGut", -3.0f }, { "eqFizz", 2.0f },
            { "reverbOn", 1 }, { "reverbSize", 0.6f }, { "reverbMix", 0.12f } } },
    };
}

const juce::String RigProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, presets.getNumFactoryPresets()) ? presets.getFactoryPreset (index).name : juce::String();
}

bool RigProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const bool inputOK = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outputOK = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inputOK && outputOK;
}

void RigProcessor::prepareToPlay (double newSampleRate, int maximumBlockSize)
{
    sampleRate = newSampleRate;
    const auto maxBlock = static_cast<size_t> (std::max (1, maximumBlockSize));

    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        1, oversamplingStages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing (maxBlock);
    oversampledRate = sampleRate * static_cast<double> (oversampling->getOversamplingFactor());
    ampCapture.prepare (sampleRate, static_cast<int> (maxBlock));
    pedalCapture.prepare (sampleRate, static_cast<int> (maxBlock));
    setLatencySamples (juce::roundToInt (oversampling->getLatencyInSamples()));

    mono.setSize (1, static_cast<int> (maxBlock));
    gateGains.assign (maxBlock, 0.0f);
    reverbBuffer.setSize (2, static_cast<int> (maxBlock));

    gate.prepare (sampleRate);
    rumbleFilter.setHighPass (oversampledRate, 22.0, 0.7071);
    lastTight = -1.0f;
    subOctave.prepare (oversampledRate);
    rot.prepare (oversampledRate);
    amp.prepare (oversampledRate);
    eq.prepare (sampleRate);
    delay.prepare (sampleRate);

    // Generate every built-in cab at this rate, and load the current one
    // before preparing so it is there from the first sample.
    const juce::ScopedLock lock (cabLock);
    for (int model = 0; model < septic::CabImpulse::modelCount; ++model)
        cabImpulses[static_cast<size_t> (model)] = septic::CabImpulse::generate (static_cast<septic::CabImpulse::Model> (model), sampleRate);
    loadedCab = -1;
    loadBuiltInCab (std::min (read.index ("cab"), septic::CabImpulse::modelCount - 1));
    builtInCab.prepare ({ sampleRate, static_cast<juce::uint32> (maxBlock), 1 });
    userCab.prepare ({ sampleRate, static_cast<juce::uint32> (maxBlock), 1 });
    lastMic = lastCabLowCut = lastCabHighCut = -9.0f;
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    reverbPreDelay.prepare (static_cast<int> (sampleRate * 0.25));
    reverbLowCut.setHighPass (sampleRate, 180.0, 0.7071);
    reverbHighCut.setLowPass (sampleRate, 5200.0, 0.7071);

    for (auto* s : { &inputGain, &outputGain, &subLevel, &delayBlend, &reverbBlend, &captureDrive, &captureLevel, &pedalLevel })
        s->prepare (sampleRate, 30.0);
    for (auto* f : { &captureBass, &captureMid, &captureTreble, &capturePresence })
        f->reset();

    updateDSP();
    captureDrive.snap (septic::dbToGain ((read.get ("gain") - 5.0) * 3.0));
    captureLevel.snap (septic::dbToGain ((read.get ("master") - 5.0) * 2.4));
    pedalLevel.snap (septic::dbToGain (read.get ("rotLevel")));
    inputGain.snap (septic::dbToGain (read.get ("input")));
    outputGain.snap (septic::dbToGain (read.get ("output")));
    subLevel.snap (read.get ("sub"));
    delayBlend.snap (read.on ("delayOn") ? 1.0 : 0.0);
    reverbBlend.snap (read.on ("reverbOn") ? 1.0 : 0.0);
    delay.snap();
}

void RigProcessor::updateDSP()
{
    gate.setParameters (read.get ("gateThreshold"), read.get ("gateRelease"));

    const float tight = read.get ("tight");
    if (! juce::approximatelyEqual (tight, lastTight))
    {
        tightFilter.setHighPass (oversampledRate, tight, 0.6);
        lastTight = tight;
    }

    // In Capture mode the pedal is a NAM model at the host rate, so the
    // modelled pedal stands aside.
    const int rotIndex = read.index ("rotMode");
    rot.setParameters (rotIndex == captureRotMode ? septic::RotPedal::Mode::off : static_cast<septic::RotPedal::Mode> (rotIndex),
                       read.get ("rotDrive"), read.get ("rotTone"), read.get ("rotLevel"));
    pedalLevel.setTarget (septic::dbToGain (read.get ("rotLevel")));

    septic::AmpModel::Settings s;
    const int channelIndex = read.index ("channel");
    s.channel = static_cast<septic::AmpModel::Channel> (std::min (channelIndex, 2));
    s.gain = read.get ("gain");
    s.bass = read.get ("bass");
    s.mid = read.get ("mid");
    s.treble = read.get ("treble");
    s.presence = read.get ("presence");
    s.depth = read.get ("depth");
    s.master = read.get ("master");
    s.sag = read.get ("sag");
    amp.setSettings (s);

    // A capture is the whole amp: Gain drives it, Master sets its level,
    // and the tone knobs become an EQ after it.
    captureDrive.setTarget (septic::dbToGain ((s.gain - 5.0) * 3.0));
    captureLevel.setTarget (septic::dbToGain ((s.master - 5.0) * 2.4));
    captureBass.setLowShelf (sampleRate, 110.0, (s.bass - 5.0) * 2.4);
    captureMid.setPeak (sampleRate, 700.0, 0.7, (s.mid - 5.0) * 2.4);
    captureTreble.setHighShelf (sampleRate, 2400.0, (s.treble - 5.0) * 2.4);
    capturePresence.setHighShelf (sampleRate, 4200.0, (s.presence - 5.0) * 1.6);


    wantedCab.store (std::min (read.index ("cab"), septic::CabImpulse::modelCount - 1));
    const float mic = read.get ("mic");
    if (! juce::approximatelyEqual (mic, lastMic))
    {
        // Towards the cap: brighter and more aggressive. Towards the edge:
        // darker, rounder, more low mids.
        cabMicShelf.setHighShelf (sampleRate, 2600.0, mic * 5.0, 0.6);
        cabMicPeak.setPeak (sampleRate, 450.0, 0.8, -mic * 2.0);
        lastMic = mic;
    }
    const float lowCutHz = read.get ("cabLowCut"), highCutHz = read.get ("cabHighCut");
    if (! juce::approximatelyEqual (lowCutHz, lastCabLowCut) || ! juce::approximatelyEqual (highCutHz, lastCabHighCut))
    {
        cabLowCut.setHighPass (sampleRate, lowCutHz, 0.65);
        cabHighCut.setLowPass (sampleRate, highCutHz, 0.6);
        cabHighCut2.setLowPass (sampleRate, highCutHz * 1.2, 0.6);
        lastCabLowCut = lowCutHz;
        lastCabHighCut = highCutHz;
    }

    eq.setGains (read.get ("eqThump"), read.get ("eqMud"), read.get ("eqGut"), read.get ("eqBite"), read.get ("eqFizz"));
    delay.setParameters (read.get ("delayTime"), read.get ("delayFeedback"), read.get ("delayMix"));

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.55f + 0.44f * read.get ("reverbSize");
    rp.damping = 0.72f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    reverb.setParameters (rp);

    inputGain.setTarget (septic::dbToGain (read.get ("input")));
    outputGain.setTarget (septic::dbToGain (read.get ("output")));
    subLevel.setTarget (read.get ("sub"));
    delayBlend.setTarget (read.on ("delayOn") ? 1.0 : 0.0);
    reverbBlend.setTarget (read.on ("reverbOn") ? read.get ("reverbMix") : 0.0);
}

void RigProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inputs = getTotalNumInputChannels();
    const int outputs = getTotalNumOutputChannels();
    if (n == 0 || oversampling == nullptr)
        return;

    if (n > mono.getNumSamples())
    {
        // Hosts promise a maximum block size, but be safe.
        prepareToPlay (sampleRate, n);
    }

    updateDSP();
    const bool gateOn = read.on ("gateOn");
    const bool cabOn = read.on ("cabOn");
    const bool useUserIR = read.index ("cab") == 4 && userIRLoaded;
    const bool useAmpCapture = read.index ("channel") == captureChannel;
    const bool usePedalCapture = read.index ("rotMode") == captureRotMode;

    const int latency = juce::roundToInt (oversampling->getLatencyInSamples())
                        + (useAmpCapture ? ampCapture.getLatencySamples() : 0)
                        + (usePedalCapture ? pedalCapture.getLatencySamples() : 0);
    if (latency != getLatencySamples() && latency != wantedLatency.exchange (latency))
        triggerAsyncUpdate();
    const double preDelaySamples = read.get ("reverbPreDelay") * 0.001 * sampleRate;

    // Mono input: the average of whatever channels arrive.
    auto* m = mono.getWritePointer (0);
    float inPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float sum = 0.0f;
        for (int c = 0; c < inputs; ++c)
            sum += buffer.getReadPointer (c)[i];
        const float x = static_cast<float> ((inputs > 0 ? sum / static_cast<float> (inputs) : 0.0f) * inputGain.next());
        inPeak = std::max (inPeak, std::abs (x));
        const float g = gateOn ? static_cast<float> (gate.process (x)) : 1.0f;
        gateGains[static_cast<size_t> (i)] = g;
        m[i] = x * g;
    }
    inputLevel.store (std::max (inputLevel.load(), inPeak));

    // A captured pedal runs at the host rate, ahead of everything else.
    if (usePedalCapture)
    {
        pedalCapture.process (m, n);
        for (int i = 0; i < n; ++i)
            m[i] = static_cast<float> (m[i] * pedalLevel.next());
    }

    // The nonlinear heart, oversampled.
    {
        juce::dsp::AudioBlock<float> block (mono);
        auto hostBlock = block.getSubsetChannelBlock (0, 1).getSubBlock (0, static_cast<size_t> (n));
        auto osBlock = oversampling->processSamplesUp (hostBlock);
        auto* os = osBlock.getChannelPointer (0);
        const auto osN = osBlock.getNumSamples();
        const double sub = subLevel.value();
        for (size_t i = 0; i < osN; ++i)
        {
            double x = rumbleFilter.process (os[i]);
            x = tightFilter.process (x);
            if (sub > 0.001)
                x += sub * subOctave.process (x);
            x = rot.process (x);
            os[i] = static_cast<float> (useAmpCapture ? x : amp.process (x));
        }
        oversampling->processSamplesDown (hostBlock);
        for (int i = 0; i < n; ++i)
            subLevel.next();
    }

    // A captured amp, at the host rate (and the model's own rate inside).
    if (useAmpCapture)
    {
        for (int i = 0; i < n; ++i)
            m[i] = static_cast<float> (m[i] * captureDrive.next());
        ampCapture.process (m, n);
        for (int i = 0; i < n; ++i)
        {
            double y = captureBass.process (m[i]);
            y = captureMid.process (y);
            y = captureTreble.process (y);
            y = capturePresence.process (y);
            m[i] = static_cast<float> (y * captureLevel.next());
        }
    }

    // Post-amp: gate again (the amp's own sustain), cab, EQ.
    for (int i = 0; i < n; ++i)
        m[i] *= gateGains[static_cast<size_t> (i)];
    if (cabOn)
    {
        juce::dsp::AudioBlock<float> block (mono);
        auto sub = block.getSubsetChannelBlock (0, 1).getSubBlock (0, static_cast<size_t> (n));
        (useUserIR ? userCab : builtInCab).process (juce::dsp::ProcessContextReplacing<float> (sub));
    }
    for (int i = 0; i < n; ++i)
    {
        double x = m[i];
        if (cabOn)
            x = cabHighCut2.process (cabHighCut.process (cabLowCut.process (cabMicShelf.process (cabMicPeak.process (x)))));
        m[i] = static_cast<float> (eq.process (x));
    }

    // Stereo out: dry centre, echoes ping-ponging, reverb across.
    auto* outL = buffer.getWritePointer (0);
    auto* outR = outputs > 1 ? buffer.getWritePointer (1) : nullptr;
    auto* revL = reverbBuffer.getWritePointer (0);
    auto* revR = reverbBuffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        const double dry = m[i];
        double left = dry, right = dry;
        const double delayAmount = delayBlend.next();
        if (delayAmount > 0.0001)
        {
            double wetL = 0.0, wetR = 0.0;
            delay.process (dry, wetL, wetR);
            left += wetL * delayAmount;
            right += wetR * delayAmount;
        }
        else
        {
            double unusedL = 0.0, unusedR = 0.0;
            delay.process (0.0, unusedL, unusedR);
        }
        reverbPreDelay.push (static_cast<float> (left + right) * 0.5f);
        const double send = reverbHighCut.process (reverbLowCut.process (reverbPreDelay.read (std::max (0.0, preDelaySamples))));
        revL[i] = static_cast<float> (send);
        revR[i] = static_cast<float> (send);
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
        const double l = septic::softLimit ((outL[i] * (1.0 - wet * 0.35) + revL[i] * wet * 0.6) * level);
        outL[i] = static_cast<float> (l);
        outPeak = std::max (outPeak, static_cast<float> (std::abs (l)));
        if (outR != nullptr)
        {
            const double r = septic::softLimit ((outR[i] * (1.0 - wet * 0.35) + revR[i] * wet * 0.6) * level);
            outR[i] = static_cast<float> (r);
            outPeak = std::max (outPeak, static_cast<float> (std::abs (r)));
        }
    }
    for (int c = 2; c < outputs; ++c)
        buffer.clear (c, 0, n);
    outputLevel.store (std::max (outputLevel.load(), outPeak));
}

void RigProcessor::loadBuiltInCab (int model)
{
    if (model == loadedCab || cabImpulses[static_cast<size_t> (model)].empty())
        return;
    const auto& ir = cabImpulses[static_cast<size_t> (model)];
    juce::AudioBuffer<float> buffer (1, static_cast<int> (ir.size()));
    buffer.copyFrom (0, 0, ir.data(), static_cast<int> (ir.size()));
    builtInCab.loadImpulseResponse (std::move (buffer), sampleRate, juce::dsp::Convolution::Stereo::no,
                                    juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    loadedCab = model;
}

void RigProcessor::timerCallback()
{
    // Cab changes are loaded here, off the audio thread; the convolution
    // crossfades to the new response.
    const juce::ScopedLock lock (cabLock);
    loadBuiltInCab (wantedCab.load());
}

bool RigProcessor::loadImpulseResponse (const juce::File& file)
{
    SlotSource source;
    source.title = file.getFileNameWithoutExtension();
    juce::String error;
    return loadSlot (Slot::cab, file, source, error);
}

juce::String RigProcessor::getImpulseResponseName() const
{
    const auto source = getSource (Slot::cab);
    return source.isEmpty() ? juce::String ("No IR loaded") : source.title;
}

bool RigProcessor::loadSlot (Slot slot, const juce::File& file, SlotSource source, juce::String& error)
{
    if (! file.existsAsFile())
    {
        error = "File not found: " + file.getFullPathName();
        return false;
    }
    source.path = file.getFullPathName();
    if (source.title.isEmpty())
        source.title = file.getFileNameWithoutExtension();

    bool loaded = true;
    switch (slot)
    {
        case Slot::amp: loaded = ampCapture.load (file, error); break;
        case Slot::pedal: loaded = pedalCapture.load (file, error); break;
        case Slot::cab:
            userCab.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0,
                                         juce::dsp::Convolution::Normalise::yes);
            userIRLoaded = true;
            break;
    }
    if (! loaded)
        return false;
    {
        const juce::ScopedLock scoped (sourceLock);
        sources[static_cast<size_t> (slot)] = source;
        if (slot == Slot::cab)
            irPath = source.path;
    }
    sourcesChanged();
    return true;
}

void RigProcessor::clearSlot (Slot slot)
{
    switch (slot)
    {
        case Slot::amp: ampCapture.clear(); break;
        case Slot::pedal: pedalCapture.clear(); break;
        case Slot::cab: userIRLoaded = false; break;
    }
    {
        const juce::ScopedLock scoped (sourceLock);
        sources[static_cast<size_t> (slot)] = {};
        if (slot == Slot::cab)
            irPath = {};
    }
    sourcesChanged();
}

RigProcessor::SlotSource RigProcessor::getSource (Slot slot) const
{
    const juce::ScopedLock scoped (sourceLock);
    return sources[static_cast<size_t> (slot)];
}

void RigProcessor::sourcesChanged()
{
    juce::MessageManager::callAsync ([safe = juce::WeakReference<RigProcessor> (this)] {
        if (auto* self = safe.get(); self != nullptr && self->onSourcesChanged)
            self->onSourcesChanged();
    });
}

void RigProcessor::handleAsyncUpdate()
{
    setLatencySamples (wantedLatency.load());
}

void RigProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto state = apvts.copyState();
    juce::ValueTree slots (slotsType);
    {
        const juce::ScopedLock scoped (sourceLock);
        state.setProperty (irPathProperty, irPath, nullptr);
        for (size_t i = 0; i < sources.size(); ++i)
            if (! sources[i].isEmpty())
                slots.appendChild (sources[i].toTree (static_cast<int> (i)), nullptr);
    }
    state.removeChild (state.getChildWithName (slotsType), nullptr);
    state.appendChild (slots, nullptr);
    presets.writeTo (state);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, data);
}

void RigProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.hasType (apvts.state.getType()))
            return;
        const auto slots = state.getChildWithName (slotsType);
        apvts.replaceState (state);
        presets.readFrom (state);

        // Bring back what each slot held. A file that has gone missing keeps
        // its credit, so the editor can offer to download it again.
        std::array<SlotSource, 3> restored;
        for (const auto& child : slots)
        {
            const int index = static_cast<int> (child["slot"]);
            if (juce::isPositiveAndBelow (index, 3))
                restored[static_cast<size_t> (index)] = SlotSource::fromTree (child);
        }
        const juce::String legacyIR = state.getProperty (irPathProperty).toString();
        if (restored[2].isEmpty() && legacyIR.isNotEmpty())
        {
            restored[2].path = legacyIR;
            restored[2].title = juce::File (legacyIR).getFileNameWithoutExtension();
        }
        for (size_t i = 0; i < restored.size(); ++i)
        {
            const auto slot = static_cast<Slot> (i);
            juce::String error;
            if (restored[i].isEmpty() || ! loadSlot (slot, juce::File (restored[i].path), restored[i], error))
            {
                const juce::ScopedLock scoped (sourceLock);
                sources[i] = restored[i];
            }
        }
        sourcesChanged();
    }
}

juce::AudioProcessorEditor* RigProcessor::createEditor()
{
    return new RigEditor (*this);
}

#ifndef SEPTIC_TESTS
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RigProcessor();
}
#endif
