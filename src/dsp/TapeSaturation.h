#pragma once
#include <array>

namespace ts9
{
/** Tape-style saturation with zero latency, for mono or stereo (the channels are processed independently with the
    same settings).

    Signal path per channel:
      1. Drive gain (0 .. 24 dB, smoothed over about 20 ms).
      2. Asymmetric tanh waveshaper, f(u) = tanh(u + bias) - tanh(bias): the bias adds even harmonics, the way tape
         does. The waveshaper uses first-order antiderivative anti-aliasing (ADAA), so there is NO oversampling and NO
         look-ahead: the only delay is half a sample (about 10 us) and a mild high-frequency roll-off that comes
         with it (-3 dB at a quarter of the sample rate).
      3. The result is divided by the drive gain and the waveshaper's small-signal slope, so quiet signals keep their
         level whatever the drive; only the peaks are rounded off.
      4. DC blocker (8 Hz): the asymmetry creates a DC offset.
      5. Head bump: +1.5 dB, broad peak at 70 Hz.
      6. Tone: a one-pole low-pass (6 dB/oct), 4 kHz (tone 0) to 20 kHz (tone 1, filter open).

    process() allocates nothing and takes no locks. */
class TapeSaturation
{
public:
    static constexpr int maxChannels = 2;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** driveDb 0 .. 24, tone 0 .. 1 (values outside are clamped). Changes are smoothed; the first call after
        prepare() or reset() takes effect at once. */
    void setParameters (float driveDb, float tone) noexcept;

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    /** Cut-off of the tone low-pass in Hz for a tone value (the filter is open at tone = 1). Exposed for the tests. */
    static double toneToFrequency (float tone) noexcept;

private:
    struct ChannelState
    {
        double uPrev = 0.0, FPrev = 0.0;        // ADAA: previous waveshaper input and its antiderivative
        double dcX = 0.0, dcY = 0.0;            // DC blocker
        double bz1 = 0.0, bz2 = 0.0;            // head bump (transposed direct form II)
        double lp = 0.0;                        // tone low-pass
    };

    double sampleRate = 48000.0;
    double smoothing = 0.002;
    double dcCoefficient = 0.999;
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;   // head bump

    double targetGain = 2.0, currentGain = 2.0;
    double targetToneCoef = 1.0, currentToneCoef = 1.0;
    bool snapToTarget = true;

    std::array<ChannelState, maxChannels> state;
};
} // namespace ts9
