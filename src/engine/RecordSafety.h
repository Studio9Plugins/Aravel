#pragma once
#include <juce_core/juce_core.h>

namespace ts9::recordsafety
{
/** Disk space needed by a recording: 24-bit WAV, `numChannels` channels in total (a stereo track counts as two). */
double bytesPerSecond (int numChannels, double sampleRate);

/** How long the free space lasts. Returns a negative number when nothing is being recorded (numChannels <= 0). */
double secondsLeft (juce::int64 freeBytes, int numChannels, double sampleRate);

enum class DiskLevel { ok, low, critical };

/** Less than 10 minutes left is "low", less than 2 minutes is "critical". */
DiskLevel classify (double secondsLeft);

/** "45 s", "14 min", "2 h 14 min", or "more than 99 h". */
juce::String formatDuration (double seconds);

/** "850 MB", "12.3 GB". */
juce::String formatBytes (juce::int64 bytes);

/** A recording is refused when less than this is left, and stopped when it drops below `stopBelowSeconds`. */
constexpr double refuseBelowSeconds = 60.0;
constexpr double stopBelowSeconds = 15.0;
} // namespace ts9::recordsafety
