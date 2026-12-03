#pragma once
#include <array>

namespace ts9
{
/** Feed-forward compressor with a smooth RMS detector and a program-dependent release, zero latency, mono or stereo
    (one gain for both channels, so the stereo image stays put).

    Detector: the mean square of the channels, smoothed with a 10 ms one-pole (an RMS reading), in dB. No look-ahead:
    a very short attack therefore reacts about as fast as the RMS detector (10 ms), not faster.
    Gain computer: 6 dB soft knee, reduction = (1 - 1/ratio) x amount over the threshold.
    Smoothing, on the gain reduction in dB: two stages, the output is the larger of the two.
      - fast stage: attack = the Attack setting, release = the Release setting;
      - slow stage: attack 80 ms, release = 3 x the Release setting.
    A short burst only moves the fast stage, so the gain comes back after about the Release time; a sustained
    passage also fills the slow stage, so the gain comes back about three times slower (program-dependent release).
    Makeup gain is applied on top and is part of the same smooth gain.

    process() allocates nothing and takes no locks. */
class Compressor
{
public:
    static constexpr int maxChannels = 2;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** thresholdDb -60 .. 0, ratio 1 .. 20, attackMs 0.1 .. 100, releaseMs 10 .. 1000, makeupDb 0 .. 24
        (out-of-range values are clamped). */
    void setParameters (float thresholdDb, float ratio, float attackMs, float releaseMs, float makeupDb) noexcept;

    /** active = false: the compressor is switched off; the reduction and the makeup gain return to unity (about a
        tenth of a second, smoothly), then the call does nothing at all. */
    void process (float* const* channels, int numChannels, int numSamples, bool active) noexcept;

    /** The current gain reduction in dB (0 = none, negative = reduction; the makeup gain is not included), for a
        gain reduction meter. */
    double getReductionDb() const noexcept;

private:
    void updateTimeConstants() noexcept;
    bool isIdle() const noexcept;

    double sampleRate = 48000.0;
    double powerCoefficient = 0.002;
    double slowAttackCoefficient = 0.0003;
    double quickReleaseCoefficient = 0.004;
    double makeupCoefficient = 0.002;
    double attackCoefficient = 0.01, releaseCoefficient = 0.0001, slowReleaseCoefficient = 0.00003;

    double thresholdDb = -18.0;
    double slope = 2.0 / 3.0;                // 1 - 1 / ratio
    double kneeLowPower = 0.0;               // mean square below which the reduction is 0 (threshold - knee / 2)
    double attackMs = 10.0, releaseMs = 150.0;
    double makeupTarget = 1.0;
    bool timesDirty = true;
    bool snapToTarget = true;

    double power = 0.0;                      // smoothed mean square
    double fastReduction = 0.0;              // dB
    double slowReduction = 0.0;              // dB
    double makeupCurrent = 1.0;
};
} // namespace ts9
