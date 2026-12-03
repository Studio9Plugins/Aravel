#include "dsp/GateExpander.h"
#include "dsp/StripSettings.h"
#include <algorithm>
#include <cmath>

namespace ts9
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr double ratios[GateExpander::numRatios] = { 1.5, 2.0, 4.0 };
constexpr double detectorHighPassHz = 120.0;
constexpr double releaseSeconds = 0.05;
constexpr double openSeconds = 0.00025;
constexpr double closeSeconds = 0.015;
constexpr double maxReductionDb = 80.0;
constexpr double dbToNeper = 0.11512925464970229;     // ln (10) / 20

inline double flush (double v) noexcept { return std::abs (v) < 1.0e-18 ? 0.0 : v; }
} // namespace

double GateExpander::ratioValue (int ratioIndex) noexcept
{
    return ratios[std::min (numRatios - 1, std::max (0, ratioIndex))];
}

double GateExpander::getGainDb() const noexcept
{
    return gain >= 1.0 ? 0.0 : 20.0 * std::log10 (std::max (gain, 1.0e-6));
}

void GateExpander::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    releaseDecay = std::exp (-1.0 / (releaseSeconds * sampleRate));
    openCoefficient = 1.0 - std::exp (-1.0 / (openSeconds * sampleRate));
    closeCoefficient = 1.0 - std::exp (-1.0 / (closeSeconds * sampleRate));

    // 2nd-order Butterworth high-pass for the detector.
    const double w0 = 2.0 * pi * detectorHighPassHz / sampleRate;
    const double alpha = std::sin (w0) / (2.0 * std::sqrt (0.5));
    const double cosw = std::cos (w0);
    const double a0 = 1.0 + alpha;

    hb0 = ((1.0 + cosw) * 0.5) / a0;
    hb1 = (-(1.0 + cosw)) / a0;
    hb2 = hb0;
    ha1 = (-2.0 * cosw) / a0;
    ha2 = (1.0 - alpha) / a0;

    reset();
}

void GateExpander::reset() noexcept
{
    envelope = 1.0;
    gain = 1.0;

    for (auto& s : highPass)
        s = HighPassState();
}

void GateExpander::setParameters (float newThresholdDb, int ratioIndex, bool detectorHighPass) noexcept
{
    thresholdDb = (double) std::min (ChannelStripSettings::gateThresholdMaxDb,
                                     std::max (ChannelStripSettings::gateThresholdMinDb, newThresholdDb));
    thresholdLinear = std::pow (10.0, thresholdDb / 20.0);
    expansion = ratioValue (ratioIndex) - 1.0;

    if (detectorHighPass != highPassOn)
    {
        highPassOn = detectorHighPass;

        for (auto& s : highPass)
            s = HighPassState();
    }
}

void GateExpander::process (float* const* channels, int numChannels, int numSamples, bool active) noexcept
{
    if (! active && gain >= 1.0)
        return;

    const int nch = std::min (numChannels, maxChannels);

    for (int i = 0; i < numSamples; ++i)
    {
        double target = 1.0;

        if (active)
        {
            double level = 0.0;

            for (int c = 0; c < nch; ++c)
            {
                double x = (double) channels[c][i];

                if (highPassOn)
                {
                    auto& s = highPass[(size_t) c];
                    const double y = hb0 * x + s.z1;
                    s.z1 = flush (hb1 * x - ha1 * y + s.z2);
                    s.z2 = flush (hb2 * x - ha2 * y);
                    x = y;
                }

                level = std::max (level, std::abs (x));
            }

            if (! (level < 1.0e6))      // NaN or infinity must not stay in the envelope
                level = 0.0;

            envelope = std::max (level, envelope * releaseDecay);
            envelope = flush (envelope);

            if (envelope < thresholdLinear)
            {
                const double levelDb = 20.0 * std::log10 (std::max (envelope, 1.0e-9));
                const double reductionDb = std::min (maxReductionDb, expansion * (thresholdDb - levelDb));
                target = std::exp (-reductionDb * dbToNeper);
            }
        }

        gain += (target - gain) * (target > gain ? openCoefficient : closeCoefficient);

        if (target >= 1.0 && gain > 0.99999)
            gain = 1.0;

        if (gain != 1.0)
            for (int c = 0; c < nch; ++c)
                channels[c][i] = (float) ((double) channels[c][i] * gain);
    }
}
} // namespace ts9
