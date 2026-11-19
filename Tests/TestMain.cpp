// Offline checks for Septic Suite. Runs the real plugin processors on
// synthetic material (a low-tuned guitar DI and a growled vocal) and
// measures what can be measured without ears: stability, levels, the gate,
// aliasing, pitch-shift accuracy and CPU cost. With --render it also writes
// every factory preset to WAV files for listening.
//
//   SepticTests --check
//   SepticTests --render path/to/folder

#include "Rig/RigEditor.h"
#include "Rig/RigProcessor.h"
#include "Throat/ThroatProcessor.h"
#include "Capture/CaptureSlot.h"
#include "Tone3000/LoopbackReceiver.h"
#include "Tone3000/Tone3000Api.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;

int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok)
        ++failures;
}

double rmsDb (const juce::AudioBuffer<float>& b, int start, int length)
{
    double sum = 0.0;
    int count = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = start; i < std::min (start + length, b.getNumSamples()); ++i)
        {
            sum += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
            ++count;
        }
    return septic::gainToDb (std::sqrt (sum / std::max (1, count)));
}

bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)))
                return false;
    return true;
}

// ------------------------------------------------------------ synthetic DI

/// Karplus-Strong string with a pick-shaped excitation. Palm muting is a
/// darker loop filter and a faster decay.
void pluck (std::vector<float>& out, int start, double frequency, double seconds, bool muted, float velocity, juce::Random& random)
{
    const int period = static_cast<int> (sampleRate / frequency);
    std::vector<double> loop (static_cast<size_t> (period));
    double smooth = 0.0;
    for (auto& s : loop)
    {
        smooth += 0.5 * (random.nextDouble() * 2.0 - 1.0 - smooth);
        s = smooth;
    }
    const double decay = muted ? 0.9935 : 0.9993;
    const double brightness = muted ? 0.32 : 0.5;
    const int length = static_cast<int> (seconds * sampleRate);
    double previous = 0.0;
    for (int i = 0; i < length && start + i < static_cast<int> (out.size()); ++i)
    {
        auto& s = loop[static_cast<size_t> (i % period)];
        const double y = s;
        s = decay * ((1.0 - brightness) * previous + brightness * y);
        previous = y;
        const double fade = muted ? std::min (1.0, (length - i) / (0.01 * sampleRate)) : 1.0;
        out[static_cast<size_t> (start + i)] += static_cast<float> (y * velocity * fade);
    }
}

/// Drop-A riff: galloping palm-muted chugs, an open power chord, a
/// pinch of tremolo picking, then silence for the gate.
juce::AudioBuffer<float> guitarDI()
{
    const int total = static_cast<int> (sampleRate * 7.5);
    std::vector<float> di (static_cast<size_t> (total), 0.0f);
    juce::Random random (1234);
    const double a1 = 55.0, e2 = 82.41, bb1 = 58.27, f2 = 87.31;
    const double sixteenth = 60.0 / 170.0 / 4.0;

    double t = 0.1;
    for (int bar = 0; bar < 2; ++bar)
    {
        for (int step : { 0, 2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15 })
        {
            const int at = static_cast<int> ((t + step * sixteenth) * sampleRate);
            pluck (di, at, a1, sixteenth * 0.95, true, 0.32f, random);
            pluck (di, at, e2, sixteenth * 0.95, true, 0.22f, random);
        }
        t += 16 * sixteenth;
    }
    // Open power chord, let ring.
    const int chord = static_cast<int> (t * sampleRate);
    pluck (di, chord, bb1, 1.6, false, 0.3f, random);
    pluck (di, chord, f2, 1.6, false, 0.22f, random);
    pluck (di, chord, bb1 * 2.0, 1.6, false, 0.15f, random);
    t += 1.7;
    // Tremolo-picked single note.
    for (int k = 0; k < 16; ++k)
        pluck (di, static_cast<int> ((t + k * sixteenth * 0.5) * sampleRate), 110.0, sixteenth * 0.5, false, 0.2f, random);

    juce::AudioBuffer<float> buffer (1, total);
    for (int i = 0; i < total; ++i)
        buffer.setSample (0, i, di[static_cast<size_t> (i)]);
    return buffer;
}

/// A rough growled vowel: a jittery glottal buzz with breath noise through
/// "ah" formants, broken into syllables, with an "s" at the end of each.
juce::AudioBuffer<float> voice()
{
    const int total = static_cast<int> (sampleRate * 5.0);
    juce::AudioBuffer<float> buffer (1, total);
    juce::Random random (99);
    septic::Biquad f1, f2, f3, sibilance;
    f1.setBandPass (sampleRate, 730.0, 5.0);
    f2.setBandPass (sampleRate, 1090.0, 6.0);
    f3.setBandPass (sampleRate, 2440.0, 8.0);
    sibilance.setHighPass (sampleRate, 5000.0, 0.7);
    double phase = 0.0;
    for (int i = 0; i < total; ++i)
    {
        const double t = i / sampleRate;
        const double syllable = std::fmod (t, 0.8);
        const bool voiced = syllable < 0.55 && t < 4.2;
        const bool hiss = syllable >= 0.55 && syllable < 0.68 && t < 4.2;
        const double f0 = 135.0 * (1.0 + 0.02 * (random.nextDouble() - 0.5)) * (1.0 - 0.08 * syllable);
        phase += f0 / sampleRate;
        phase -= std::floor (phase);
        const double buzz = (phase < 0.6 ? phase / 0.6 : 1.0 - (phase - 0.6) / 0.4) - 0.5;
        const double noise = random.nextDouble() * 2.0 - 1.0;
        const double source = voiced ? buzz + 0.35 * noise : 0.0;
        double y = 2.5 * f1.process (source) + 1.8 * f2.process (source) + 1.0 * f3.process (source);
        y += hiss ? 0.25 * sibilance.process (noise) : sibilance.process (0.0) * 0.0;
        const double envelope = voiced ? std::min (1.0, syllable / 0.03) * std::min (1.0, (0.55 - syllable) / 0.05) : 1.0;
        buffer.setSample (0, i, static_cast<float> (y * envelope * 0.35));
    }
    return buffer;
}

