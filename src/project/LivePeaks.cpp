#include "project/LivePeaks.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace ts9
{
void LivePeaks::reset (int numChannels)
{
    const juce::ScopedLock sl (lock);
    peaks = WaveformPeaks();
    peaks.numChannels = juce::jlimit (1, WaveformPeaks::maxChannels, numChannels);

    for (int c = 0; c < WaveformPeaks::maxChannels; ++c)
        accMin[c] = accMax[c] = 0.0f;

    accCount = 0;
}

void LivePeaks::add (const float* const* channels, int numSamples)
{
    const juce::ScopedLock sl (lock);

    const int numCh = peaks.numChannels;
    peaks.numSamples += numSamples;

    int done = 0;
    while (done < numSamples)
    {
        const int take = juce::jmin (numSamples - done, WaveformPeaks::samplesPerPeak - accCount);

        for (int c = 0; c < numCh; ++c)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (channels[c] + done, take);

            if (accCount == 0)
            {
                accMin[c] = range.getStart();
                accMax[c] = range.getEnd();
            }
            else
            {
                accMin[c] = juce::jmin (accMin[c], range.getStart());
                accMax[c] = juce::jmax (accMax[c], range.getEnd());
            }
        }

        accCount += take;
        done += take;

        if (accCount == WaveformPeaks::samplesPerPeak)
        {
            for (int c = 0; c < numCh; ++c)
            {
                peaks.minMax.push_back (accMin[c]);
                peaks.minMax.push_back (accMax[c]);
            }

            accCount = 0;
        }
    }
}

void LivePeaks::add (const float* samples, int numSamples)
{
    const float* channel[1] = { samples };
    add (channel, numSamples);
}

void LivePeaks::read (const std::function<void (const WaveformPeaks&)>& fn) const
{
    const juce::ScopedLock sl (lock);
    fn (peaks);
}

std::shared_ptr<const WaveformPeaks> LivePeaks::snapshot() const
{
    auto copy = std::make_shared<WaveformPeaks>();

    const juce::ScopedLock sl (lock);
    *copy = peaks;

    if (accCount > 0)
    {
        for (int c = 0; c < peaks.numChannels; ++c)
        {
            copy->minMax.push_back (accMin[c]);
            copy->minMax.push_back (accMax[c]);
        }
    }

    return copy;
}
} // namespace ts9
