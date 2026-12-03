#pragma once
#include <array>

namespace ts9
{
/** Fixed playback order: Tape Saturation -> Gain -> Gate/Expander -> Compressor -> EQ -> Limiter. */
enum class StripModule { tapeSaturation = 0, gain, gateExpander, compressor, eq, limiter };
constexpr int numStripModules = 6;

/** The settings of one channel strip. Plain data (no JUCE types): it is stored in each track of the project, saved in
    the song file and handed to the audio thread by ChannelStrip::setSettings(). */
struct ChannelStripSettings
{
    // Tape Saturation ranges (the UI and the file loader clamp to these).
    // Clip Gain range.
    static constexpr float clipGainMinDb = -12.0f;
    static constexpr float clipGainMaxDb = 12.0f;

    // Gate/Expander: threshold range and the ratio choices (index into Low 1.5:1, Mid 2:1, High 4:1).
    static constexpr float gateThresholdMinDb = -60.0f;
    static constexpr float gateThresholdMaxDb = 0.0f;
    static constexpr float gateThresholdDefaultDb = -32.0f;
    static constexpr int gateRatioLow = 0;
    static constexpr int gateRatioMid = 1;
    static constexpr int gateRatioHigh = 2;

    // Compressor: ranges and defaults.
    static constexpr float compThresholdMinDb = -60.0f;
    static constexpr float compThresholdMaxDb = 0.0f;
    static constexpr float compThresholdDefaultDb = -18.0f;
    static constexpr float compRatioMin = 1.0f;
    static constexpr float compRatioMax = 20.0f;
    static constexpr float compRatioDefault = 3.0f;
    static constexpr float compAttackMinMs = 0.1f;
    static constexpr float compAttackMaxMs = 100.0f;
    static constexpr float compAttackDefaultMs = 10.0f;
    static constexpr float compReleaseMinMs = 10.0f;
    static constexpr float compReleaseMaxMs = 1000.0f;
    static constexpr float compReleaseDefaultMs = 150.0f;
    static constexpr float compMakeupMinDb = 0.0f;
    static constexpr float compMakeupMaxDb = 24.0f;
    static constexpr float compMakeupDefaultDb = 0.0f;

    // 5 Band EQ: a high-pass (80 Hz, 12 dB/oct, on/off) and four sweepable bands: low shelf, low-mid bell, high-mid
    // bell, high shelf. Gain -12..+12 dB per band, Q fixed at 1.0.
    static constexpr int eqNumBands = 4;
    static constexpr std::array<float, 4> eqFreqMinHz { 80.0f, 160.0f, 600.0f, 4800.0f };
    static constexpr std::array<float, 4> eqFreqMaxHz { 160.0f, 1200.0f, 5400.0f, 12000.0f };
    static constexpr std::array<float, 4> eqFreqDefaultHz { 100.0f, 400.0f, 2500.0f, 8000.0f };
    static constexpr float eqGainMinDb = -12.0f;
    static constexpr float eqGainMaxDb = 12.0f;
    static constexpr float eqHighPassHz = 80.0f;
    static constexpr float eqQ = 1.0f;

    // Limiter: brickwall, three ceilings (index 0, 1, 2), default -3 dBFS.
    static constexpr std::array<float, 3> limiterCeilingDb { -6.0f, -3.0f, -1.0f };
    static constexpr int limiterCeilingDefault = 1;

    static constexpr float tapeDriveMinDb = 0.0f;
    static constexpr float tapeDriveMaxDb = 24.0f;
    static constexpr float tapeDriveDefaultDb = 6.0f;
    static constexpr float tapeToneDefault = 0.75f;      // 0 = dark, 1 = bright (filter open)

    // Gate/Expander, Compressor and Limiter are off in a new track (they would change the level or cut quiet passages
    // unasked); Tape Saturation and Gain are on, and the EQ is on and flat.
    std::array<bool, numStripModules> enabled { true, true, false, false, true, false };
    bool bypassAll = false;
    float clipGainDb = 0.0f;                             // -12 .. +12 dB
    bool phaseInvert = false;                            // Gain module: polarity switch

    float tapeDriveDb = tapeDriveDefaultDb;
    float tapeTone = tapeToneDefault;                    // 0 .. 1

    float gateThresholdDb = gateThresholdDefaultDb;      // -60 .. 0 dB
    int gateRatio = gateRatioMid;                        // 0 Low, 1 Mid, 2 High
    bool gateDetectorHighPass = false;                   // 120 Hz high-pass on the detector only

    float compThresholdDb = compThresholdDefaultDb;      // -60 .. 0 dB
    float compRatio = compRatioDefault;                  // 1 .. 20 (to 1)
    float compAttackMs = compAttackDefaultMs;            // 0.1 .. 100 ms
    float compReleaseMs = compReleaseDefaultMs;          // 10 .. 1000 ms
    float compMakeupDb = compMakeupDefaultDb;            // 0 .. 24 dB

    bool eqHighPass = false;                             // 80 Hz, 12 dB/oct
    std::array<float, 4> eqFreqHz = eqFreqDefaultHz;     // low shelf, low-mid, high-mid, high shelf
    std::array<float, 4> eqGainDb { 0.0f, 0.0f, 0.0f, 0.0f };

    int limiterCeiling = limiterCeilingDefault;          // 0 = -6 dBFS, 1 = -3 dBFS, 2 = -1 dBFS

    bool operator== (const ChannelStripSettings& o) const noexcept
    {
        return enabled == o.enabled && bypassAll == o.bypassAll && clipGainDb == o.clipGainDb
            && phaseInvert == o.phaseInvert
            && tapeDriveDb == o.tapeDriveDb && tapeTone == o.tapeTone
            && gateThresholdDb == o.gateThresholdDb && gateRatio == o.gateRatio
            && gateDetectorHighPass == o.gateDetectorHighPass
            && compThresholdDb == o.compThresholdDb && compRatio == o.compRatio && compAttackMs == o.compAttackMs
            && compReleaseMs == o.compReleaseMs && compMakeupDb == o.compMakeupDb
            && eqHighPass == o.eqHighPass && eqFreqHz == o.eqFreqHz && eqGainDb == o.eqGainDb
            && limiterCeiling == o.limiterCeiling;
    }

    bool operator!= (const ChannelStripSettings& o) const noexcept   { return ! (*this == o); }
};
} // namespace ts9