// ------------------------------------------------------------ running

juce::AudioBuffer<float> run (juce::AudioProcessor& processor, const juce::AudioBuffer<float>& input, double* realTimeFactor = nullptr)
{
    processor.setPlayConfigDetails (1, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);
    const int total = input.getNumSamples();
    juce::AudioBuffer<float> output (2, total);
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;

    const auto started = juce::Time::getHighResolutionTicks();
    for (int start = 0; start < total; start += blockSize)
    {
        const int n = std::min (blockSize, total - start);
        juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), 2, n);
        view.clear();
        view.copyFrom (0, 0, input, 0, start, n);
        processor.processBlock (view, midi);
        output.copyFrom (0, start, view, 0, 0, n);
        output.copyFrom (1, start, view, 1, 0, n);
    }
    const double seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - started);
    if (realTimeFactor != nullptr)
        *realTimeFactor = (total / sampleRate) / std::max (seconds, 1.0e-9);
    return output;
}

void setParameter (juce::AudioProcessorValueTreeState& state, const juce::String& id, float value)
{
    if (auto* parameter = state.getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

void writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer)
{
    file.deleteFile();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    if (stream == nullptr)
        return;
    const auto options = juce::AudioFormatWriterOptions {}
                             .withSampleRate (sampleRate)
                             .withNumChannels (buffer.getNumChannels())
                             .withBitsPerSample (24);
    if (auto writer = format.createWriterFor (stream, options))
        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

/// Energy that is not a harmonic of `fundamental`, relative to the total:
/// aliasing (and noise) in dB.
double inharmonicDb (const juce::AudioBuffer<float>& buffer, double fundamental, int start)
{
    constexpr int order = 15;
    constexpr int size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> data (static_cast<size_t> (size * 2), 0.0f);
    for (int i = 0; i < size; ++i)
    {
        const double window = 0.5 - 0.5 * std::cos (2.0 * septic::pi * i / (size - 1));
        data[static_cast<size_t> (i)] = static_cast<float> (buffer.getSample (0, start + i) * window);
    }
    fft.performFrequencyOnlyForwardTransform (data.data());
    const double binHz = sampleRate / size;
    double harmonic = 0.0, other = 0.0;
    for (int bin = 2; bin < size / 2; ++bin)
    {
        const double f = bin * binHz;
        const double power = static_cast<double> (data[static_cast<size_t> (bin)]) * data[static_cast<size_t> (bin)];
        const double nearest = std::round (f / fundamental) * fundamental;
        if (nearest > 0.0 && std::abs (f - nearest) <= 3.0 * binHz)
            harmonic += power;
        else if (f > 40.0)
            other += power;
    }
    return 10.0 * std::log10 (std::max (other, 1.0e-30) / std::max (harmonic, 1.0e-30));
}

double estimatePitch (const juce::AudioBuffer<float>& buffer, int start, int length)
{
    int crossings = 0;
    for (int i = start + 1; i < start + length; ++i)
        if (buffer.getSample (0, i - 1) < 0.0f && buffer.getSample (0, i) >= 0.0f)
            ++crossings;
    return crossings * sampleRate / length;
}

/// Renders a plugin's editor offscreen, for the README and for checking
/// layout without a host.
void screenshot (juce::AudioProcessor& processor, const juce::File& file, float scale,
                 std::function<void (juce::AudioProcessorEditor&)> prepare = {})
{
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());
    if (prepare)
        prepare (*editor);
    editor->setSize (juce::roundToInt (editor->getWidth() * scale), juce::roundToInt (editor->getHeight() * scale));
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::cout << "  wrote " << file.getFullPathName() << "\n";
    // What a plugin wrapper does when the host closes the window.
    processor.editorBeingDeleted (editor.get());
}

/// The TONE3000 parts of Septic Rig, with made-up tones (no network).
void screenshotTone3000 (const juce::File& folder)
{
    namespace t3k = septic::t3k;
    RigProcessor rig;
    rig.presets.load (0);
    juce::String error;
    RigProcessor::SlotSource amp;
    amp.title = "EVH 5150 III Red - Tight Boost";
    amp.gear = "Amp + Cab";
    amp.format = "NAM";
    amp.creator = "sludgelord";
    amp.modelName = "Standard";
    amp.toneId = 1234;
    amp.modelId = 1;
    rig.loadSlot (RigProcessor::Slot::amp, juce::File (SEPTIC_NAM_EXAMPLES).getChildFile ("wavenet_a1_standard.nam"), amp, error);
    RigProcessor::SlotSource pedal;
    pedal.title = "Boss HM-2 (Made in Japan)";
    pedal.gear = "Pedal";
    pedal.format = "NAM";
    pedal.creator = "swedishchainsaw";
    pedal.toneId = 99;
    rig.loadSlot (RigProcessor::Slot::pedal, juce::File (SEPTIC_NAM_EXAMPLES).getChildFile ("lstm.nam"), pedal, error);
    auto set = [&rig] (const char* id, float value) {
        auto* parameter = rig.apvts.getParameter (id);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };
    set ("channel", RigProcessor::captureChannel);
    set ("rotMode", RigProcessor::captureRotMode);
    screenshot (rig, folder.getChildFile ("septic-rig-captures.png"), 1.0f);

    const char* titles[] = { "Peavey 5150 Block Letter - Death Tone", "Mesa Dual Rectifier - Doom Mode", "Orange OR120 Sludge Stack",
                             "Marshall JCM800 2203 + Rat", "Boss HM-2 Full Rig, Stockholm Sound", "ENGL Fireball 100 - Low Tunings",
                             "Sunn Beta Lead - Crust", "Ampeg SVT Crushed Bass", "Randall Satan - Djent & Death" };
    const char* gears[] = { "amp", "amp-cab", "amp-cab", "amp", "amp-cab", "amp", "amp", "amp", "amp-cab" };
    t3k::TonePage page;
    page.total = 412;
    page.totalPages = 18;
    for (int i = 0; i < 9; ++i)
    {
        t3k::Tone tone;
        tone.id = i + 1;
        tone.title = titles[i];
        tone.gear = gears[i];
        tone.format = "nam";
        tone.creator.username = juce::StringArray { "sludgelord", "deathtone", "riffcrypt", "graveboss" }[i % 4];
        tone.creator.verified = i % 3 == 0;
        tone.downloads = 18000 / (i + 1);
        tone.models = 1 + i % 4;
        tone.isFavorite = i == 2;
        page.tones.add (tone);
    }
    juce::Array<t3k::Model> models;
    for (auto* name : { "Gain 7 - Tight", "Gain 9 - Full", "Gain 10 + Boost" })
    {
        t3k::Model model;
        model.name = name;
        model.size = "standard";
        models.add (model);
    }
    for (int view = 0; view < 3; ++view)
    {
        screenshot (rig, folder.getChildFile (juce::StringArray { "tone3000-splash.png", "tone3000-search.png", "tone3000-tone.png" }[view]),
                    1.0f, [&, view] (juce::AudioProcessorEditor& editor) {
                        auto& browser = dynamic_cast<RigEditor&> (editor).getToneBrowser();
                        if (view == 0)
                        {
                            browser.setVisible (true);
                            return;
                        }
                        auto tone = page.tones[0];
                        tone.description = "Recorded with the Block Letter's lead channel, gain at 7, a Maxon OD808 in front "
                                           "(drive 0, level 10). Tight enough for B standard and below.";
                        tone.license = "cc-by";
                        tone.favorites = 811;
                        browser.showSample (page, view == 2 ? &tone : nullptr, models);
                    });
    }
}

/// Talks to the real TONE3000 API with a saved session (never run in CI):
/// every style shortcut, the lists, a model download through the redirect,
/// loading it as a capture, and decoding a tone picture.
int liveTone3000 (const juce::File& sessionFile, const juce::File& folder)
{
    namespace t3k = septic::t3k;
    t3k::Client client (SEPTIC_T3K_CLIENT_ID, t3k::SessionStore (sessionFile));
    folder.createDirectory();
    auto report = [] (const juce::String& what, const t3k::Response& r) {
        std::cout << "  " << what << ": HTTP " << r.status << (r.ok() ? juce::String() : "  " + r.error) << "\n";
        return r.ok();
    };
    if (! report ("user", client.user()))
        return 1;

    for (const auto& shortcut : t3k::styleShortcuts())
    {
        for (const char* gears : { "amp_amp-cab", "pedal" })
        {
            auto query = shortcut.query;
            query.gears = gears;
            query.format = "nam";
            query.pageSize = 5;
            const auto r = client.search (query);
            if (! r.ok())
            {
                report ("search " + shortcut.label, r);
                juce::Thread::sleep (3000);
                continue;
            }
            const auto page = t3k::parseTonePage (r.json);
            std::cout << "  " << shortcut.label << " [" << gears << "]: " << page.total << " tones";
            for (const auto& tone : page.tones)
                std::cout << "\n      " << tone.title << "  (" << t3k::gearLabel (tone.gear) << ", @" << tone.creator.username << ")";
            std::cout << "\n";
            juce::Thread::sleep (700);
        }
    }

    for (const char* which : { "favorited", "downloaded", "created" })
    {
        const auto r = client.list (which, 1, {}, {});
        if (report (juce::String ("list ") + which, r))
            std::cout << "      " << t3k::parseTonePage (r.json).total << " tones\n";
    }
    for (auto r : { client.trending ({}), client.latest() })
        if (report ("trending/latest", r))
            std::cout << "      " << t3k::parseTonePage (r.json).tones.size() << " tones\n";

    // A real HM-2 capture: both NAM architectures, through the plugin's own
    // download and capture code.
    const int toneId = 58569;
    const auto toneResponse = client.tone (toneId);
    if (! report ("tone", toneResponse))
        return 1;
    const auto tone = t3k::parseTone (toneResponse.json);
    std::cout << "      " << tone.title << " by @" << tone.creator.username << ", " << tone.models << " models, image "
              << tone.imageUrl() << "\n";
    int failuresHere = 0;
    for (const char* architecture : { "", "2" })
    {
        const auto r = client.models (toneId, architecture);
        if (! report (juce::String ("models architecture ") + (*architecture ? architecture : "default"), r))
            return 1;
        const auto models = t3k::parseModels (r.json);
        std::cout << "      " << models.size() << " models, first: " << models[0].name << " (" << models[0].architecture << ")\n";
        const auto file = folder.getChildFile ("hm2-" + juce::String (models[0].id) + ".nam");
        file.deleteFile();
        juce::String error;
        const auto started = juce::Time::getMillisecondCounterHiRes();
        if (! client.download (models[0], file, error))
        {
            std::cout << "  download FAILED: " << error << "\n";
            ++failuresHere;
            continue;
        }
        std::cout << "  downloaded " << file.getSize() << " bytes in "
                  << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - started) << " ms\n";
        for (double rate : { 44100.0, 48000.0 })
        {
            septic::CaptureSlot slot;
            slot.prepare (rate, 512);
            if (! slot.load (file, error))
            {
                std::cout << "  load FAILED: " << error << "\n";
                ++failuresHere;
                continue;
            }
            std::vector<float> buffer (static_cast<size_t> (rate));
            for (size_t i = 0; i < buffer.size(); ++i)
                buffer[i] = 0.3f * std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * static_cast<double> (i) / rate);
            for (size_t start = 0; start < buffer.size(); start += 512)
                slot.process (buffer.data() + start, static_cast<int> (std::min<size_t> (512, buffer.size() - start)));
            double sum = 0.0;
            bool finite = true;
            for (auto x : buffer)
            {
                finite = finite && std::isfinite (x);
                sum += static_cast<double> (x) * x;
            }
            const auto info = slot.getInfo();
            std::cout << "      plays at " << rate << " Hz: " << (finite ? "finite" : "NOT FINITE") << ", RMS "
                      << juce::String (juce::Decibels::gainToDecibels (std::sqrt (sum / static_cast<double> (buffer.size()))), 1)
                      << " dBFS, trained at " << info.trainedRate << " Hz"
                      << (info.hasLoudness ? ", loudness " + juce::String (info.loudnessDb, 1) + " dB" : juce::String()) << "\n";
            failuresHere += finite ? 0 : 1;
        }
    }

    const auto image = client.fetchImage (tone.imageUrl());
    const auto decoded = juce::ImageFileFormat::loadFrom (image.getData(), image.getSize());
    std::cout << "  picture: " << image.getSize() << " bytes, " << (decoded.isValid() ? "decoded " + juce::String (decoded.getWidth()) + "x" + juce::String (decoded.getHeight()) : juce::String ("NOT DECODED")) << "\n";
    const auto avatar = client.fetchImage (tone.creator.avatarUrl);
    std::cout << "  avatar: " << (juce::ImageFileFormat::loadFrom (avatar.getData(), avatar.getSize()).isValid() ? "decoded" : "NOT DECODED") << "\n";
    return failuresHere == 0 && decoded.isValid() ? 0 : 1;
}

