#pragma once

#include "DSPCore.h"

#include <array>

// The vocal signal path of Septic Throat.
namespace septic
{
/// Time-domain pitch shifter in the WSOLA family. One read head sweeps a
/// delay line at the pitch ratio; when it runs out of room it jumps back
/// by about one grain, but to the offset (within a pitch period or so)
/// whose waveform best matches what it is playing now, and crossfades
/// there. Splicing in phase is what keeps a shifted voice from warbling
/// and flanging the way a plain two-head granular shifter does.
class PitchShifter
{
public:
    void prepare (double fs, double /*unused*/ = 0.0)
    {
        sampleRate = fs;
        compare = static_cast<int> (0.010 * fs);
        search = static_cast<int> (0.013 * fs);
        fadeLength = static_cast<int> (0.014 * fs);
        minDelay = compare + search + 4.0;
        maxDelay = minDelay + 0.045 * fs;
        jump = 0.030 * fs;
        line.prepare (static_cast<int> (maxDelay + jump + search + 8));
        reset();
    }

    void reset()
    {
        line.reset();
        delay = (minDelay + maxDelay) * 0.5;
        nextDelay = delay;
        fade = -1;
    }

    void setSemitones (double semitones) { ratio = std::pow (2.0, semitones / 12.0); }

    double process (double x)
    {
        line.push (static_cast<float> (x));
        const double drift = 1.0 - ratio;
        delay += drift;

        double y = line.read (delay);
        if (fade >= 0)
        {
            nextDelay += drift;
            const double t = static_cast<double> (fade) / fadeLength;
            const double w = 0.5 - 0.5 * std::cos (pi * t);
            y = y * (1.0 - w) + line.read (nextDelay) * w;
            if (++fade >= fadeLength)
            {
                delay = nextDelay;
                fade = -1;
            }
        }
        else if (delay > maxDelay || delay < minDelay)
        {
            startSplice (delay > maxDelay ? delay - jump : delay + jump, drift);
        }
        return y;
    }

private:
    /// Picks the splice point near `target` whose next few milliseconds
    /// correlate best with the current head's.
    void startSplice (double target, double drift)
    {
        // The current head will read about these samples next.
        const double fadeTravel = drift * fadeLength;
        double best = -1.0e30;
        double bestDelay = target;
        for (int offset = -search; offset <= search; offset += 2)
        {
            const double candidate = target + offset;
            if (candidate - compare < 2.0 || candidate + fadeTravel > maxDelay + jump)
                continue;
            double dot = 0.0, energy = 1.0e-9;
            for (int n = 0; n < compare; n += 2)
            {
                const double a = line.read (delay - n);
                const double b = line.read (candidate - n);
                dot += a * b;
                energy += b * b;
            }
            const double score = dot / std::sqrt (energy);
            if (score > best)
            {
                best = score;
                bestDelay = candidate;
            }
        }
        nextDelay = bestDelay;
        fade = 0;
    }

    DelayLine line;
    double sampleRate = 48000.0, ratio = 1.0;
    double delay = 0.0, nextDelay = 0.0, minDelay = 0.0, maxDelay = 0.0, jump = 0.0;
    int compare = 480, search = 600, fadeLength = 600, fade = -1;
};

/// Feed-forward compressor with a smooth knee. One knob: more crush means
/// a lower threshold, a higher ratio and matching make-up gain.
class Compressor
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        detector.prepare (fs, 2.0, 90.0);
        gainSmooth.prepare (fs, 2.0);
        gainSmooth.snap (1.0);
    }

    void reset() { detector.reset(); gainSmooth.snap (1.0); }

    void setAmount (double amount)
    {
        threshold = -6.0 - 30.0 * amount;
        ratio = 2.0 + 10.0 * amount;
        makeUp = dbToGain (-threshold * (1.0 - 1.0 / ratio) * 0.55);
    }

    double process (double x)
    {
        const double level = gainToDb (detector.process (x));
        const double knee = 6.0;
        double over = level - threshold;
        double reduction = 0.0;
        if (over > knee / 2)
            reduction = over * (1.0 - 1.0 / ratio);
        else if (over > -knee / 2)
            reduction = (1.0 - 1.0 / ratio) * (over + knee / 2) * (over + knee / 2) / (2.0 * knee);
        gainSmooth.setTarget (dbToGain (-reduction));
        return x * gainSmooth.next() * makeUp;
    }

private:
    double sampleRate = 48000.0, threshold = -18.0, ratio = 4.0, makeUp = 1.0;
    Envelope detector;
    Smoothed gainSmooth;
};

