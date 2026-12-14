#include "dsp/TapeSaturation.h"
#include "dsp/StripSettings.h"
#include <algorithm>
#include <cmath>

namespace ts9
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr double ln2 = 0.69314718055994530942;

constexpr double bias = 0.2;                         // waveshaper asymmetry (even harmonics)
constexpr double headBumpHz = 70.0;
constexpr double headBumpDb = 1.5;
constexpr double headBumpQ = 0.7;
constexpr double dcBlockHz = 8.0;
constexpr double toneMinHz = 4000.0;
constexpr double toneMaxHz = 20000.0;
constexpr double toneOpenAbove = 0.995;              // tone at or above this: the low-pass is bypassed (coefficient 1)
constexpr double smoothingSeconds = 0.02;
constexpr double adaaThreshold = 1.0e-6;             // below this input step the antiderivative quotient is unstable

const double biasTanh = std::tanh (bias);
const double biasLogCosh = std::log (std::cosh (bias));
const double smallSignalSlope = 1.0 - biasTanh * biasTanh;   // f'(0)

/** log (cosh (v)) without overflow. */
inline double logCosh (double v) noexcept
{
    const double a = std::abs (v);
    return a + std::log1p (std::exp (-2.0 * a)) - ln2;
}

inline double shape (double u) noexcept          { return std::tanh (u + bias) - biasTanh; }
/** Antiderivative of shape(), chosen so that it is 0 at u = 0 (the ADAA state starts at 0). */
inline double antiderivative (double u) noexcept { return logCosh (u + bias) - biasLogCosh - biasTanh * u; }

inline double flush (double v) noexcept          { return std::abs (v) < 1.0e-18 ? 0.0 : v; }

// Low-level fast path. Below `lowLevel` (the driven signal, |u|) the waveshaper and its antiderivative are a 4th-order
// Taylor series around 0 (error below 1e-9 up to 0.02), which is much cheaper than exp / log1p / tanh. Quiet material and
// the noise floor of an idle input (monitoring runs the strip on every track) stay on this path.
constexpr double lowLevel = 0.02;
const double taylor1 = 1.0 - biasTanh * biasTanh;
const double taylor2 = -biasTanh * taylor1;
const double taylor3 = -taylor1 * (1.0 - 3.0 * biasTanh * biasTanh) / 3.0;
const double taylor4 = biasTanh * taylor1 * (2.0 - 3.0 * biasTanh * biasTanh) / 3.0;

inline double shapeLow (double u) noexcept          { return u * (taylor1 + u * (taylor2 + u * (taylor3 + u * taylor4))); }
inline double antiderivativeLow (double u) noexcept { return u * u * (taylor1 / 2.0 + u * (taylor2 / 3.0 + u * (taylor3 / 4.0 + u * taylor4 / 5.0))); }

double toneCoefficient (float tone, double sampleRate) noexcept
{
    if (tone >= toneOpenAbove)
        return 1.0;

    const double hz = std::min (TapeSaturation::toneToFrequency (tone), sampleRate * 0.45);
    return 1.0 - std::exp (-2.0 * pi * hz / sampleRate);
}
} // namespace

double TapeSaturation::toneToFrequency (float tone) noexcept
{
    const double t = std::min (1.0, std::max (0.0, (double) tone));
    return toneMinHz * std::pow (toneMaxHz / toneMinHz, t);
}

void TapeSaturation::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    smoothing = 1.0 - std::exp (-1.0 / (smoothingSeconds * sampleRate));
    dcCoefficient = 1.0 - 2.0 * pi * dcBlockHz / sampleRate;

    // RBJ peaking filter.
    const double A = std::pow (10.0, headBumpDb / 40.0);
    const double w0 = 2.0 * pi * headBumpHz / sampleRate;
    const double alpha = std::sin (w0) / (2.0 * headBumpQ);
    const double cosw = std::cos (w0);
    const double a0 = 1.0 + alpha / A;

    b0 = (1.0 + alpha * A) / a0;
    b1 = (-2.0 * cosw) / a0;
    b2 = (1.0 - alpha * A) / a0;
    a1 = (-2.0 * cosw) / a0;
    a2 = (1.0 - alpha / A) / a0;

    reset();
}

void TapeSaturation::reset() noexcept
{
    for (auto& s : state)
        s = ChannelState();

    snapToTarget = true;
}

void TapeSaturation::setParameters (float driveDb, float tone) noexcept
{
    const float d = std::min (ChannelStripSettings::tapeDriveMaxDb, std::max (ChannelStripSettings::tapeDriveMinDb, driveDb));
    const float t = std::min (1.0f, std::max (0.0f, tone));

    targetGain = std::pow (10.0, (double) d / 20.0);
    targetToneCoef = toneCoefficient (t, sampleRate);

    if (snapToTarget)
    {
        currentGain = targetGain;
        currentToneCoef = targetToneCoef;
        snapToTarget = false;
    }
}

void TapeSaturation::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    const int nch = std::min (numChannels, maxChannels);

    double scaleGain = currentGain;
    double outputScale = 1.0 / (scaleGain * smallSignalSlope);

    for (int i = 0; i < numSamples; ++i)
    {
        // Smoothed parameters, shared by the channels.
        currentGain += (targetGain - currentGain) * smoothing;
        currentToneCoef += (targetToneCoef - currentToneCoef) * smoothing;

        if (std::abs (targetGain - currentGain) < 1.0e-7)       currentGain = targetGain;
        if (std::abs (targetToneCoef - currentToneCoef) < 1.0e-7) currentToneCoef = targetToneCoef;

        if (currentGain != scaleGain)    // the division only when the drive is moving
        {
            scaleGain = currentGain;
            outputScale = 1.0 / (scaleGain * smallSignalSlope);
        }

        for (int c = 0; c < nch; ++c)
        {
            auto& s = state[(size_t) c];

            // 1. drive and the anti-aliased waveshaper
            double u = currentGain * (double) channels[c][i];

            if (! (std::abs (u) < 1.0e6))   // NaN or infinity must not poison the filter memory
                u = 0.0;

            const double du = u - s.uPrev;
            double F, shaped;

            if (std::abs (u) < lowLevel && std::abs (s.uPrev) < lowLevel)    // quiet: the cheap series
            {
                F = antiderivativeLow (u);
                shaped = std::abs (du) > adaaThreshold ? (F - s.FPrev) / du : shapeLow (0.5 * (u + s.uPrev));
            }
            else
            {
                F = antiderivative (u);
                shaped = std::abs (du) > adaaThreshold ? (F - s.FPrev) / du : shape (0.5 * (u + s.uPrev));
            }

            s.uPrev = u;
            s.FPrev = F;

            double y = shaped * outputScale;

            // 2. DC blocker
            const double dc = y - s.dcX + dcCoefficient * s.dcY;
            s.dcX = y;
            s.dcY = flush (dc);
            y = s.dcY;

            // 3. head bump
            const double bumped = b0 * y + s.bz1;
            s.bz1 = flush (b1 * y - a1 * bumped + s.bz2);
            s.bz2 = flush (b2 * y - a2 * bumped);
            y = bumped;

            // 4. tone
            s.lp = flush (s.lp + currentToneCoef * (y - s.lp));
            y = s.lp;

            channels[c][i] = (float) y;
        }
    }
}
} // namespace ts9
