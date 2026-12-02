#include "engine/RecordSafety.h"
#include <cmath>

namespace ts9::recordsafety
{
double bytesPerSecond (int numChannels, double sampleRate)
{
    return (double) juce::jmax (0, numChannels) * 3.0 * juce::jmax (0.0, sampleRate);
}

double secondsLeft (juce::int64 freeBytes, int numChannels, double sampleRate)
{
    const double rate = bytesPerSecond (numChannels, sampleRate);

    if (rate <= 0.0)
        return -1.0;

    return (double) juce::jmax ((juce::int64) 0, freeBytes) / rate;
}

DiskLevel classify (double seconds)
{
    if (seconds < 0.0)
        return DiskLevel::ok;   // nothing is being recorded

    if (seconds < 120.0)
        return DiskLevel::critical;

    return seconds < 600.0 ? DiskLevel::low : DiskLevel::ok;
}

juce::String formatDuration (double seconds)
{
    const int total = (int) std::floor (juce::jmax (0.0, seconds));

    if (total >= 99 * 3600)
        return "more than 99 h";

    if (total >= 3600)
        return juce::String (total / 3600) + " h " + juce::String ((total / 60) % 60) + " min";

    if (total >= 60)
        return juce::String (total / 60) + " min";

    return juce::String (total) + " s";
}

juce::String formatBytes (juce::int64 bytes)
{
    const double gb = (double) bytes / (1024.0 * 1024.0 * 1024.0);

    if (gb >= 1.0)
        return juce::String (gb, 1) + " GB";

    return juce::String ((int) ((double) bytes / (1024.0 * 1024.0))) + " MB";
}
} // namespace ts9::recordsafety
