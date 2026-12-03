#pragma once
#include <array>

namespace ts9
{
/** Downward expander (a gate when the ratio is high) with zero latency, for mono or stereo.

    No look-ahead: the detector is a peak follower with an instant attack (so a loud note is seen at its first
    sample) and a 50 ms release, and the gain opens in about 0.25 ms and closes in about 15 ms. A hard onset after a
    closed gate is therefore softened for the first half millisecond; that is the price of zero latency.

    The detector listens to the loudest channel (stereo tracks stay linked). Optionally the detector sees a 120 Hz
    high-pass (12 dB/oct) so low rumble does not open the gate; the audio itself is never filtered.

    Below the threshold the output level falls by (ratio - 1) dB for every dB the input is below the threshold, at most
    80 dB. Ratios: Low 1.5:1, Mid 2:1, High 4:1. process() allocates nothing and takes no locks. */
class GateExpander
{
public:
    static constexpr int maxChannels = 2;
    static constexpr int numRatios = 3;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** thresholdDb -60 .. 0, ratioIndex 0 (Low), 1 (Mid), 2 (High); out-of-range values are clamped. */
    void setParameters (float thresholdDb, int ratioIndex, bool detectorHighPass) noexcept;

    /** active = false: the expander is switched off; the gain returns to unity (about 1 ms) and then the call does
        nothing at all. */
    void process (float* const* channels, int numChannels, int numSamples, bool active) noexcept;

    static double ratioValue (int ratioIndex) noexcept;

    /** The current gain in dB (0 = open, negative = reduction), for a gain reduction meter. */
    double getGainDb() const noexcept;

private:
    struct HighPassState { double z1 = 0.0, z2 = 0.0; };

    double sampleRate = 48000.0;
    double releaseDecay = 0.999;
    double openCoefficient = 0.1, closeCoefficient = 0.001;
    double hb0 = 1.0, hb1 = 0.0, hb2 = 0.0, ha1 = 0.0, ha2 = 0.0;

    double thresholdDb = -32.0, thresholdLinear = 0.0251;
    double expansion = 1.0;                 // ratio - 1
    bool highPassOn = false;

    double envelope = 1.0;                  // starts "open" so a track does not start muted
    double gain = 1.0;
    std::array<HighPassState, maxChannels> highPass;
};
} // namespace ts9
