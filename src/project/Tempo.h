#pragma once
#include <juce_core/juce_core.h>

namespace ts9
{
struct TimeSignature { int numerator = 4; int denominator = 4; };

/** 1-based bar and beat, 960 ticks per beat. */
struct BarsBeats { int bar = 1; int beat = 1; int tick = 0; };

enum class SnapValue { off, bar, beat, halfBeat, quarterBeat };

/** One BPM and one time signature per project (no tempo map). */
class Tempo
{
public:
    static constexpr int ticksPerBeat = 960;

    double bpm = 120.0;
    TimeSignature signature;

    /** A beat is one 1/denominator note. */
    double secondsPerBeat() const noexcept;
    double secondsPerBar() const noexcept;

    /** `bars` bars as a number of samples (used for the pre-roll). */
    juce::int64 barsToSamples (double bars, double sampleRate) const noexcept;

    BarsBeats toBarsBeats (double seconds) const noexcept;
    double toSeconds (const BarsBeats&) const noexcept;

    /** Rounds to the nearest grid line. */
    double snap (double seconds, SnapValue) const noexcept;

    static bool isValidBpm (double bpm) noexcept   { return bpm >= 20.0 && bpm <= 300.0; }

    /** 1 to 16 beats of a half, quarter, eighth or sixteenth note. */
    static bool isValidSignature (int numerator, int denominator) noexcept
    {
        return numerator >= 1 && numerator <= 16 && (denominator == 2 || denominator == 4 || denominator == 8 || denominator == 16);
    }
};
} // namespace ts9
