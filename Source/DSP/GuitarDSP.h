#pragma once

#include "DSPCore.h"

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <complex>
#include <cstdint>

// The guitar signal path of Septic Rig. Everything nonlinear (sub octave,
// Rot pedal, preamp, power amp) runs at the oversampled rate the processor
// hands it; the gate, cab, EQ and delay run at the host rate.
namespace septic
{
// ---------------------------------------------------------------- gate

/// A hard, fast metal gate: opens in a fraction of a millisecond, holds
/// briefly, then closes over the release time. Hysteresis keeps it from
/// chattering on decaying notes.
class NoiseGate
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        detector.prepare (fs, 0.2, 6.0);
        holdSamples = static_cast<int> (0.025 * fs);
        attack = std::exp (-1.0 / (0.0003 * fs));
        reset();
    }

    void reset()
    {
        detector.reset();
        gain = 0.0;
        open = false;
        hold = 0;
    }

    void setParameters (double thresholdDb, double releaseMs)
    {
        openLevel = dbToGain (thresholdDb);
        closeLevel = openLevel * 0.5;
        release = std::exp (-1.0 / (std::max (releaseMs, 1.0) * 0.001 * sampleRate));
    }

    /// Feed the key (dry input) sample; returns the gain to apply.
    double process (double key)
    {
        const double level = detector.process (key);
        if (level > openLevel)
        {
            open = true;
            hold = holdSamples;
        }
        else if (level < closeLevel)
        {
            if (hold > 0)
                --hold;
            else
                open = false;
        }
        const double target = open ? 1.0 : 0.0;
        const double c = target > gain ? attack : release;
        gain = target + c * (gain - target);
        return gain;
    }

    bool isOpen() const { return open; }

private:
    Envelope detector;
    double sampleRate = 48000.0, openLevel = 0.001, closeLevel = 0.0005;
    double attack = 0.0, release = 0.0, gain = 0.0;
    int holdSamples = 0, hold = 0;
    bool open = false;
};

// ---------------------------------------------------------------- sub octave

/// Analog-style octave divider: a flip-flop clocked by the fundamental,
/// shaped by the playing envelope. Best on single notes and power-chord
/// roots, where it adds a sub-bass growl underneath the riff.
class SubOctave
{
public:
    void prepare (double fs)
    {
        lp1.setLowPass (fs, 220.0, 0.6);
        lp2.setLowPass (fs, 220.0, 0.6);
        smooth.setLowPass (fs, 900.0, 0.5);
        env.prepare (fs, 3.0, 80.0);
        reset();
    }

    void reset()
    {
        lp1.reset(); lp2.reset(); smooth.reset(); env.reset();
        high = false;
        flip = 1.0;
    }

    double process (double x)
    {
        const double fundamental = lp2.process (lp1.process (x));
        const double level = env.process (fundamental);
        const double hysteresis = 0.2 * level + 1.0e-5;
        if (! high && fundamental > hysteresis)
        {
            high = true;
            flip = -flip;
        }
        else if (high && fundamental < -hysteresis)
        {
            high = false;
        }
        return smooth.process (flip) * level * 2.5;
    }

private:
    Biquad lp1, lp2, smooth;
    Envelope env;
    bool high = false;
    double flip = 1.0;
};

// ---------------------------------------------------------------- Rot pedal

/// The pedal in front of the amp.
///  - Tight: a screamer-style boost. Mostly level and mid push, it cuts the
///    lows the amp would otherwise turn to mud on a low-tuned guitar.
///  - Chainsaw: the Swedish death metal pedal with every knob maxed, a hard
///    clipper into a huge low and upper-mid double hump.
///  - Filth: a starved, sputtering fuzz for crust and sludge.
class RotPedal
{
public:
    enum class Mode { off = 0, tight, chainsaw, filth };

