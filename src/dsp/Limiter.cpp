#include "dsp/Limiter.h"
#include "dsp/StripSettings.h"
#include <algorithm>
#include <cmath>

namespace ts9
{
namespace
{
constexpr double releaseSeconds = 0.06;
} // namespace

double Limiter::ceilingDb (int ceilingIndex) noexcept
{
    return (double) ChannelStripSettings::limiterCeilingDb[(size_t) std::min (numCeilings - 1, std::max (0, ceilingIndex))];
}

void Limiter::prepare (double sampleRate) noexcept
{
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    releaseCoefficient = 1.0 - std::exp (-1.0 / (releaseSeconds * sr));
    reset();
}

void Limiter::reset() noexcept
{
    gain = 1.0;
}

void Limiter::setCeiling (int ceilingIndex) noexcept
{
    ceilingLinear = std::pow (10.0, ceilingDb (ceilingIndex) / 20.0);
}

double Limiter::getGainDb() const noexcept
{
    return gain >= 1.0 ? 0.0 : 20.0 * std::log10 (std::max (gain, 1.0e-6));
}

void Limiter::process (float* const* channels, int numChannels, int numSamples, bool active) noexcept
{
    if (! active && gain >= 1.0)
        return;

    const int nch = std::min (numChannels, maxChannels);

    for (int i = 0; i < numSamples; ++i)
    {
        double target = 1.0;

        if (active)
        {
            double peak = 0.0;

            for (int c = 0; c < nch; ++c)
                peak = std::max (peak, std::abs ((double) channels[c][i]));

            if (! (peak < 1.0e6))       // NaN or infinity: leave the gain alone
                peak = 0.0;

            if (peak > ceilingLinear)
                target = ceilingLinear / peak;
        }

        // Instant attack: never above what this sample allows; release: a smooth return towards unity.
        gain = std::min (target, gain + (1.0 - gain) * releaseCoefficient);

        if (target >= 1.0 && gain > 0.99999)
            gain = 1.0;

        if (gain != 1.0)
            for (int c = 0; c < nch; ++c)
                channels[c][i] = (float) ((double) channels[c][i] * gain);
    }
}
} // namespace ts9