/// Renders the real browser with live TONE3000 results (uses the signed-in
/// session in the default place). Never run in CI.
int liveBrowserScreens (const juce::File& folder)
{
    folder.createDirectory();
    RigProcessor rig;
    std::unique_ptr<juce::AudioProcessorEditor> editor (rig.createEditorAndMakeActive());
    auto& browser = dynamic_cast<RigEditor&> (*editor).getToneBrowser();
    auto snap = [&] (const char* name, int waitMs) {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (waitMs);
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile (name);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
        std::cout << "  wrote " << file.getFullPathName() << "\n";
    };
    browser.openFor (RigProcessor::Slot::pedal);
    snap ("live-pedal.png", 9000);
    browser.openFor (RigProcessor::Slot::amp);
    snap ("live-amp.png", 9000);
    browser.openTone (58569, RigProcessor::Slot::pedal);
    snap ("live-tone.png", 8000);
    rig.editorBeingDeleted (editor.get());
    return 0;
}

// ------------------------------------------------------------ the checks

void checkRig (const juce::File* renderFolder)
{
    std::cout << "\nSeptic Rig\n";
    const auto di = guitarDI();
    if (renderFolder != nullptr)
        writeWav (renderFolder->getChildFile ("00 guitar DI.wav"), di);

    RigProcessor rig;
    const int presetCount = rig.presets.getNumFactoryPresets();
    for (int p = 0; p < presetCount; ++p)
    {
        RigProcessor processor;
        processor.presets.load (p);
        const auto name = processor.presets.getFactoryPreset (p).name;
        double speed = 0.0;
        const auto out = run (processor, di, &speed);
        const double riffDb = rmsDb (out, static_cast<int> (0.1 * sampleRate), static_cast<int> (1.4 * sampleRate));
        const float peak = out.getMagnitude (0, out.getNumSamples());
        check (finite (out), name + ": output is finite");
        check (peak <= 1.0f, name + ": peak " + juce::String (septic::gainToDb (peak), 1) + " dBFS stays below full scale");
        check (riffDb > -30.0 && riffDb < -6.0, name + ": riff level " + juce::String (riffDb, 1) + " dBFS RMS");
        // 8x oversampling plus a convolution cab: 2.5x real time on one
        // core keeps the Rig under 40% of it. GitHub's shared Mac runners
        // swing 20-25% from run to run (2.0.1 measured 4.2-6.0x there, a
        // later run 3.2-4.7x with Septic Throat slowing the same amount).
        check (speed > 2.5, name + ": runs " + juce::String (speed, 1) + "x faster than real time");
        if (renderFolder != nullptr)
            writeWav (renderFolder->getChildFile ("rig " + juce::String (p + 1).paddedLeft ('0', 2) + " " + name + ".wav"), out);
    }

    {
        // Defaults have no delay or reverb, so the gate's silence is real silence.
        RigProcessor processor;
        const auto out = run (processor, di);
        const double tailDb = rmsDb (out, static_cast<int> (6.7 * sampleRate), static_cast<int> (0.6 * sampleRate));
        check (tailDb < -80.0, "gate closes after the riff (" + juce::String (tailDb, 1) + " dBFS)");
        std::cout << "  info  latency " << processor.getLatencySamples() << " samples\n";
    }

    for (int channel = 0; channel < 3; ++channel)
    {
        juce::AudioBuffer<float> sine (1, static_cast<int> (sampleRate * 1.5));
        for (int i = 0; i < sine.getNumSamples(); ++i)
            sine.setSample (0, i, static_cast<float> (0.3 * std::sin (2.0 * septic::pi * 2637.0 * i / sampleRate)));
        for (bool cabOn : { false, true })
        {
            RigProcessor processor;
            setParameter (processor.apvts, "channel", static_cast<float> (channel));
            setParameter (processor.apvts, "gain", 10.0f);
            setParameter (processor.apvts, "rotMode", 0.0f);
            setParameter (processor.apvts, "gateOn", 0.0f);
            setParameter (processor.apvts, "cabOn", cabOn ? 1.0f : 0.0f);
            const auto out = run (processor, sine);
            const double alias = inharmonicDb (out, 2637.0, static_cast<int> (0.4 * sampleRate));
            const juce::String label = juce::StringArray { "Sludge", "Death", "Crust" }[channel] + (cabOn ? " + cab" : " raw");
            check (alias < (cabOn ? -41.0 : -37.0), label + ": aliasing at full gain on a 2.6 kHz sine " + juce::String (alias, 1) + " dB");
        }
    }
}