    void prepare (double fs)
    {
        sampleRate = fs;
        screamerHighPass.setHighPass (fs, 720.0);
        chainsawInput.setHighPass (fs, 70.0);
        chainsawLow.setPeak (fs, 100.0, 1.0, 9.0);
        chainsawScoop.setPeak (fs, 420.0, 1.0, -3.0);
        chainsawHigh.setPeak (fs, 1500.0, 1.1, 15.0);
        chainsawEdge.setPeak (fs, 3200.0, 1.8, 6.0);
        filthDc.setHighPass (fs, 40.0);
        filthEnv.prepare (fs, 1.0, 40.0);
        reset();
        setParameters (Mode::tight, 2.0, 5.0, 6.0);
    }

    void reset()
    {
        screamerHighPass.reset(); tone.reset(); tone2.reset();
        chainsawInput.reset(); chainsawLow.reset(); chainsawScoop.reset(); chainsawHigh.reset(); chainsawEdge.reset();
        filthDc.reset(); filthEnv.reset();
    }

    /// drive and tone are 0-10; level is in dB.
    void setParameters (Mode newMode, double drive, double toneKnob, double levelDb)
    {
        mode = newMode;
        const double t = toneKnob / 10.0;
        switch (mode)
        {
            case Mode::tight:
                driveGain = dbToGain (drive * 4.0);
                tone.setLowPass (sampleRate, 1200.0 * std::pow (8.0, t), 0.6);
                break;
            case Mode::chainsaw:
                driveGain = dbToGain (14.0 + drive * 3.4);
                tone.setLowPass (sampleRate, 2600.0 * std::pow (3.5, t), 0.7);
                tone2.setLowPass (sampleRate, 2600.0 * std::pow (3.5, t), 0.7);
                break;
            case Mode::filth:
                driveGain = dbToGain (16.0 + drive * 3.6);
                filthBias = 0.35 - 0.025 * drive;
                tone.setLowPass (sampleRate, 2200.0 * std::pow (5.0, t), 0.6);
                break;
            case Mode::off:
                break;
        }
        level = dbToGain (levelDb);
    }

    double process (double x)
    {
        switch (mode)
        {
            case Mode::off:
                return x;

            case Mode::tight:
            {
                // Clean path plus clipped high-passed path, like the circuit.
                const double clipped = std::tanh (driveGain * screamerHighPass.process (x));
                return tone.process (x + 0.45 * clipped) * level;
            }

            case Mode::chainsaw:
            {
                const double u = driveGain * chainsawInput.process (x);
                // A hard-kneed diode pair.
                const double clipped = u / std::pow (1.0 + std::pow (std::abs (u), 2.5), 0.4);
                double y = chainsawLow.process (clipped);
                y = chainsawScoop.process (y);
                y = chainsawHigh.process (y);
                y = chainsawEdge.process (y);
                y = tone2.process (tone.process (y));
                return y * 0.22 * level;
            }

            case Mode::filth:
            {
                // The bias collapses as you dig in, which makes the fuzz
                // sputter and gate itself on the decay.
                const double envelope = filthEnv.process (x);
                const double bias = filthBias * (1.0 - std::min (1.0, envelope * 4.0));
                const double u = driveGain * x;
                double y = std::tanh (u + bias) - std::tanh (bias);
                y = 0.85 * y + 0.15 * (std::abs (y) - 0.5);
                return tone.process (filthDc.process (y)) * 0.5 * level;
            }
        }
        return x;
    }

private:
    double sampleRate = 192000.0, driveGain = 1.0, level = 1.0, filthBias = 0.3;
    Mode mode = Mode::tight;
    OnePole screamerHighPass, filthDc;
    Biquad tone, tone2, chainsawLow, chainsawScoop, chainsawHigh, chainsawEdge;
    OnePole chainsawInput;
    Envelope filthEnv;
};

// ---------------------------------------------------------------- amp

/// A high-gain amplifier modelled stage by stage the way the circuits are
/// built: each triode stage has a coupling cap, a partly bypassed cathode
/// (less gain in the lows, which is what keeps modern high gain tight), an
/// asymmetric grid-conduction / cutoff transfer with bias that drifts as
/// grid current charges the coupling cap, and a Miller roll-off. A bright
/// cap sits across the gain pot. After the preamp: a passive-style tone
/// stack, then a push-pull power amp with resonance and presence in its
/// feedback loop, and supply sag.
class AmpModel
{
public:
    enum class Channel { sludge = 0, death, crust };

