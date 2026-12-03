#include "dsp/FiveBandEq.h"
#include "dsp/StripSettings.h"
#include <algorithm>
#include <cmath>

namespace ts9
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr int subBlock = 32;
constexpr double smoothingSeconds = 0.02;
constexpr double activeFadeSeconds = 0.010;
constexpr double highPassFadeSeconds = 0.005;

inline double flush (double v) noexcept { return std::abs (v) < 1.0e-18 ? 0.0 : v; }
} // namespace

void FiveBandEq::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    smoothingCoefficient = 1.0 - std::exp (-(double) subBlock / (smoothingSeconds * sampleRate));
    activeStep = 1.0 / (activeFadeSeconds * sampleRate);
    highPassStep = 1.0 / (highPassFadeSeconds * sampleRate);

    // 2nd-order Butterworth high-pass: out = input - k x band-pass - low-pass.
    const double g = std::tan (pi * (double) ChannelStripSettings::eqHighPassHz / sampleRate);
    highPassK = std::sqrt (2.0);
    highPassCoefficients.a1 = 1.0 / (1.0 + g * (g + highPassK));
    highPassCoefficients.a2 = g * highPassCoefficients.a1;
    highPassCoefficients.a3 = g * highPassCoefficients.a2;

    snapToTarget = true;
    reset();
}

void FiveBandEq::reset() noexcept
{
    for (auto& band : bands)
    {
        band.running = false;
        band.state = {};
    }

    highPassState = {};
    highPassRunning = false;
    highPassMix = 0.0;
    activeMix = 0.0;
}

void FiveBandEq::setParameters (bool highPass, const std::array<float, numBands>& frequencyHz,
                                const std::array<float, numBands>& gainDb) noexcept
{
    highPassTarget = highPass;

    for (size_t i = 0; i < (size_t) numBands; ++i)
    {
        const float f = std::min (ChannelStripSettings::eqFreqMaxHz[i], std::max (ChannelStripSettings::eqFreqMinHz[i], frequencyHz[i]));
        const float g = std::min (ChannelStripSettings::eqGainMaxDb, std::max (ChannelStripSettings::eqGainMinDb, gainDb[i]));

        auto& band = bands[i];
        band.targetLogFrequency = std::log ((double) f);
        band.targetGainDb = (double) g;

        if (snapToTarget)
        {
            band.logFrequency = band.targetLogFrequency;
            band.gainDb = band.targetGainDb;
            updateBand ((int) i);
        }
    }

    snapToTarget = false;
}

void FiveBandEq::updateBand (int index) noexcept
{
    auto& band = bands[(size_t) index];
    const double f = std::min (std::exp (band.logFrequency), 0.45 * sampleRate);
    const double A = std::pow (10.0, band.gainDb / 40.0);
    const double q = (double) ChannelStripSettings::eqQ;
    double g = std::tan (pi * f / sampleRate);
    double k = 1.0 / q;
    auto& c = band.coefficients;

    if (index == 0)             // low shelf
    {
        g /= std::sqrt (A);
        c.m0 = 1.0;
        c.m1 = k * (A - 1.0);
        c.m2 = A * A - 1.0;
    }
    else if (index == numBands - 1)     // high shelf
    {
        g *= std::sqrt (A);
        c.m0 = A * A;
        c.m1 = k * (1.0 - A) * A;
        c.m2 = 1.0 - A * A;
    }
    else                        // bell
    {
        k = 1.0 / (q * A);
        c.m0 = 1.0;
        c.m1 = k * (A * A - 1.0);
        c.m2 = 0.0;
    }

    c.a1 = 1.0 / (1.0 + g * (g + k));
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
}

double FiveBandEq::tick (const Coefficients& c, FilterState& s, double v0) noexcept
{
    const double v3 = v0 - s.ic2;
    const double v1 = c.a1 * s.ic1 + c.a2 * v3;
    const double v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
    s.ic1 = flush (2.0 * v1 - s.ic1);
    s.ic2 = flush (2.0 * v2 - s.ic2);
    return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
}

void FiveBandEq::process (float* const* channels, int numChannels, int numSamples, bool active) noexcept
{
    if (! active && activeMix <= 0.0)
        return;

    const double activeTarget = active ? 1.0 : 0.0;
    const bool highPassNeeded = highPassTarget || highPassMix > 0.0;

    bool anyBand = false;
    for (const auto& band : bands)
        anyBand = anyBand || band.gainDb != 0.0 || band.targetGainDb != 0.0;

    if (! highPassNeeded && ! anyBand)      // flat: the signal is not touched
    {
        activeMix = activeTarget;
        highPassRunning = false;
        return;
    }

    const int nch = std::min (numChannels, maxChannels);

    if (highPassNeeded && ! highPassRunning)
    {
        highPassState = {};
        highPassRunning = true;
    }

    for (int start = 0; start < numSamples; start += subBlock)
    {
        const int len = std::min (subBlock, numSamples - start);

        // Smooth the frequencies and gains and refresh the coefficients (once per sub-block).
        for (int b = 0; b < numBands; ++b)
        {
            auto& band = bands[(size_t) b];

            if (band.gainDb != band.targetGainDb || band.logFrequency != band.targetLogFrequency)
            {
                band.gainDb += (band.targetGainDb - band.gainDb) * smoothingCoefficient;
                band.logFrequency += (band.targetLogFrequency - band.logFrequency) * smoothingCoefficient;

                if (std::abs (band.targetGainDb - band.gainDb) < 1.0e-3)           band.gainDb = band.targetGainDb;
                if (std::abs (band.targetLogFrequency - band.logFrequency) < 1.0e-5) band.logFrequency = band.targetLogFrequency;

                updateBand (b);
            }

            const bool bandRuns = band.gainDb != 0.0 || band.targetGainDb != 0.0;

            if (bandRuns && ! band.running)
                band.state = {};

            band.running = bandRuns;
        }

        for (int i = 0; i < len; ++i)
        {
            activeMix += std::max (-activeStep, std::min (activeStep, activeTarget - activeMix));
            highPassMix += std::max (-highPassStep, std::min (highPassStep, (highPassTarget ? 1.0 : 0.0) - highPassMix));

            for (int c = 0; c < nch; ++c)
            {
                float& sample = channels[c][start + i];
                const double x = (double) sample;
                double y = x;

                if (highPassMix > 0.0)
                {
                    auto& s = highPassState[(size_t) c];
                    const auto& k = highPassCoefficients;
                    const double v3 = x - s.ic2;
                    const double v1 = k.a1 * s.ic1 + k.a2 * v3;
                    const double v2 = s.ic2 + k.a2 * s.ic1 + k.a3 * v3;
                    s.ic1 = flush (2.0 * v1 - s.ic1);
                    s.ic2 = flush (2.0 * v2 - s.ic2);
                    const double filtered = x - highPassK * v1 - v2;
                    y = x + (filtered - x) * highPassMix;
                }

                for (auto& band : bands)
                    if (band.running)
                        y = tick (band.coefficients, band.state[(size_t) c], y);

                sample = (float) (x + (y - x) * activeMix);
            }
        }
    }

    if (! highPassTarget && highPassMix <= 0.0)
        highPassRunning = false;
}
} // namespace ts9