/// The generated cabinets: finite, level-matched where the guitar lives,
/// and falling away above 6 kHz the way a real speaker does.
void checkCabs()
{
    for (int model = 0; model < septic::CabImpulse::modelCount; ++model)
    {
        const auto ir = septic::CabImpulse::generate (static_cast<septic::CabImpulse::Model> (model), sampleRate);
        bool ok = ! ir.empty();
        for (auto s : ir)
            ok = ok && std::isfinite (s);
        auto magnitudeDb = [&ir] (double f)
        {
            double re = 0.0, im = 0.0;
            for (size_t n = 0; n < ir.size(); ++n)
            {
                re += ir[n] * std::cos (2.0 * septic::pi * f * static_cast<double> (n) / sampleRate);
                im -= ir[n] * std::sin (2.0 * septic::pi * f * static_cast<double> (n) / sampleRate);
            }
            return 10.0 * std::log10 (re * re + im * im + 1.0e-30);
        };
        double mid = 0.0;
        for (double f : { 200.0, 400.0, 800.0, 1600.0 })
            mid += magnitudeDb (f) / 4.0;
        const double top = magnitudeDb (9000.0);
        const juce::String label = "cab " + juce::String (model + 1);
        check (ok, label + ": impulse response is finite");
        check (std::abs (mid) < 6.0, label + ": mids at " + juce::String (mid, 1) + " dB");
        check (top < mid - 20.0, label + ": 9 kHz sits " + juce::String (mid - top, 1) + " dB below the mids");
    }
}