    struct Settings
    {
        Channel channel = Channel::death;
        double gain = 7, bass = 5, mid = 5, treble = 6, presence = 6, depth = 5, master = 5, sag = 4;
    };

    void prepare (double fs)
    {
        sampleRate = fs;
        sagEnv.prepare (fs, 6.0, 180.0);
        dcBlock.setHighPass (fs, 12.0);
        configured = false;
        reset();
    }

    void reset()
    {
        for (auto& s : stages)
        {
            s.coupling.reset(); s.cathode.reset(); s.miller.reset(); s.miller2.reset(); s.biasEnv.reset();
        }
        bright.reset(); toneBass.reset(); toneMid.reset(); toneTreble.reset(); toneLowPass.reset(); honk.reset();
        depthFilter.reset(); presenceFilter.reset(); powerLowPass.reset(); transformer.reset();
        sagEnv.reset(); dcBlock.reset();
        lastOut = 0.0;
    }

    void setSettings (const Settings& s)
    {
        const bool channelChanged = ! configured || s.channel != settings.channel;
        settings = s;
        if (channelChanged)
            configureChannel();
        configured = true;

        const auto& v = voicing();
        // The gain pot: an audio-taper divider in front of the second stage.
        const double g = std::clamp (settings.gain / 10.0, 0.0, 1.0);
        gainPot = v.gainFloor + (1.0 - v.gainFloor) * std::pow (g, 2.2);
        // The bright cap matters most with the pot low, and fades out as it opens.
        bright.setHighShelf (sampleRate, v.brightHz, v.brightDb * (1.0 - 0.7 * g), 0.6);

        toneBass.setLowShelf (sampleRate, v.bassHz, 3.0 + (settings.bass - 5.0) * 2.0, 0.6);
        toneMid.setPeak (sampleRate, v.midHz, 0.6, v.midScoopDb + (settings.mid - 5.0) * 2.2);
        toneTreble.setHighShelf (sampleRate, v.trebleHz, (settings.treble - 5.0) * 2.2, 0.6);

        depthFilter.setPeak (sampleRate, v.depthHz, 0.8, settings.depth * 1.3);
        presenceFilter.setHighShelf (sampleRate, v.presenceHz, settings.presence * 1.2 - 1.0, 0.6);
        powerGain = v.powerDrive * dbToGain ((settings.master - 5.0) * 2.0);
        sagAmount = v.sagScale * settings.sag / 10.0;
    }

    double process (double x)
    {
        const auto& v = voicing();
        double y = x;

        for (int i = 0; i < v.stageCount; ++i)
        {
            auto& stage = stages[static_cast<size_t> (i)];
            const auto& spec = v.stages[static_cast<size_t> (i)];
            if (i == 1)
                y = bright.process (y) * gainPot;

            double u = stage.cathode.process (stage.coupling.process (y)) * spec.gain;

            // Grid current charges the coupling cap and drags the bias
            // negative while a note is held: the bloom, and in Sludge the
            // farty blocking.
            const double drift = stage.biasEnv.process (std::max (0.0, u - 0.5));
            const double bias = spec.bias - spec.blocking * drift;
            y = triode (u + bias, spec.knee) - triode (bias, spec.knee);
            y = stage.miller2.process (stage.miller.process (y));
        }

        // Tone stack.
        y = honk.process (toneLowPass.process (toneTreble.process (toneMid.process (toneBass.process (y))))) * v.stackLoss;

        // Power amp: resonance and presence act in the feedback loop, so
        // they shape what clips; sag pulls the drive down as it works hard.
        double u = presenceFilter.process (depthFilter.process (y)) * powerGain;
        u /= 1.0 + sagAmount * sagEnv.process (lastOut);
        lastOut = pushPull (u);
        const double out = transformer.process (powerLowPass.process (lastOut));
        return dcBlock.process (out) * v.outputTrim;
    }

private:
    struct StageSpec
    {
        double couplingHz, cathodeHz, cathodeDb, gain, millerHz, bias, blocking, knee;
    };

