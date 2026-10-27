#pragma once

#include "DSPCore.h"

#include <array>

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
                tone.setLowPass (sampleRate, 1400.0 * std::pow (5.0, t), 0.6);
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

/// A high-gain amplifier: cascaded triode stages, a tone stack, and a
/// push-pull power amp with sag, presence and depth. Three channels voice
/// the same structure very differently.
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
        sagEnv.prepare (fs, 4.0, 160.0);
        dcBlock.setHighPass (fs, 8.0);
        configured = false;
        reset();
    }

    void reset()
    {
        for (auto& s : stages)
        {
            s.coupling.reset(); s.miller.reset(); s.biasEnv.reset();
        }
        shapeLow.reset(); shapePeak.reset(); shapeLowPass.reset();
        toneBass.reset(); toneMid.reset(); toneTreble.reset();
        depthFilter.reset(); presenceFilter.reset();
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
        inputGain = dbToGain (-8.0 + settings.gain * 4.4);
        toneBass.setLowShelf (sampleRate, 110.0, (settings.bass - 5.0) * 2.4);
        toneMid.setPeak (sampleRate, v.toneMidHz, 0.7, (settings.mid - 5.0) * 2.4);
        toneTreble.setHighShelf (sampleRate, 2400.0, (settings.treble - 5.0) * 2.4);
        depthFilter.setPeak (sampleRate, v.depthHz, 0.8, (settings.depth - 3.0) * 1.2);
        presenceFilter.setHighShelf (sampleRate, v.presenceHz, (settings.presence - 4.0) * 1.7);
        powerGain = v.powerDrive * dbToGain ((settings.master - 5.0) * 2.4);
        sagAmount = v.sagScale * settings.sag / 10.0 * 2.0;
    }

    double process (double x)
    {
        const auto& v = voicing();
        double y = x * inputGain;

        for (int i = 0; i < v.stageCount; ++i)
        {
            auto& stage = stages[static_cast<size_t> (i)];
            const auto& spec = v.stages[static_cast<size_t> (i)];
            double u = stage.coupling.process (y) * spec.gain;

            // Grid current charges the coupling cap and drags the bias
            // negative while you hold a note: the source of the bloom (and
            // in Sludge the farty blocking) high-gain amps have.
            const double drift = stage.biasEnv.process (std::max (0.0, u));
            const double bias = -spec.biasShift * drift;
            y = triode (u + bias, spec.positiveLimit, spec.negativeLimit)
              - triode (bias, spec.positiveLimit, spec.negativeLimit);
            y = -stage.miller.process (y);

            if (i == 1)
                y = shapeLowPass.process (shapePeak.process (shapeLow.process (y)));
        }

        // Tone stack.
        y = toneTreble.process (toneMid.process (toneBass.process (y)));

        // Power amp: depth and presence act inside the feedback loop, so
        // they shape what clips; sag pulls the drive down as it works hard.
        double u = presenceFilter.process (depthFilter.process (y)) * powerGain;
        u /= 1.0 + sagAmount * sagEnv.process (lastOut);
        lastOut = std::tanh (u + 0.04) - std::tanh (0.04);
        return dcBlock.process (lastOut) * v.outputTrim;
    }

