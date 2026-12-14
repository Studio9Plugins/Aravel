#pragma once
#include <juce_core/juce_core.h>

namespace ts9
{
/** A piece of an audio file placed on a track's timeline. All positions are
    in samples at the project sample rate. Where clips overlap on a track, the
    later one in the list wins. */
struct Clip
{
    juce::File file;
    juce::int64 timelineStart = 0;   // where the clip starts on the timeline
    juce::int64 sourceOffset  = 0;   // first sample used from the file
    juce::int64 length        = 0;   // number of samples
    juce::int64 sourceLength  = 0;   // total samples in the file (0 = unknown); limits trimming outwards
    juce::int64 fadeInSamples  = 0;  // linear fade at the start (or the crossfade, if longer, over a clip underneath)
    juce::int64 fadeOutSamples = 0;  // linear fade at the end
    int numChannels           = 1;   // 1 = mono file, 2 = stereo file (stereo tracks arrive in 0.0.11)
    bool locked               = false;   // a locked clip cannot be moved, trimmed, faded, split, merged or deleted

    juce::int64 timelineEnd() const noexcept   { return timelineStart + length; }

    bool operator== (const Clip& other) const
    {
        return file == other.file && timelineStart == other.timelineStart && sourceOffset == other.sourceOffset
            && length == other.length && sourceLength == other.sourceLength
            && fadeInSamples == other.fadeInSamples && fadeOutSamples == other.fadeOutSamples
            && numChannels == other.numChannels && locked == other.locked;
    }

    bool operator!= (const Clip& other) const   { return ! (*this == other); }
};
} // namespace ts9