    struct Voicing
    {
        int stageCount;
        std::array<StageSpec, 5> stages;
        double gainFloor, brightHz, brightDb;
        double bassHz, midHz, midScoopDb, trebleHz, stackLowPassHz, stackLoss;
        double honkHz, honkDb; // a fixed dip where boxy, nasal amp sims live
        double depthHz, presenceHz, powerDrive, sagScale, outputTrim;
    };

    /// 12AX7 into a plate load, normalised: grid conduction rounds the
    /// positive swing off early; cutoff stops the negative swing later and
    /// harder. Inverting, like the real stage.
    static double triode (double u, double knee)
    {
        if (u >= 0.0)
            return -u / std::sqrt (1.0 + u * u);
        const double a = -u / 1.6;
        return 1.6 * a / std::pow (1.0 + std::pow (a, knee), 1.0 / knee);
    }

    /// Push-pull pair: symmetrical, soft until it isn't.
    static double pushPull (double u)
    {
        const double a = std::abs (u);
        return std::copysign (a / std::pow (1.0 + std::pow (a, 2.5), 0.4), u);
    }

    const Voicing& voicing() const
    {
        // couplingHz, cathodeHz, cathodeDb, gain, millerHz, bias, blocking, knee
        static const Voicing death {
            4,
            {{ { 20.0, 280.0, -9.0, 9.0, 30000.0, -0.10, 0.10, 4.0 },
               { 180.0, 450.0, -6.0, 14.0, 20000.0, -0.15, 0.15, 4.0 },
               { 90.0, 220.0, -5.0, 10.0, 16000.0, -0.15, 0.15, 3.5 },
               { 40.0, 150.0, -2.0, 3.0, 14000.0, -0.05, 0.05, 3.0 },
               { 30.0, 100.0, 0.0, 1.0, 9000.0, 0.0, 0.0, 3.0 } }},
            0.02, 1800.0, 6.0,
            110.0, 430.0, -10.0, 2600.0, 14000.0, 1.0,
            1050.0, -4.5,
            90.0, 3200.0, 1.2, 0.35, 0.6 };

        static const Voicing sludge {
            4,
            {{ { 15.0, 150.0, -6.0, 8.0, 26000.0, -0.20, 0.35, 2.5 },
               { 60.0, 250.0, -4.0, 12.0, 15000.0, -0.25, 0.45, 2.5 },
               { 40.0, 150.0, -3.0, 8.0, 12000.0, -0.20, 0.35, 2.5 },
               { 30.0, 100.0, -1.0, 2.5, 10000.0, -0.10, 0.20, 2.5 },
               { 30.0, 100.0, 0.0, 1.0, 9000.0, 0.0, 0.0, 3.0 } }},
            0.03, 1400.0, 4.0,
            90.0, 550.0, -5.0, 2400.0, 10000.0, 1.0,
            1100.0, -3.5,
            75.0, 2800.0, 1.6, 1.0, 0.5 };

        static const Voicing crust {
            3,
            {{ { 30.0, 300.0, -6.0, 10.0, 28000.0, -0.10, 0.15, 3.0 },
               { 120.0, 400.0, -5.0, 16.0, 18000.0, -0.20, 0.20, 3.0 },
               { 70.0, 250.0, -3.0, 6.0, 13000.0, -0.15, 0.15, 3.0 },
               { 30.0, 100.0, 0.0, 1.0, 9000.0, 0.0, 0.0, 3.0 },
               { 30.0, 100.0, 0.0, 1.0, 9000.0, 0.0, 0.0, 3.0 } }},
            0.03, 2000.0, 5.0,
            120.0, 900.0, 1.0, 2800.0, 12000.0, 1.0,
            1250.0, -2.5,
            100.0, 3000.0, 1.4, 0.6, 0.5 };

        switch (settings.channel)
        {
            case Channel::sludge: return sludge;
            case Channel::crust: return crust;
            case Channel::death: break;
        }
        return death;
    }

