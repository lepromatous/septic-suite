#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

// Small, allocation-free building blocks every effect in the suite uses.
// Filters run in double precision: at 4x oversampling a 30 Hz high-pass has
// poles within a hair of 1.0, where float state drifts and hums.
namespace septic
{
constexpr double pi = std::numbers::pi;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double gain) { return 20.0 * std::log10 (std::max (gain, 1.0e-12)); }

/// RBJ cookbook biquad, transposed direct form II.
class Biquad
{
public:
    void reset() { z1 = z2 = 0.0; }

    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void setLowPass (double fs, double f, double q = 0.7071) { design (Type::lowPass, fs, f, q, 0.0); }
    void setHighPass (double fs, double f, double q = 0.7071) { design (Type::highPass, fs, f, q, 0.0); }
    void setBandPass (double fs, double f, double q) { design (Type::bandPass, fs, f, q, 0.0); }
    void setPeak (double fs, double f, double q, double db) { design (Type::peak, fs, f, q, db); }
    void setLowShelf (double fs, double f, double db, double q = 0.7071) { design (Type::lowShelf, fs, f, q, db); }
    void setHighShelf (double fs, double f, double db, double q = 0.7071) { design (Type::highShelf, fs, f, q, db); }
    void setNotch (double fs, double f, double q) { design (Type::notch, fs, f, q, 0.0); }

    void setIdentity()
    {
        b0 = 1.0;
        b1 = b2 = a1 = a2 = 0.0;
    }

    /// Magnitude response at frequency f, for tests and tuning.
    double magnitudeAt (double fs, double f) const
    {
        const double w = 2.0 * pi * f / fs;
        const double cr = std::cos (w), ci = -std::sin (w);
        const double c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
        const double nr = b0 + b1 * cr + b2 * c2r, ni = b1 * ci + b2 * c2i;
        const double dr = 1.0 + a1 * cr + a2 * c2r, di = a1 * ci + a2 * c2i;
        return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
    }

private:
    enum class Type { lowPass, highPass, bandPass, peak, lowShelf, highShelf, notch };

    void design (Type type, double fs, double f, double q, double db)
    {
        f = std::clamp (f, 1.0, fs * 0.49);
        const double w0 = 2.0 * pi * f / fs;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (q, 0.01));
        const double A = std::pow (10.0, db / 40.0);
        double nb0 = 1, nb1 = 0, nb2 = 0, na0 = 1, na1 = 0, na2 = 0;

        switch (type)
        {
            case Type::lowPass:
                nb0 = (1 - cw) / 2; nb1 = 1 - cw; nb2 = (1 - cw) / 2;
                na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha;
                break;
            case Type::highPass:
                nb0 = (1 + cw) / 2; nb1 = -(1 + cw); nb2 = (1 + cw) / 2;
                na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha;
                break;
            case Type::bandPass:
                nb0 = alpha; nb1 = 0; nb2 = -alpha;
                na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha;
                break;
            case Type::peak:
                nb0 = 1 + alpha * A; nb1 = -2 * cw; nb2 = 1 - alpha * A;
                na0 = 1 + alpha / A; na1 = -2 * cw; na2 = 1 - alpha / A;
                break;
            case Type::notch:
                nb0 = 1; nb1 = -2 * cw; nb2 = 1;
                na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha;
                break;
            case Type::lowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                nb0 = A * ((A + 1) - (A - 1) * cw + s);
                nb1 = 2 * A * ((A - 1) - (A + 1) * cw);
                nb2 = A * ((A + 1) - (A - 1) * cw - s);
                na0 = (A + 1) + (A - 1) * cw + s;
                na1 = -2 * ((A - 1) + (A + 1) * cw);
                na2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case Type::highShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                nb0 = A * ((A + 1) + (A - 1) * cw + s);
                nb1 = -2 * A * ((A - 1) + (A + 1) * cw);
                nb2 = A * ((A + 1) + (A - 1) * cw - s);
                na0 = (A + 1) - (A - 1) * cw + s;
                na1 = 2 * ((A - 1) - (A + 1) * cw);
                na2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0;
        a1 = na1 / na0; a2 = na2 / na0;
    }

    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;
};

/// First-order filter, for coupling caps and miller roll-offs.
class OnePole
{
public:
    void reset() { state = 0.0; lastIn = 0.0; }

    void setLowPass (double fs, double f)
    {
        highPass = false;
        coeff = std::exp (-2.0 * pi * std::clamp (f, 1.0, fs * 0.49) / fs);
    }

    void setHighPass (double fs, double f)
    {
        highPass = true;
        coeff = std::exp (-2.0 * pi * std::clamp (f, 0.1, fs * 0.49) / fs);
    }

    double process (double x)
    {
        if (highPass)
        {
            // y[n] = c * (y[n-1] + x[n] - x[n-1])
            state = coeff * (state + x - lastIn);
            lastIn = x;
            return state;
        }
        state = x + coeff * (state - x);
        return state;
    }

private:
    double coeff = 0.0, state = 0.0, lastIn = 0.0;
    bool highPass = false;
};

/// Exponential smoothing toward a target, for click-free parameter moves.
class Smoothed
{
public:
    void prepare (double fs, double milliseconds)
    {
        coeff = std::exp (-1.0 / (std::max (milliseconds, 0.01) * 0.001 * fs));
    }

    void setTarget (double t) { target = t; }
    void snap (double t) { target = current = t; }
    double next() { current = target + coeff * (current - target); return current; }
    double value() const { return current; }

private:
    double coeff = 0.0, target = 0.0, current = 0.0;
};

/// Peak envelope with separate attack and release.
class Envelope
{
public:
    void prepare (double fs, double attackMs, double releaseMs)
    {
        sampleRate = fs;
        setTimes (attackMs, releaseMs);
    }

    void setTimes (double attackMs, double releaseMs)
    {
        attack = std::exp (-1.0 / (std::max (attackMs, 0.01) * 0.001 * sampleRate));
        release = std::exp (-1.0 / (std::max (releaseMs, 0.01) * 0.001 * sampleRate));
    }

    void reset() { level = 0.0; }

    double process (double x)
    {
        const double a = std::abs (x);
        const double c = a > level ? attack : release;
        level = a + c * (level - a);
        return level;
    }

    double value() const { return level; }

private:
    double sampleRate = 48000.0, attack = 0.0, release = 0.0, level = 0.0;
};

/// Soft limiter that only touches the last couple of dB before full scale.
inline double softLimit (double x)
{
    constexpr double knee = 0.89;
    const double a = std::abs (x);
    if (a <= knee)
        return x;
    const double over = (a - knee) / (1.0 - knee);
    return std::copysign (knee + (1.0 - knee) * std::tanh (over), x);
}

/// Fractional-delay ring buffer with cubic (Hermite) interpolation.
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4)
            size <<= 1;
        buffer.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;
        write = 0;
    }

    void reset() { std::fill (buffer.begin(), buffer.end(), 0.0f); }

    void push (float x)
    {
        buffer[static_cast<size_t> (write)] = x;
        write = (write + 1) & mask;
    }

    /// The sample `delay` samples ago (fractional), measured from the most
    /// recent push.
    float read (double delay) const
    {
        const double pos = static_cast<double> (write - 1) - delay;
        const int i = static_cast<int> (std::floor (pos));
        const float t = static_cast<float> (pos - i);
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    int capacity() const { return mask + 1; }

private:
    float at (int i) const { return buffer[static_cast<size_t> (i & mask)]; }

    std::vector<float> buffer;
    int mask = 0, write = 0;
};
} // namespace septic
