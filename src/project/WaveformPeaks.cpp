#include "project/WaveformPeaks.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace ts9
{
std::shared_ptr<const WaveformPeaks> WaveformPeaks::build (const juce::File& file)
{
    auto peaks = std::make_shared<WaveformPeaks>();

    juce::AudioFormatManager formats;
    formats.registerFormat (new juce::WavAudioFormat(), true);

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
        return peaks;

    const int numCh = juce::jlimit (1, maxChannels, (int) reader->numChannels);

    peaks->numChannels = numCh;
    peaks->numSamples = reader->lengthInSamples;
    peaks->minMax.reserve ((size_t) ((peaks->numSamples + samplesPerPeak - 1) / samplesPerPeak) * 2 * (size_t) numCh);

    constexpr int blockSize = 65536;   // a multiple of samplesPerPeak, so buckets line up across blocks
    static_assert (blockSize % samplesPerPeak == 0, "blocks must hold whole buckets");

    std::vector<float> blocks[maxChannels];
    float* channelPtrs[maxChannels] = { nullptr, nullptr };

    for (int c = 0; c < numCh; ++c)
    {
        blocks[c].resize ((size_t) blockSize);
        channelPtrs[c] = blocks[c].data();
    }

    for (juce::int64 pos = 0; pos < peaks->numSamples; pos += blockSize)
    {
        const int n = (int) juce::jmin ((juce::int64) blockSize, peaks->numSamples - pos);

        if (! reader->read (channelPtrs, numCh, pos, n))
            break;

        for (int i = 0; i < n; i += samplesPerPeak)
        {
            const int count = juce::jmin (samplesPerPeak, n - i);

            for (int c = 0; c < numCh; ++c)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (blocks[c].data() + i, count);
                peaks->minMax.push_back (range.getStart());
                peaks->minMax.push_back (range.getEnd());
            }
        }
    }

    return peaks;
}
} // namespace ts9