    void configureChannel()
    {
        const auto& v = voicing();
        for (size_t i = 0; i < stages.size(); ++i)
        {
            const auto& spec = v.stages[i];
            stages[i].coupling.setHighPass (sampleRate, spec.couplingHz);
            stages[i].cathode.setLowShelf (sampleRate, spec.cathodeHz, spec.cathodeDb, 0.55);
            stages[i].miller.setLowPass (sampleRate, spec.millerHz);
            stages[i].miller2.setLowPass (sampleRate, spec.millerHz * 1.6);
            stages[i].biasEnv.prepare (sampleRate, 3.0, 60.0);
        }
        toneLowPass.setLowPass (sampleRate, v.stackLowPassHz, 0.6);
        honk.setPeak (sampleRate, v.honkHz, 0.9, v.honkDb);
        powerLowPass.setLowPass (sampleRate, 16000.0, 0.6);
        transformer.setHighPass (sampleRate, 45.0, 0.6);
    }

    struct Stage
    {
        OnePole coupling, miller, miller2;
        Biquad cathode;
        Envelope biasEnv;
    };

    double sampleRate = 192000.0, gainPot = 1.0, powerGain = 1.0, sagAmount = 0.0, lastOut = 0.0;
    bool configured = false;
    Settings settings;
    std::array<Stage, 5> stages;
    Biquad bright, toneBass, toneMid, toneTreble, toneLowPass, honk, depthFilter, presenceFilter, powerLowPass, transformer;
    Envelope sagEnv;
    OnePole dcBlock;
};

// ---------------------------------------------------------------- cab

/// Built-in speaker cabinets as impulse responses, generated rather than
/// sampled. Each starts from the broad shape of a close-miked cab (the
/// low resonance, the cone's presence peaks, the steep fall above 5 kHz),
/// then adds what makes a real IR sound real and a filter cascade sound
/// synthetic: dozens of narrow cone-breakup peaks and notches through the
/// upper mids, and comb ripple from the cabinet's own reflections. The
/// result is made minimum phase, like a close mic.
class CabImpulse
{
public:
    enum class Model { cesspool = 0, bog, gutter, tar };

    static constexpr int modelCount = 4;