private:
    struct StageSpec
    {
        double couplingHz, gain, millerHz, positiveLimit, negativeLimit, biasShift;
    };

    struct Voicing
    {
        int stageCount;
        std::array<StageSpec, 5> stages;
        double shapeLowHz, shapeLowDb, shapePeakHz, shapePeakDb, shapePeakQ, shapeLowPassHz;
        double toneMidHz, powerDrive, sagScale, presenceHz, depthHz, outputTrim;
    };

    // Triode transfer: grid conduction clips the positive swing early and
    // hard; the negative swing runs on toward cutoff with more headroom.
    static double triode (double u, double positive, double negative)
    {
        return u >= 0.0 ? positive * std::tanh (u / positive) : negative * std::tanh (u / negative);
    }

    const Voicing& voicing() const
    {
        static const Voicing sludge {
            4,
            {{ { 18.0, 5.0, 9500.0, 0.6, 1.9, 0.45 },
               { 25.0, 7.0, 8000.0, 0.7, 1.7, 0.55 },
               { 30.0, 6.0, 7000.0, 0.8, 1.5, 0.45 },
               { 30.0, 3.0, 6500.0, 0.9, 1.3, 0.30 },
               { 30.0, 1.0, 9000.0, 1.0, 1.0, 0.00 } }},
            160.0, 3.0, 460.0, 5.0, 0.7, 6800.0,
            500.0, 2.6, 1.0, 3000.0, 72.0, 0.55 };

        static const Voicing death {
            5,
            {{ { 45.0, 4.0, 12000.0, 0.8, 1.6, 0.10 },
               { 110.0, 6.0, 9000.0, 0.9, 1.5, 0.15 },
               { 60.0, 6.0, 7000.0, 0.9, 1.4, 0.15 },
               { 40.0, 4.0, 6000.0, 1.0, 1.3, 0.10 },
               { 30.0, 2.5, 6500.0, 1.0, 1.2, 0.05 } }},
            220.0, -6.0, 800.0, 4.0, 0.8, 9000.0,
            750.0, 1.6, 0.35, 3600.0, 88.0, 0.6 };

        static const Voicing crust {
            3,
            {{ { 60.0, 6.0, 14000.0, 1.0, 1.2, 0.10 },
               { 90.0, 8.0, 10000.0, 0.7, 0.9, 0.20 },
               { 50.0, 6.0, 8000.0, 0.8, 1.0, 0.25 },
               { 30.0, 1.0, 9000.0, 1.0, 1.0, 0.00 },
               { 30.0, 1.0, 9000.0, 1.0, 1.0, 0.00 } }},
            150.0, -3.0, 1100.0, 6.0, 0.9, 10000.0,
            1000.0, 2.0, 0.6, 3000.0, 95.0, 0.6 };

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
            stages[i].coupling.setHighPass (sampleRate, v.stages[i].couplingHz);
            stages[i].miller.setLowPass (sampleRate, v.stages[i].millerHz);
            stages[i].biasEnv.prepare (sampleRate, 2.0, 45.0);
        }
        shapeLow.setLowShelf (sampleRate, v.shapeLowHz, v.shapeLowDb);
        shapePeak.setPeak (sampleRate, v.shapePeakHz, v.shapePeakQ, v.shapePeakDb);
        shapeLowPass.setLowPass (sampleRate, v.shapeLowPassHz, 0.6);
    }

    struct Stage
    {
        OnePole coupling, miller;
        Envelope biasEnv;
    };

    double sampleRate = 192000.0, inputGain = 1.0, powerGain = 1.0, sagAmount = 0.0, lastOut = 0.0;
    bool configured = false;
    Settings settings;
    std::array<Stage, 5> stages;
    Biquad shapeLow, shapePeak, shapeLowPass, toneBass, toneMid, toneTreble, depthFilter, presenceFilter;
    Envelope sagEnv;
    OnePole dcBlock;
};

// ---------------------------------------------------------------- cab

/// Built-in speaker cabinets, each a cascade of filters fitted to the shape
/// of a close-miked cab: the low resonance, the cone's upper-mid peaks and
/// notches, and the steep fall above 5 kHz that turns fizz into roar.
class CabSim
{
public:
    enum class Model { cesspool = 0, bog, gutter, tar };

    void prepare (double fs)
    {
        sampleRate = fs;
        configure();
    }

    void reset()
    {
        for (auto& f : filters) f.reset();
        mic.reset(); lowCut.reset(); highCut.reset(); highCut2.reset();
    }

    void setParameters (Model newModel, double micPosition, double lowCutHz, double highCutHz)
    {
        if (newModel != model || ! configured)
        {
            model = newModel;
            configure();
        }
        mic.setHighShelf (sampleRate, 2200.0, micPosition * 6.0, 0.6);
        lowCut.setHighPass (sampleRate, lowCutHz, 0.65);
        highCut.setLowPass (sampleRate, highCutHz, 0.6);
        highCut2.setLowPass (sampleRate, highCutHz * 1.2, 0.6);
    }