void checkThroat (const juce::File* renderFolder)
{
    std::cout << "\nSeptic Throat\n";
    const auto vox = voice();
    if (renderFolder != nullptr)
        writeWav (renderFolder->getChildFile ("00 vocal DI.wav"), vox);

    {
        septic::PitchShifter shifter;
        shifter.prepare (sampleRate);
        shifter.setSemitones (-12.0);
        juce::AudioBuffer<float> out (1, static_cast<int> (sampleRate));
        for (int i = 0; i < out.getNumSamples(); ++i)
            out.setSample (0, i, static_cast<float> (shifter.process (std::sin (2.0 * septic::pi * 220.0 * i / sampleRate))));
        const double pitch = estimatePitch (out, 4800, 38400);
        check (std::abs (pitch - 110.0) < 4.0, "Gut voice shifts 220 Hz down an octave (" + juce::String (pitch, 1) + " Hz)");
    }

    ThroatProcessor throat;
    for (int p = 0; p < throat.presets.getNumFactoryPresets(); ++p)
    {
        ThroatProcessor processor;
        processor.presets.load (p);
        const auto name = processor.presets.getFactoryPreset (p).name;
        double speed = 0.0;
        const auto out = run (processor, vox, &speed);
        const double level = rmsDb (out, 0, static_cast<int> (4.2 * sampleRate));
        const float peak = out.getMagnitude (0, out.getNumSamples());
        check (finite (out), name + ": output is finite");
        check (peak <= 1.0f, name + ": peak " + juce::String (septic::gainToDb (peak), 1) + " dBFS");
        check (level > -32.0 && level < -6.0, name + ": level " + juce::String (level, 1) + " dBFS RMS");
        check (speed > 4.0, name + ": runs " + juce::String (speed, 1) + "x faster than real time");
        if (renderFolder != nullptr)
            writeWav (renderFolder->getChildFile ("throat " + juce::String (p + 1).paddedLeft ('0', 2) + " " + name + ".wav"), out);
    }
}
/// The frequency of the strongest spectral peak, by FFT.
double dominantFrequency (const std::vector<float>& x, int start, double rate)
{
    constexpr int order = 15;
    constexpr int size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> data (static_cast<size_t> (size * 2), 0.0f);
    for (int i = 0; i < size && start + i < static_cast<int> (x.size()); ++i)
        data[static_cast<size_t> (i)] = x[static_cast<size_t> (start + i)]
                                        * static_cast<float> (0.5 - 0.5 * std::cos (2.0 * septic::pi * i / (size - 1)));
    fft.performFrequencyOnlyForwardTransform (data.data());
    int best = 1;
    for (int bin = 2; bin < size / 2; ++bin)
        if (data[static_cast<size_t> (bin)] > data[static_cast<size_t> (best)])
            best = bin;
    return best * rate / size;
}