    /// The impulse response for `model` at `fs`, normalised so a guitar
    /// passes through at about the same loudness whichever cab is chosen.
    static std::vector<float> generate (Model model, double fs)
    {
        const auto& spec = specFor (model);
        constexpr int order = 15;
        constexpr int size = 1 << order;
        const int half = size / 2;

        // Log magnitude on the FFT grid.
        std::vector<double> logMag (static_cast<size_t> (size), 0.0);
        std::uint32_t seed = spec.seed;
        auto random = [&seed]
        {
            seed = seed * 1664525u + 1013904223u;
            return (seed >> 8) / 16777216.0;
        };

        struct Peak { double f, q, db; };
        std::vector<Peak> breakup;
        for (int i = 0; i < spec.breakupCount; ++i)
        {
            const double f = spec.breakupLow * std::pow (spec.breakupHigh / spec.breakupLow, random());
            const double depth = spec.breakupDepth * (0.4 + 0.6 * random());
            // Notches are deeper and narrower than peaks, as in measured cones.
            const bool notch = random() < 0.55;
            breakup.push_back ({ f, notch ? 6.0 + 10.0 * random() : 2.5 + 4.0 * random(), notch ? -depth * 1.3 : depth * 0.8 });
        }

        for (int k = 0; k <= half; ++k)
        {
            const double f = std::max (1.0, k * fs / size);
            double db = envelopeAt (spec, f);
            for (const auto& p : breakup)
            {
                // A resonance shape in log frequency.
                const double x = std::log2 (f / p.f) * p.q * 2.0;
                db += p.db / (1.0 + x * x);
            }
            // Reflections inside the cab: gentle comb ripple, fading out as
            // the cone gets directional.
            const double w = 2.0 * pi * f;
            const double fade = 1.0 / (1.0 + std::pow (f / 4000.0, 2.0));
            for (const auto& r : spec.reflections)
            {
                const double re = 1.0 + r[1] * fade * std::cos (w * r[0] * 0.001);
                const double im = -r[1] * fade * std::sin (w * r[0] * 0.001);
                db += 10.0 * std::log10 (re * re + im * im);
            }
            logMag[static_cast<size_t> (k)] = db * std::log (10.0) / 20.0;
        }
        for (int k = 1; k < half; ++k)
            logMag[static_cast<size_t> (size - k)] = logMag[static_cast<size_t> (k)];

        // Real cepstrum, folded, back to a minimum-phase spectrum.
        juce::dsp::FFT fft (order);
        std::vector<std::complex<float>> a (static_cast<size_t> (size)), b (static_cast<size_t> (size));
        for (int k = 0; k < size; ++k)
            a[static_cast<size_t> (k)] = { static_cast<float> (logMag[static_cast<size_t> (k)]), 0.0f };
        fft.perform (a.data(), b.data(), true);
        for (int n = 0; n < size; ++n)
        {
            const float scale = (n == 0 || n == half) ? 1.0f : (n < half ? 2.0f : 0.0f);
            a[static_cast<size_t> (n)] = { b[static_cast<size_t> (n)].real() * scale, 0.0f };
        }
        fft.perform (a.data(), b.data(), false);
        for (auto& c : b)
            c = std::complex<float> (std::exp (std::complex<double> (c.real(), c.imag())));
        fft.perform (b.data(), a.data(), true);

        const int length = std::min (half, static_cast<int> (std::ceil (0.085 * fs)));
        std::vector<float> ir (static_cast<size_t> (length));
        const int fadeStart = length * 2 / 3;
        double energy = 0.0;
        for (int n = 0; n < length; ++n)
        {
            double s = a[static_cast<size_t> (n)].real();
            if (n > fadeStart)
                s *= 0.5 + 0.5 * std::cos (pi * (n - fadeStart) / (length - fadeStart));
            ir[static_cast<size_t> (n)] = static_cast<float> (s);
            energy += s * s;
        }
        juce::ignoreUnused (energy);

        // Normalise on the response from 100 Hz to 4 kHz, where the guitar is.
        const double reference = referenceLevel (spec, fs, ir);
        for (auto& s : ir)
            s = static_cast<float> (s / reference * dbToGain (spec.makeUpDb));
        return ir;
    }

private:
    struct Spec
    {
        std::vector<std::array<double, 2>> envelope; // Hz, dB, interpolated in log frequency
        std::vector<std::array<double, 3>> resonances; // Hz, Q, dB
        int breakupCount;
        double breakupLow, breakupHigh, breakupDepth;
        std::vector<std::array<double, 2>> reflections; // ms, gain
        std::uint32_t seed;
        double makeUpDb;
    };

