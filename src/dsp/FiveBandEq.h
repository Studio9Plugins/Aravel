#pragma once
#include <array>

namespace ts9
{
/** The channel strip EQ: a high-pass and four sweepable bands, all IIR (zero latency), mono or stereo.

      High-pass : 80 Hz, 12 dB/octave (2nd-order Butterworth), on or off.
      Band 0    : low shelf,  80 Hz to 160 Hz
      Band 1    : low-mid bell, 160 Hz to 1.2 kHz
      Band 2    : high-mid bell, 600 Hz to 5.4 kHz
      Band 3    : high shelf, 4.8 kHz to 12 kHz
    Each band has -12 to +12 dB of gain and a fixed Q of 1.0.

    The filters are trapezoidal state-variable filters (they stay clean while a frequency or gain is moving). Frequency
    and gain are smoothed over about 20 ms (in blocks of 32 samples). A band at 0 dB costs nothing and does not touch the
    signal, so a flat EQ is bit-exact transparent. Switching the EQ or the high-pass on or off is a short crossfade
    (10 ms and 5 ms). process() allocates nothing and takes no locks. */
class FiveBandEq
{
public:
    static constexpr int maxChannels = 2;
    static constexpr int numBands = 4;

    void prepare (double sampleRate) noexcept;

    /** Clears the filter memory; the EQ then fades in over 10 ms when it is active. */
    void reset() noexcept;

    /** Frequencies and gains are clamped to the range of their band. The first call after prepare() takes effect at once. */
    void setParameters (bool highPass, const std::array<float, numBands>& frequencyHz,
                        const std::array<float, numBands>& gainDb) noexcept;

    /** active = false: the EQ is switched off; it fades out (10 ms), then the call does nothing at all. */
    void process (float* const* channels, int numChannels, int numSamples, bool active) noexcept;

private:
    struct Coefficients { double a1 = 0.0, a2 = 0.0, a3 = 0.0, m0 = 1.0, m1 = 0.0, m2 = 0.0; };
    struct FilterState { double ic1 = 0.0, ic2 = 0.0; };

    struct Band
    {
        double targetLogFrequency = 0.0, logFrequency = 0.0;
        double targetGainDb = 0.0, gainDb = 0.0;
        bool running = false;
        Coefficients coefficients;
        std::array<FilterState, maxChannels> state;
    };

    void updateBand (int index) noexcept;
    static double tick (const Coefficients&, FilterState&, double input) noexcept;

    double sampleRate = 48000.0;
    double smoothingCoefficient = 0.03;
    double activeStep = 0.002, highPassStep = 0.004;
    Coefficients highPassCoefficients;
    double highPassK = 1.41421356237;

    std::array<Band, numBands> bands;
    std::array<FilterState, maxChannels> highPassState;
    bool highPassTarget = false;
    bool highPassRunning = false;
    double highPassMix = 0.0;
    double activeMix = 0.0;
    bool snapToTarget = true;
};
} // namespace ts9
