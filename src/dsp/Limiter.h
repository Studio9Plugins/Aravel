#pragma once

namespace ts9
{
/** Brickwall peak limiter with a hard knee and zero latency, for mono or stereo.

    Nothing passes the ceiling: the gain is set from the loudest channel at every sample, so |output| <= ceiling for
    the sample values (the stereo image stays put, both channels get the same gain). The attack is instant (there is no
    look-ahead, hence no latency and no delay to compensate); the release is a smooth 60 ms. Because the attack is
    instant, a very sharp peak can leave a small amount of distortion; inter-sample (true) peaks of the converted
    signal can still pass a little over the ceiling.

    Ceilings: -6 dBFS, -3 dBFS and -1 dBFS (choose by index 0, 1, 2). process() allocates nothing and takes no locks. */
class Limiter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr int numCeilings = 3;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** 0 = -6 dBFS, 1 = -3 dBFS, 2 = -1 dBFS (clamped). */
    void setCeiling (int ceilingIndex) noexcept;

    /** active = false: the limiter is switched off; the gain returns to unity with the release (60 ms), then the call
        does nothing at all. */
    void process (float* const* channels, int numChannels, int numSamples, bool active) noexcept;

    /** The current gain in dB (0 = none, negative = reduction), for a gain reduction meter. */
    double getGainDb() const noexcept;

    static double ceilingDb (int ceilingIndex) noexcept;

private:
    double releaseCoefficient = 0.0003;
    double ceilingLinear = 0.70794578438;       // -3 dBFS
    double gain = 1.0;
};
} // namespace ts9
