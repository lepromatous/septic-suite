#pragma once

#include "DSPCore.h"

#include <array>

// The vocal signal path of Septic Throat.
namespace septic
{
/// Granular pitch shifter: two read heads sweep a delay line at a rate set
/// by the pitch ratio, crossfaded with a raised cosine. On a voice an octave
/// down it smears the formants low too, which is exactly the "thing from the
/// pit" guttural it's here for.
class PitchShifter
{
public:
    void prepare (double fs, double windowMs = 46.0)
    {
        sampleRate = fs;
        window = windowMs * 0.001 * fs;
        line.prepare (static_cast<int> (window * 2.0 + 8.0));
        reset();
    }

    void reset()
    {
        line.reset();
        phase = 0.0;
    }

    void setSemitones (double semitones) { ratio = std::pow (2.0, semitones / 12.0); }

    double process (double x)
    {
        line.push (static_cast<float> (x));
        phase += (1.0 - ratio) / window;
        phase -= std::floor (phase);
        const double second = phase + 0.5 - std::floor (phase + 0.5);
        const double a = line.read (1.0 + phase * window);
        const double b = line.read (1.0 + second * window);
        const double ga = std::sin (pi * phase);
        const double gb = std::sin (pi * second);
        return a * ga * ga + b * gb * gb;
    }

private:
    DelayLine line;
    double sampleRate = 48000.0, window = 2000.0, phase = 0.0, ratio = 1.0;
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

/// Throat distortion: emphasises the 1-4 kHz rasp, clips it asymmetrically
/// like a shredded vocal fold, then rounds off the fizz. Runs at 2x.
class FryDistortion
{
public:
    void prepare (double fs)
    {
        sampleRate = fs;
        lowCut.setHighPass (fs, 160.0, 0.7);
        rasp.setPeak (fs, 2600.0, 0.8, 7.0);
        smooth.setLowPass (fs, 7500.0, 0.6);
        smooth2.setLowPass (fs, 9000.0, 0.6);
        reset();
    }

    void reset() { lowCut.reset(); rasp.reset(); smooth.reset(); smooth2.reset(); }

    void setAmount (double amount)
    {
        drive = dbToGain (6.0 + amount * 34.0);
        wet = std::min (1.0, amount * 1.6);
    }

    double process (double x)
    {
        if (wet <= 0.0)
            return x;
        const double u = rasp.process (lowCut.process (x)) * drive;
        const double clipped = std::tanh (u + 0.25) - std::tanh (0.25);
        const double y = smooth2.process (smooth.process (clipped)) * 0.35;
        return x * (1.0 - wet) + y * wet;
    }

private:
    double sampleRate = 96000.0, drive = 1.0, wet = 0.0;
    Biquad lowCut, rasp, smooth, smooth2;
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
