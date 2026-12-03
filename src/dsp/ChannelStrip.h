#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include "dsp/StripSettings.h"
#include "dsp/Compressor.h"
#include "dsp/FiveBandEq.h"
#include "dsp/GateExpander.h"
#include "dsp/Limiter.h"
#include "dsp/TapeSaturation.h"

namespace ts9
{
/** One channel strip (mono or stereo). Modules so far: Tape Saturation (0.0.32), Gain (0.0.33) and Gate/Expander (0.0.34), Compressor (0.0.35), 5 Band EQ (0.0.37) and Limiter (0.0.38). None of them adds
    latency. setSettings() may be called from any thread while process() runs on the audio thread. */
class ChannelStrip
{
public:
    ChannelStrip();

    void prepare (double sampleRate, int maxBlockSize);

    /** Thread-safe: the values are stored in atomics and read at the start of the next block. */
    void setSettings (const ChannelStripSettings&) noexcept;
    ChannelStripSettings getSettings() const noexcept;

    /** Processes one block in place (1 or 2 channels). */
    void process (juce::AudioBuffer<float>&) noexcept;

    /** Samples of delay the strip adds to the signal. Always 0 for the modules so far. */
    int getLatencySamples() const noexcept   { return 0; }

    /** Gain reduction meters, in dB (0 = none, negative = reduction), as of the end of the last block. Thread-safe;
        both are 0 while the module is off, the strip is bypassed or it is not running. */
    float getGateReductionDb() const noexcept         { return gateReductionDb.load (std::memory_order_relaxed); }
    float getCompressorReductionDb() const noexcept   { return compressorReductionDb.load (std::memory_order_relaxed); }
    float getLimiterReductionDb() const noexcept      { return limiterReductionDb.load (std::memory_order_relaxed); }
    void clearReductionMeters() noexcept;

private:
    std::atomic<unsigned> enabledMask { 0 };
    std::atomic<bool> bypassAll { false };
    std::atomic<float> clipGainDb { 0.0f };
    std::atomic<bool> phaseInvert { false };
    std::atomic<float> tapeDriveDb { ChannelStripSettings::tapeDriveDefaultDb };
    std::atomic<float> tapeTone { ChannelStripSettings::tapeToneDefault };

    std::atomic<float> gateThresholdDb { ChannelStripSettings::gateThresholdDefaultDb };
    std::atomic<int> gateRatio { ChannelStripSettings::gateRatioMid };
    std::atomic<bool> gateDetectorHighPass { false };

    std::atomic<float> compThresholdDb { ChannelStripSettings::compThresholdDefaultDb };
    std::atomic<float> compRatio { ChannelStripSettings::compRatioDefault };
    std::atomic<float> compAttackMs { ChannelStripSettings::compAttackDefaultMs };
    std::atomic<float> compReleaseMs { ChannelStripSettings::compReleaseDefaultMs };
    std::atomic<float> compMakeupDb { ChannelStripSettings::compMakeupDefaultDb };

    std::atomic<bool> eqHighPass { false };
    std::array<std::atomic<float>, 4> eqFreqHz;
    std::array<std::atomic<float>, 4> eqGainDb;

    std::atomic<float> gateReductionDb { 0.0f };
    std::atomic<float> compressorReductionDb { 0.0f };
    std::atomic<float> limiterReductionDb { 0.0f };
    std::atomic<int> limiterCeiling { ChannelStripSettings::limiterCeilingDefault };

    TapeSaturation tape;
    GateExpander gate;
    Compressor compressor;
    FiveBandEq eq;
    Limiter limiter;
    bool gateWasActive = false;     // audio thread only
    bool compressorWasActive = false;
    bool eqWasActive = false;
    bool limiterWasActive = false;
    bool tapeWasActive = false;     // audio thread only
    float lastGain = 1.0f;          // audio thread only: the signed gain at the end of the previous block
    bool gainPrimed = false;        // false until the first block (then the gain starts at its target, no ramp)
};
} // namespace ts9
