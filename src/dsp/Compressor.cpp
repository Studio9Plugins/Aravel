#include "dsp/Compressor.h"
#include "dsp/StripSettings.h"
#include <algorithm>
#include <cmath>

namespace ts9
{
namespace
{
constexpr double powerSeconds = 0.010;
constexpr double kneeDb = 6.0;
constexpr double slowAttackSeconds = 0.08;
constexpr double slowReleaseFactor = 3.0;
constexpr double quickReleaseSeconds = 0.005;       // when the module is switched off
constexpr double makeupSeconds = 0.010;
constexpr double dbToNeper = 0.11512925464970229;   // ln (10) / 20

inline double flush (double v) noexcept { return std::abs (v) < 1.0e-18 ? 0.0 : v; }

inline double coefficient (double seconds, double sampleRate) noexcept
{
    return 1.0 - std::exp (-1.0 / (seconds * sampleRate));
}
} // namespace

void Compressor::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    powerCoefficient = coefficient (powerSeconds, sampleRate);
    slowAttackCoefficient = coefficient (slowAttackSeconds, sampleRate);
    quickReleaseCoefficient = coefficient (quickReleaseSeconds, sampleRate);
    makeupCoefficient = coefficient (makeupSeconds, sampleRate);
    timesDirty = true;
    updateTimeConstants();
    reset();
}

void Compressor::reset() noexcept
{
    power = 0.0;
    fastReduction = 0.0;
    slowReduction = 0.0;
    snapToTarget = true;
}

void Compressor::updateTimeConstants() noexcept
{
    if (! timesDirty)
        return;

    attackCoefficient = coefficient (attackMs * 0.001, sampleRate);
    releaseCoefficient = coefficient (releaseMs * 0.001, sampleRate);
    slowReleaseCoefficient = coefficient (releaseMs * 0.001 * slowReleaseFactor, sampleRate);
    timesDirty = false;
}

void Compressor::setParameters (float newThresholdDb, float ratio, float newAttackMs, float newReleaseMs, float makeupDb) noexcept
{
    thresholdDb = (double) std::min (ChannelStripSettings::compThresholdMaxDb, std::max (ChannelStripSettings::compThresholdMinDb, newThresholdDb));
    const double r = (double) std::min (ChannelStripSettings::compRatioMax, std::max (ChannelStripSettings::compRatioMin, ratio));
    slope = 1.0 - 1.0 / r;
    kneeLowPower = std::pow (10.0, (thresholdDb - 0.5 * kneeDb) / 10.0);

    const double a = (double) std::min (ChannelStripSettings::compAttackMaxMs, std::max (ChannelStripSettings::compAttackMinMs, newAttackMs));
    const double rel = (double) std::min (ChannelStripSettings::compReleaseMaxMs, std::max (ChannelStripSettings::compReleaseMinMs, newReleaseMs));

    if (a != attackMs || rel != releaseMs)
    {
        attackMs = a;
        releaseMs = rel;
        timesDirty = true;
        updateTimeConstants();
    }

    const float mk = std::min (ChannelStripSettings::compMakeupMaxDb, std::max (ChannelStripSettings::compMakeupMinDb, makeupDb));
    makeupTarget = std::pow (10.0, (double) mk / 20.0);

    if (snapToTarget)
    {
        makeupCurrent = makeupTarget;
        snapToTarget = false;
    }
}

double Compressor::getReductionDb() const noexcept
{
    return -std::max (fastReduction, slowReduction);
}

bool Compressor::isIdle() const noexcept
{
    return fastReduction == 0.0 && slowReduction == 0.0 && makeupCurrent == 1.0;
}

void Compressor::process (float* const* channels, int numChannels, int numSamples, bool active) noexcept
{
    if (! active && isIdle())
        return;

    const int nch = std::min (numChannels, maxChannels);
    const double channelScale = nch > 0 ? 1.0 / (double) nch : 0.0;

    for (int i = 0; i < numSamples; ++i)
    {
        double wantedMakeup = 1.0;

        if (active)
        {
            double meanSquare = 0.0;

            for (int c = 0; c < nch; ++c)
            {
                const double x = (double) channels[c][i];

                if (std::abs (x) < 1.0e6)       // NaN and infinity are ignored
                    meanSquare += x * x;
            }

            power = flush (power + (meanSquare * channelScale - power) * powerCoefficient);

            double target = 0.0;

            if (power > kneeLowPower)
            {
                const double over = 10.0 * std::log10 (power) - thresholdDb;

                if (over >= 0.5 * kneeDb)
                    target = slope * over;
                else
                {
                    const double k = over + 0.5 * kneeDb;
                    target = slope * k * k / (2.0 * kneeDb);
                }
            }

            fastReduction += (target - fastReduction) * (target > fastReduction ? attackCoefficient : releaseCoefficient);
            slowReduction += (target - slowReduction) * (target > slowReduction ? slowAttackCoefficient : slowReleaseCoefficient);

            if (target == 0.0)
            {
                if (fastReduction < 1.0e-6) fastReduction = 0.0;
                if (slowReduction < 1.0e-6) slowReduction = 0.0;
            }

            wantedMakeup = makeupTarget;
        }
        else
        {
            fastReduction += (0.0 - fastReduction) * quickReleaseCoefficient;
            slowReduction += (0.0 - slowReduction) * quickReleaseCoefficient;

            if (fastReduction < 1.0e-4) fastReduction = 0.0;
            if (slowReduction < 1.0e-4) slowReduction = 0.0;
        }

        makeupCurrent += (wantedMakeup - makeupCurrent) * makeupCoefficient;

        if (std::abs (wantedMakeup - makeupCurrent) < 1.0e-6)
            makeupCurrent = wantedMakeup;

        const double reduction = std::max (fastReduction, slowReduction);
        const double gain = (reduction > 0.0 ? std::exp (-reduction * dbToNeper) : 1.0) * makeupCurrent;

        if (gain != 1.0)
            for (int c = 0; c < nch; ++c)
                channels[c][i] = (float) ((double) channels[c][i] * gain);
    }
}
} // namespace ts9