/// Split-band de-esser: listens around 6.5 kHz and turns down only the top
/// band when sibilance spikes.
class DeEsser
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        keyFilter.setBandPass (fs, 6500.0, 1.2);
        split.setHighPass (fs, 4500.0, 0.7071);
        detector.prepare (fs, 0.5, 60.0);
        gainSmooth.prepare (fs, 1.0);
        gainSmooth.snap (1.0);
    }

    void reset() { keyFilter.reset(); split.reset(); detector.reset(); gainSmooth.snap (1.0); }

    void setAmount (double amount)
    {
        enabled = amount > 0.001;
        threshold = dbToGain (-12.0 - 30.0 * amount);
    }

    double process (double x)
    {
        if (! enabled)
            return x;
        const double level = detector.process (keyFilter.process (x));
        const double target = level > threshold ? std::pow (threshold / level, 0.75) : 1.0;
        gainSmooth.setTarget (target);
        const double high = split.process (x);
        return (x - high) + high * gainSmooth.next();
    }

private:
    double sampleRate = 48000.0, threshold = 0.1;
    bool enabled = true;
    Biquad keyFilter, split;
    Envelope detector;
    Smoothed gainSmooth;
};

/// Throat distortion: two soft, asymmetric clipping stages like a
/// shredded vocal fold. The first is fed a mid-pushed signal so the rasp
/// lives at 1-3 kHz; the second, after a roll-off, adds density without
/// fizz. The output is de-emphasised above 4 kHz and given back some chest.
/// Runs at 2x.
class FryDistortion
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        lowCut.setHighPass (fs, 140.0, 0.7);
        rasp.setPeak (fs, 1700.0, 0.8, 6.0);
        between.setLowPass (fs, 9000.0, 0.6);
        chest.setPeak (fs, 800.0, 0.9, 2.5);
        deFizz.setHighShelf (fs, 4200.0, -6.0, 0.6);
        smooth.setLowPass (fs, 9500.0, 0.6);
        reset();
    }

    void reset()
    {
        for (auto* f : { &lowCut, &rasp, &between, &chest, &deFizz, &smooth })
            f->reset();
    }

    void setAmount (double amount)
    {
        drive = dbToGain (4.0 + amount * 30.0);
        wet = std::min (1.0, amount * 1.6);
        // Hold the level roughly steady as drive goes up.
        makeUp = 0.55 / (1.0 + 0.75 * amount);
    }

    double process (double x)
    {
        if (wet <= 0.0)
            return x;
        double u = rasp.process (lowCut.process (x)) * drive;
        u = std::tanh (u + 0.2) - std::tanh (0.2);
        u = between.process (u) * 2.5;
        u = u / (1.0 + std::abs (u)) + 0.08 * u * u / (1.0 + u * u);
        const double y = smooth.process (deFizz.process (chest.process (u))) * makeUp;
        return x * (1.0 - wet) + y * wet;
    }

private:
    double sampleRate = 96000.0, drive = 1.0, wet = 0.0, makeUp = 1.0;
    Biquad lowCut, rasp, between, chest, deFizz, smooth;
};

/// Sample-rate and bit-depth reduction, for blown-out crust and
/// megaphone-through-a-dead-PA tones.
class Crusher
{
public:
    void setAmount (double amount)
    {
        active = amount > 0.001;
        holdLength = 1.0 + amount * amount * 14.0;
        levels = std::pow (2.0, 16.0 - amount * 12.0);
        wet = std::min (1.0, amount * 1.5);
    }

    void reset() { counter = 0.0; held = 0.0; }

    double process (double x)
    {
        if (! active)
            return x;
        counter += 1.0;
        if (counter >= holdLength)
        {
            counter -= holdLength;
            held = std::round (x * levels) / levels;
        }
        return x * (1.0 - wet) + held * wet;
    }

private:
    bool active = false;
    double holdLength = 1.0, levels = 65536.0, wet = 0.0, counter = 0.0, held = 0.0;
};

/// Two slowly modulated, slightly detuned copies spread hard left and
/// right: the double-tracked wall of a doom vocal.
class Doubler
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        for (auto& line : lines)
            line.prepare (static_cast<int> (0.06 * fs));
        reset();
    }

    void reset()
    {
        for (auto& line : lines) line.reset();
        phaseL = 0.0;
        phaseR = 0.37;
    }

    void process (double in, double amount, double& left, double& right)
    {
        phaseL += 0.61 / sampleRate;
        phaseR += 0.47 / sampleRate;
        phaseL -= std::floor (phaseL);
        phaseR -= std::floor (phaseR);
        lines[0].push (static_cast<float> (in));
        lines[1].push (static_cast<float> (in));
        const double dl = (0.017 + 0.0013 * std::sin (2 * pi * phaseL)) * sampleRate;
        const double dr = (0.026 + 0.0016 * std::sin (2 * pi * phaseR)) * sampleRate;
        left += lines[0].read (dl) * amount * 0.8;
        right += lines[1].read (dr) * amount * 0.8;
    }

private:
    double sampleRate = 48000.0, phaseL = 0.0, phaseR = 0.0;
    std::array<DelayLine, 2> lines;
};
} // namespace septic