    static const Spec& specFor (Model model)
    {
        // A closed-back 4x12 with British 60 W speakers: thumping low
        // resonance, a dip at 1.5 kHz, a jagged 2-5 kHz presence region, then
        // a cliff. The tight, aggressive default.
        static const Spec cesspool {
            { { 20, -30 }, { 45, -14 }, { 70, -3 }, { 100, 3 }, { 140, 4.5 }, { 220, 4 }, { 320, 3 }, { 450, 1.5 }, { 700, 0.5 },
              { 900, -1 }, { 1100, -3.5 }, { 1400, -4 }, { 1700, -1.5 }, { 2200, 3 }, { 3000, 2 }, { 4000, 1.5 }, { 5000, -2 },
              { 6000, -9 },
              { 7000, -18 }, { 8500, -26 }, { 12000, -36 }, { 20000, -50 } },
            { { 110.0, 2.2, 3.0 } },
            34, 900.0, 7500.0, 5.0,
            { { 0.62, 0.22 }, { 1.45, 0.12 }, { 2.9, 0.06 } },
            0x5e971c, 0.0 };

        // A 4x12 with heavier-magnet 75 W speakers: deeper lows, scooped
        // mids, a smoother and brighter top. Big modern death metal.
        static const Spec bog {
            { { 20, -30 }, { 40, -12 }, { 60, -2 }, { 90, 4 }, { 130, 4.5 }, { 200, 2 }, { 350, -1 }, { 600, -2 },
              { 1000, -1 }, { 1600, -0.5 }, { 2500, 2 }, { 3500, 2.5 }, { 4500, 1 }, { 5500, -3 }, { 6500, -10 },
              { 8000, -20 }, { 10000, -30 }, { 14000, -40 }, { 20000, -52 } },
            { { 95.0, 2.0, 2.5 } },
            30, 1100.0, 8000.0, 4.0,
            { { 0.55, 0.2 }, { 1.7, 0.1 } },
            0xb09b09, -0.5 };

        // An open-back 2x12: lean lows, a honking mid push, raw upper mids.
        // Crust, d-beat and anything that has to cut through.
        static const Spec gutter {
            { { 20, -34 }, { 60, -13 }, { 90, -3 }, { 130, 1 }, { 200, 1.5 }, { 400, 1 }, { 800, 1.5 }, { 1200, -0.5 },
              { 1800, -1 }, { 2500, 2.5 }, { 3500, 2 }, { 4500, -1 }, { 5500, -6 }, { 7000, -16 }, { 9000, -27 },
              { 13000, -38 }, { 20000, -50 } },
            { { 125.0, 1.6, 2.0 } },
            36, 700.0, 7000.0, 5.5,
            { { 0.9, 0.18 }, { 2.3, 0.1 } },
            0x6077e4, -1.0 };

        // A sealed 1x15 with a heavy cone: huge low resonance, round mids, a
        // top end that is gone by 5 kHz. Sludge and doom.
        static const Spec tar {
            { { 20, -26 }, { 35, -11 }, { 55, -1 }, { 75, 3 }, { 110, 3.5 }, { 180, 2 }, { 300, 0.5 }, { 600, 0 },
              { 1000, -1 }, { 1600, -1.5 }, { 2200, 1 }, { 3000, 1.5 }, { 4000, 0 }, { 5000, -5 }, { 6000, -13 },
              { 7500, -24 }, { 10000, -36 }, { 20000, -52 } },
            { { 75.0, 2.0, 2.0 } },
            28, 600.0, 5000.0, 4.0,
            { { 0.8, 0.22 }, { 1.9, 0.12 } },
            0x7a7b17, -0.5 };

        switch (model)
        {
            case Model::bog: return bog;
            case Model::gutter: return gutter;
            case Model::tar: return tar;
            case Model::cesspool: break;
        }
        return cesspool;
    }

    static double envelopeAt (const Spec& spec, double f)
    {
        const auto& e = spec.envelope;
        double db = e.front()[1];
        if (f <= e.front()[0])
            db = e.front()[1];
        else if (f >= e.back()[0])
            db = e.back()[1];
        else
            for (size_t i = 1; i < e.size(); ++i)
                if (f < e[i][0])
                {
                    const double t = std::log (f / e[i - 1][0]) / std::log (e[i][0] / e[i - 1][0]);
                    // Smoothstep between breakpoints keeps the curve free of corners.
                    const double s = t * t * (3.0 - 2.0 * t);
                    db = e[i - 1][1] + (e[i][1] - e[i - 1][1]) * s;
                    break;
                }
        for (const auto& r : spec.resonances)
        {
            const double x = std::log2 (f / r[0]) * r[1] * 2.0;
            db += r[2] / (1.0 + x * x);
        }
        return db;
    }

