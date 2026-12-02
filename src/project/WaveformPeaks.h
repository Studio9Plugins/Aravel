#pragma once
#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace ts9
{
/** Min/max summary of an audio file, one pair per channel (mono or stereo) per 256 samples.
    Used to draw waveforms without reading the whole file on every repaint. */
struct WaveformPeaks
{
    static constexpr int samplesPerPeak = 256;
    static constexpr int maxChannels = 2;

    /** For each bucket, for each channel: min then max. */
    std::vector<float> minMax;
    juce::int64 numSamples = 0;     // length of the file
    int numChannels = 1;

    int getNumPeaks() const noexcept          { return (int) (minMax.size() / (size_t) (2 * numChannels)); }
    float getMin (int i, int channel = 0) const noexcept   { return minMax[(size_t) ((i * numChannels + channel) * 2)]; }
    float getMax (int i, int channel = 0) const noexcept   { return minMax[(size_t) ((i * numChannels + channel) * 2 + 1)]; }

    /** Reads the whole file (blocking, so call it from a background thread).
        Returns empty peaks if the file cannot be read. */
    static std::shared_ptr<const WaveformPeaks> build (const juce::File& file);
};
} // namespace ts9