void checkCaptures()
{
    std::cout << "\nNAM captures\n";
    const juce::File examples (SEPTIC_NAM_EXAMPLES);
    for (const auto* name : { "wavenet_a1_standard.nam", "A2.nam", "lstm.nam" })
    {
        const auto file = examples.getChildFile (name);
        for (double rate : { 48000.0, 44100.0, 96000.0 })
        {
            septic::CaptureSlot slot;
            slot.prepare (rate, blockSize);
            juce::String error;
            const bool loaded = slot.load (file, error);
            const juce::String label = juce::String (name) + " at " + juce::String (rate / 1000.0, 1) + " kHz";
            check (loaded, label + ": loads" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));
            if (! loaded)
                continue;

            const int total = static_cast<int> (rate * 3.0);
            std::vector<float> audio (static_cast<size_t> (total));
            for (int i = 0; i < total; ++i)
                audio[static_cast<size_t> (i)] = static_cast<float> (0.1 * std::sin (2.0 * septic::pi * 220.0 * i / rate));
            const auto started = juce::Time::getHighResolutionTicks();
            for (int start = 0; start < total; start += blockSize)
                slot.process (audio.data() + start, std::min (blockSize, total - start));
            const double seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - started);

            bool finite = true;
            double energy = 0.0;
            for (float x : audio)
            {
                finite = finite && std::isfinite (x);
                energy += static_cast<double> (x) * x;
            }
            const double level = septic::gainToDb (std::sqrt (energy / total));
            const double pitch = dominantFrequency (audio, total / 3, rate);
            const auto info = slot.getInfo();
            check (finite && level > -60.0, label + ": plays (" + juce::String (level, 1) + " dBFS RMS"
                                               + (info.resampled ? ", resampled from " + juce::String (info.trainedRate / 1000.0, 1) + " kHz" : juce::String()) + ")");
            check (std::abs (pitch - 220.0) < 3.0, label + ": keeps pitch (220 Hz in, " + juce::String (pitch, 1) + " Hz out)");
            // A full-size WaveNet is the heaviest thing in the suite; 2x
            // real time on one core keeps it under half the CPU.
            check ((total / rate) / seconds > 2.0, label + ": runs " + juce::String ((total / rate) / seconds, 1) + "x faster than real time");
        }
    }
    {
        septic::CaptureSlot slot;
        slot.prepare (48000.0, blockSize);
        juce::String error;
        const bool failed = ! slot.load (examples.getChildFile ("not-there.nam"), error);
        check (failed && error.isNotEmpty() && ! slot.isLoaded(), "a missing file fails cleanly (" + error + ")");
    }
}