    static double referenceLevel (const Spec&, double fs, const std::vector<float>& ir)
    {
        // Mean power gain across 100 Hz - 4 kHz, on a log-spaced grid.
        double sum = 0.0;
        int count = 0;
        for (double f = 100.0; f <= 4000.0; f *= 1.05)
        {
            double re = 0.0, im = 0.0;
            const double w = 2.0 * pi * f / fs;
            for (size_t n = 0; n < ir.size(); ++n)
            {
                re += ir[n] * std::cos (w * static_cast<double> (n));
                im -= ir[n] * std::sin (w * static_cast<double> (n));
            }
            sum += re * re + im * im;
            ++count;
        }
        return std::sqrt (sum / count);
    }
};

// ---------------------------------------------------------------- post EQ

/// Five bands chosen for low-tuned metal: Thump (the kick-drum punch of a
/// palm mute), Mud (where low tunings choke), Gut (the mids that cut
/// through), Bite (pick attack) and Fizz (what to tame).
class PostEQ
{
public:
    void prepare (double fs) { sampleRate = fs; }

    void reset() { for (auto& b : bands) b.reset(); }

    void setGains (double thump, double mud, double gut, double bite, double fizz)
    {
        bands[0].setLowShelf (sampleRate, 85.0, thump, 0.8);
        bands[1].setPeak (sampleRate, 260.0, 1.0, mud);
        bands[2].setPeak (sampleRate, 750.0, 0.9, gut);
        bands[3].setPeak (sampleRate, 2600.0, 1.0, bite);
        bands[4].setHighShelf (sampleRate, 6000.0, fizz, 0.7);
    }

    double process (double x)
    {
        for (auto& b : bands)
            x = b.process (x);
        return x;
    }

private:
    double sampleRate = 48000.0;
    std::array<Biquad, 5> bands;
};

// ---------------------------------------------------------------- delay

/// Dark ping-pong tape echo. The repeats lose top and bottom and pick up a
/// little dirt each time around, so long feedback dissolves instead of
/// cluttering a downtuned mix.
class TapeDelay
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        for (auto& line : lines)
            line.prepare (static_cast<int> (fs * 2.2));
        for (auto& f : lowCut) f.setHighPass (fs, 110.0, 0.6);
        for (auto& f : highCut) f.setLowPass (fs, 3200.0, 0.6);
        time.prepare (fs, 120.0);
        reset();
    }

    void reset()
    {
        for (auto& line : lines) line.reset();
        for (auto& f : lowCut) f.reset();
        for (auto& f : highCut) f.reset();
        phase = 0.0;
        feedbackL = feedbackR = 0.0;
    }

    void setParameters (double milliseconds, double newFeedback, double newMix)
    {
        time.setTarget (std::clamp (milliseconds, 20.0, 2000.0) * 0.001 * sampleRate);
        feedback = std::clamp (newFeedback, 0.0, 0.95);
        mix = std::clamp (newMix, 0.0, 1.0);
    }

    void snap() { time.snap (time.value()); }

    void process (double in, double& left, double& right)
    {
        phase += 0.35 / sampleRate;
        if (phase >= 1.0) phase -= 1.0;
        const double wow = std::sin (2.0 * pi * phase) * 0.0012 * sampleRate;
        const double delay = std::max (1.0, time.next() + wow);

        const double outL = lines[0].read (delay);
        const double outR = lines[1].read (delay);
        lines[0].push (static_cast<float> (in + feedbackR));
        lines[1].push (static_cast<float> (feedbackL));
        feedbackL = std::tanh (highCut[0].process (lowCut[0].process (outL)) * feedback * 1.1) / 1.1;
        feedbackR = std::tanh (highCut[1].process (lowCut[1].process (outR)) * feedback * 1.1) / 1.1;

        left += outL * mix;
        right += outR * mix;
    }

private:
    double sampleRate = 48000.0, feedback = 0.3, mix = 0.2, phase = 0.0;
    double feedbackL = 0.0, feedbackR = 0.0;
    std::array<DelayLine, 2> lines;
    std::array<Biquad, 2> lowCut, highCut;
    Smoothed time;
};
} // namespace septic