    double process (double x)
    {
        double y = x;
        for (int i = 0; i < count; ++i)
            y = filters[static_cast<size_t> (i)].process (y);
        y = mic.process (y);
        return highCut2.process (highCut.process (lowCut.process (y))) * trim;
    }

    double magnitudeAt (double f) const
    {
        double m = trim;
        for (int i = 0; i < count; ++i)
            m *= filters[static_cast<size_t> (i)].magnitudeAt (sampleRate, f);
        return m;
    }

private:
    struct Spec
    {
        enum Kind { hp, lp, peak, notch } kind;
        double f, q, db;
    };

    void configure()
    {
        static const std::vector<Spec> cesspool {
            { Spec::hp, 82.0, 1.0, 0 }, { Spec::peak, 115.0, 1.3, 3.0 }, { Spec::peak, 470.0, 1.0, -3.5 },
            { Spec::peak, 1500.0, 2.5, 2.0 }, { Spec::peak, 2650.0, 1.6, 4.5 }, { Spec::peak, 4200.0, 3.0, 2.5 },
            { Spec::peak, 5600.0, 4.0, -7.0 }, { Spec::lp, 5300.0, 0.75, 0 }, { Spec::lp, 6200.0, 0.6, 0 } };
        static const std::vector<Spec> bog {
            { Spec::hp, 82.0, 1.0, 0 }, { Spec::peak, 100.0, 1.2, 2.5 }, { Spec::peak, 380.0, 1.2, -2.0 },
            { Spec::peak, 1400.0, 1.0, 3.5 }, { Spec::peak, 2800.0, 2.0, 2.0 }, { Spec::peak, 3900.0, 4.0, -5.0 },
            { Spec::lp, 4300.0, 0.7, 0 }, { Spec::lp, 5200.0, 0.6, 0 } };
        static const std::vector<Spec> gutter {
            { Spec::hp, 95.0, 0.8, 0 }, { Spec::peak, 125.0, 1.4, 2.0 }, { Spec::peak, 820.0, 1.4, 4.0 },
            { Spec::peak, 2200.0, 1.8, 3.0 }, { Spec::peak, 4700.0, 3.5, -6.0 }, { Spec::lp, 5800.0, 0.7, 0 },
            { Spec::lp, 7000.0, 0.6, 0 } };
        static const std::vector<Spec> tar {
            { Spec::hp, 55.0, 1.2, 0 }, { Spec::peak, 78.0, 1.0, 3.0 }, { Spec::peak, 680.0, 1.0, -4.0 },
            { Spec::peak, 1800.0, 1.6, 3.0 }, { Spec::peak, 3000.0, 3.0, -3.0 }, { Spec::lp, 4000.0, 0.7, 0 },
            { Spec::lp, 4900.0, 0.6, 0 } };

        const std::vector<Spec>* specs = &cesspool;
        double makeUp = 0.0;
        switch (model)
        {
            case Model::cesspool: specs = &cesspool; makeUp = -1.0; break;
            case Model::bog: specs = &bog; makeUp = 0.0; break;
            case Model::gutter: specs = &gutter; makeUp = -1.5; break;
            case Model::tar: specs = &tar; makeUp = -1.0; break;
        }
        count = static_cast<int> (std::min (specs->size(), filters.size()));
        for (int i = 0; i < count; ++i)
        {
            const auto& s = (*specs)[static_cast<size_t> (i)];
            auto& f = filters[static_cast<size_t> (i)];
            switch (s.kind)
            {
                case Spec::hp: f.setHighPass (sampleRate, s.f, s.q); break;
                case Spec::lp: f.setLowPass (sampleRate, s.f, s.q); break;
                case Spec::peak: f.setPeak (sampleRate, s.f, s.q, s.db); break;
                case Spec::notch: f.setNotch (sampleRate, s.f, s.q); break;
            }
        }
        trim = dbToGain (makeUp);
        configured = true;
    }

    double sampleRate = 48000.0, trim = 1.0;
    Model model = Model::cesspool;
    bool configured = false;
    int count = 0;
    std::array<Biquad, 10> filters;
    Biquad mic, lowCut, highCut, highCut2;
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