void checkTone3000()
{
    std::cout << "\nTONE3000\n";
    using namespace septic::t3k;

    // RFC 7636, appendix B.
    check (Pkce::challengeFor ("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk") == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM",
           "PKCE challenge matches the RFC 7636 test vector");
    const auto pkce = Pkce::generate();
    check (pkce.verifier.length() >= 43 && pkce.verifier.length() <= 128 && ! pkce.verifier.containsAnyOf ("+/="),
           "PKCE verifier is URL-safe and " + juce::String (pkce.verifier.length()) + " characters");

    const auto page = parseTonePage (juce::JSON::parse (R"({
        "data": [{
            "id": 4242, "title": " 5150 Block Letter - Drop A ", "description": "Tight. Very tight.",
            "gear": "amp-cab", "format": "nam", "license": "cc-by",
            "user": { "id": 7, "username": "gravedigger", "display_name": null, "is_verified": false,
                      "avatar_url": "https://example.com/a.png", "url": "https://www.tone3000.com/gravedigger" },
            "images": ["https://example.com/t.jpg"], "makes": [{ "id": 1, "name": "Peavey 5150" }],
            "tags": [{ "id": 2, "name": "high-gain" }], "sizes": ["standard", "feather"],
            "downloads_count": 1200, "favorites_count": 99, "models_count": 3, "is_favorite": true,
            "url": "https://www.tone3000.com/tones/5150-4242"
        }],
        "page": 1, "page_size": 24, "total": 30, "total_pages": 2 })"));
    check (page.tones.size() == 1 && page.hasMore(), "a page of tones parses, with more to load");
    const auto& tone = page.tones.getReference (0);
    check (tone.title == "5150 Block Letter - Drop A" && tone.creator.shownName() == "gravedigger" && tone.makes[0] == "Peavey 5150"
               && tone.tags[0] == "high-gain" && tone.isFavorite && tone.downloads == 1200,
           "tone fields, creator (falling back to username), makes and tags come through");
    check (gearLabel (tone.gear) == "Amp + Cab" && formatLabel (tone.format) == "NAM" && licenseLabel (tone.license) == "CC BY",
           "gear, format and licence read the way TONE3000 shows them");
    check (destinationFor (tone) == Destination::ampCapture, "an amp + cab tone goes to the amp's Capture channel");
    Tone pedal = tone;
    pedal.gear = "pedal";
    Tone ir = tone;
    ir.format = "ir";
    ir.gear = "cab";
    check (destinationFor (pedal) == Destination::pedalCapture && destinationFor (ir) == Destination::cabinetIR,
           "pedal tones go to the Rot pedal's Capture mode, IRs to the cab");

    const auto models = parseModels (juce::JSON::parse (R"({ "data": [
        { "id": 11, "tone_id": 4242, "name": "Gain 7", "size": "standard", "model_url": "https://www.tone3000.com/api/v1/models/11/download", "architecture_version": "1" } ] })"));
    check (models.size() == 1 && models[0].name == "Gain 7" && models[0].url.contains ("/models/11"), "models parse with their download URL");

    SearchQuery query;
    query.text = "death metal";
    query.gears = "amp_amp-cab";
    check (query.toQueryString() == "query=death%20metal&page=1&page_size=24&sort=best-match&gears=amp_amp-cab",
           "a search becomes " + query.toQueryString());
    check (styleShortcuts().size() >= 10, juce::String (styleShortcuts().size()) + " style shortcuts for death metal, sludge and crust");

    const auto url = authorizeUrl ("pub_test", pkce, "state123", "select_tone", "amp_amp-cab").toString (true);
    check (url.contains ("prompt=select_tone") && url.contains ("code_challenge_method=S256") && url.contains ("preview=true")
               && url.contains ("redirect_uri=http%3A%2F%2F127.0.0.1%3A47823%2Fcallback"),
           "the browse URL asks for tone selection with audio previews and returns to the plugin");

    const auto parsed = LoopbackReceiver::parseRequestLine ("GET /callback?code=abc%2B1&state=xyz&tone_id=4242 HTTP/1.1");
    check (parsed["code"] == "abc+1" && parsed["state"] == "xyz" && parsed["tone_id"] == "4242", "the redirect's code, state and tone ID are read");

    // A real round trip through the loopback listener.
    LoopbackReceiver receiver;
    juce::StringPairArray received;
    bool done = false;
    const bool listening = receiver.start (loopbackPort, [&] (const juce::StringPairArray& p) { received = p; done = true; }, 20);
    check (listening, "listens on 127.0.0.1:" + juce::String (loopbackPort));
    if (listening)
    {
        juce::String reply;
        std::thread browser ([&reply] {
            juce::Thread::sleep (100);
            if (auto stream = juce::URL ("http://127.0.0.1:" + juce::String (loopbackPort) + "/callback?code=round&state=trip&tone_id=7")
                                  .createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (5000)))
                reply = stream->readEntireStreamAsString();
        });
        for (int i = 0; i < 100 && ! done; ++i)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        browser.join();
        check (done && received["code"] == "round" && received["tone_id"] == "7", "a browser redirect reaches the plugin");
        check (reply.contains ("Septic Rig") && reply.contains ("Powered by TONE3000"), "the browser is told it can go back to Septic Rig");
    }
}

void checkCaptureChannel()
{
    std::cout << "\nCapture channel\n";
    const juce::File model = juce::File (SEPTIC_NAM_EXAMPLES).getChildFile ("wavenet_a1_standard.nam");
    const auto di = guitarDI();
    for (double rate : { 48000.0, 44100.0 })
    {
        RigProcessor processor;
        setParameter (processor.apvts, "channel", static_cast<float> (RigProcessor::captureChannel));
        processor.setPlayConfigDetails (1, 2, rate, blockSize);
        processor.prepareToPlay (rate, blockSize);
        RigProcessor::SlotSource source;
        source.title = "Example capture";
        source.creator = "sdatkinson";
        juce::String error;
        check (processor.loadSlot (RigProcessor::Slot::amp, model, source, error), "loads a capture into the amp" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));

        juce::AudioBuffer<float> out (2, di.getNumSamples());
        juce::AudioBuffer<float> block (2, blockSize);
        juce::MidiBuffer midi;
        for (int start = 0; start < di.getNumSamples(); start += blockSize)
        {
            const int n = std::min (blockSize, di.getNumSamples() - start);
            juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), 2, n);
            view.clear();
            view.copyFrom (0, 0, di, 0, start, n);
            processor.processBlock (view, midi);
            out.copyFrom (0, start, view, 0, 0, n);
            out.copyFrom (1, start, view, 1, 0, n);
        }
        const double level = rmsDb (out, static_cast<int> (0.1 * rate), static_cast<int> (1.4 * rate));
        check (finite (out) && level > -40.0 && level < -3.0,
               "riff through the capture at " + juce::String (rate / 1000.0, 1) + " kHz: " + juce::String (level, 1) + " dBFS RMS");

        // The session remembers what was loaded, and brings it back.
        juce::MemoryBlock state;
        processor.getStateInformation (state);
        RigProcessor restored;
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        const auto back = restored.getSource (RigProcessor::Slot::amp);
        check (back.title == "Example capture" && back.creator == "sdatkinson" && back.path == model.getFullPathName(),
               "a saved session restores the capture and its credit");
    }

    {
        RigProcessor processor;
        setParameter (processor.apvts, "rotMode", static_cast<float> (RigProcessor::captureRotMode));
        juce::String error;
        check (processor.loadSlot (RigProcessor::Slot::pedal, juce::File (SEPTIC_NAM_EXAMPLES).getChildFile ("lstm.nam"), {}, error),
               "loads a capture into the Rot pedal");
        const auto out = run (processor, di);
        check (finite (out) && rmsDb (out, 4800, 48000) > -40.0, "the riff plays through a captured pedal into the Death channel");
    }
}

/// What a host does to a plugin, compressed: odd sample rates, odd and
/// changing block sizes, every parameter automated at random, and the
/// state saved and restored mid-stream.
template <typename Processor>
void torture (const juce::String& label)
{
    juce::Random random (31337);
    bool allFinite = true;
    float worstPeak = 0.0f;
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        Processor processor;
        processor.setPlayConfigDetails (1, 2, rate, 1024);
        processor.prepareToPlay (rate, 1024);
        juce::AudioBuffer<float> buffer (2, 1024);
        juce::MidiBuffer midi;
        auto& parameters = processor.getParameters();
        for (int block = 0; block < 300; ++block)
        {
            const int n = 1 + random.nextInt (1024);
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), 2, n);
            for (int i = 0; i < n; ++i)
            {
                const float x = 0.5f * (random.nextFloat() * 2.0f - 1.0f) * (block % 7 == 0 ? 0.0f : 1.0f);
                view.setSample (0, i, x);
                view.setSample (1, i, x);
            }
            if (block % 3 == 0)
                for (int k = 0; k < 4; ++k)
                    parameters[random.nextInt (parameters.size())]->setValueNotifyingHost (random.nextFloat());
            processor.processBlock (view, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float y = view.getSample (c, i);
                    allFinite = allFinite && std::isfinite (y);
                    worstPeak = std::max (worstPeak, std::abs (y));
                }
        }
    }
    check (allFinite, label + ": survives random automation, block sizes 1-1024 and 44.1-192 kHz");
    check (worstPeak <= 1.0f, label + ": never exceeds full scale under abuse (peak " + juce::String (worstPeak, 3) + ")");

    // Save, change everything, restore: every parameter must come back.
    Processor original;
    for (auto* parameter : original.getParameters())
        parameter->setValueNotifyingHost (random.nextFloat());
    juce::MemoryBlock state;
    original.getStateInformation (state);
    Processor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    bool same = true;
    for (int i = 0; i < original.getParameters().size(); ++i)
    {
        // Compare what the user sees: a switch at 0.84 and at 1.0 are both "on".
        const auto saved = original.getParameters()[i]->getCurrentValueAsText();
        const auto back = restored.getParameters()[i]->getCurrentValueAsText();
        if (saved != back)
        {
            same = false;
            std::cout << "        " << original.getParameters()[i]->getName (40) << ": saved " << saved << ", restored " << back << "\n";
        }
    }
    check (same, label + ": every parameter survives a save and restore");
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;
    std::unique_ptr<juce::File> renderFolder;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String argument (argv[i]);
        if (argument == "--render" && i + 1 < argc)
        {
            renderFolder = std::make_unique<juce::File> (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1]));
            renderFolder->createDirectory();
        }
        if (argument == "--live-browser" && i + 1 < argc)
            return liveBrowserScreens (juce::File (argv[i + 1]));
        if (argument == "--live" && i + 2 < argc)
            return liveTone3000 (juce::File (argv[i + 1]), juce::File (argv[i + 2]));
        if (argument == "--screenshots" && i + 1 < argc)
        {
            const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1]);
            folder.createDirectory();
            RigProcessor rig;
            rig.presets.load (0);
            screenshot (rig, folder.getChildFile ("septic-rig.png"), 1.0f);
            screenshotTone3000 (folder);
            ThroatProcessor throat;
            throat.presets.load (0);
            screenshot (throat, folder.getChildFile ("septic-throat.png"), 1.0f);
            return 0;
        }
    }

    checkRig (renderFolder.get());
    checkCabs();
    checkThroat (renderFolder.get());

    checkCaptures();
    checkTone3000();
    checkCaptureChannel();

    std::cout << "\nHost abuse\n";
    torture<RigProcessor> ("Septic Rig");
    torture<ThroatProcessor> ("Septic Throat");

    std::cout << "\n" << (failures == 0 ? "All checks passed." : juce::String (failures) + " check(s) failed.") << "\n";
    return failures == 0 ? 0 : 1;
}
