#include "project/ClipEdit.h"
#include "project/ClipFade.h"
#include <cmath>
#include <limits>

namespace ts9
{
juce::int64 movedClipStart (juce::int64 originalStart, double deltaSeconds, double sampleRate,
                            const Tempo& tempo, SnapValue snap)
{
    if (sampleRate <= 0.0)
        return originalStart;

    const double seconds = tempo.snap ((double) originalStart / sampleRate + deltaSeconds, snap);
    return (juce::int64) std::llround (juce::jmax (0.0, seconds) * sampleRate);
}
juce::int64 snapToSamples (juce::int64 position, double sampleRate, const Tempo& tempo, SnapValue snap)
{
    if (sampleRate <= 0.0)
        return juce::jmax ((juce::int64) 0, position);

    const double seconds = tempo.snap ((double) position / sampleRate, snap);
    return (juce::int64) std::llround (juce::jmax (0.0, seconds) * sampleRate);
}

Clip pastedClip (const Clip& source, juce::int64 position)
{
    Clip result = source;
    result.timelineStart = juce::jmax ((juce::int64) 0, position);
    result.locked = false;   // a copy of a locked clip is not locked
    return result;
}

Clip duplicatedClip (const Clip& source)
{
    return pastedClip (source, source.timelineEnd());
}

ChannelConversion getChannelConversion (int fileChannels, int trackChannels)
{
    if (fileChannels == 1 && trackChannels == 2)
        return ChannelConversion::dualMono;

    if (fileChannels == 2 && trackChannels == 1)
        return ChannelConversion::mixToMono;

    return ChannelConversion::none;
}

juce::int64 punchPreRollPosition (juce::int64 punchIn, juce::int64 preRollSamples)
{
    return juce::jmax ((juce::int64) 0, punchIn - juce::jmax ((juce::int64) 0, preRollSamples));
}

juce::int64 punchPlayStart (juce::int64 current, juce::int64 punchIn, juce::int64 preRollSamples)
{
    return current < punchIn ? juce::jmax ((juce::int64) 0, current) : punchPreRollPosition (punchIn, preRollSamples);
}

bool takeSegment (const Clip& take, juce::int64 from, juce::int64 to, Clip& out)
{
    const auto lo = juce::jmax (from, take.timelineStart);
    const auto hi = juce::jmin (to, take.timelineEnd());

    if (hi - lo < minClipSamples)
        return false;

    out = take;
    out.timelineStart = lo;
    out.sourceOffset = take.sourceOffset + (lo - take.timelineStart);
    out.length = hi - lo;
    out.fadeInSamples = 0;
    out.fadeOutSamples = 0;
    return true;
}

std::vector<Clip> insertCompSegment (const std::vector<Clip>& comp, const Clip& segment, juce::int64 crossfadeSamples)
{
    std::vector<Clip> result;

    const auto cutFrom = segment.timelineStart + crossfadeSamples;
    const auto cutTo = segment.timelineEnd() - crossfadeSamples;

    for (const auto& c : comp)
    {
        // Nothing to cut when the segment is too short to keep a crossfade at both ends, or the clip is clear of it.
        if (cutTo <= cutFrom || c.timelineEnd() <= cutFrom || c.timelineStart >= cutTo)
        {
            result.push_back (c);
            continue;
        }

        if (c.timelineStart < cutFrom)   // the part before the cut
        {
            Clip left = c;
            left.length = cutFrom - c.timelineStart;
            left.fadeOutSamples = 0;

            if (left.length >= minClipSamples)
                result.push_back (clampFades (left));
        }

        if (c.timelineEnd() > cutTo)     // the part after the cut
        {
            Clip right = c;
            right.sourceOffset = c.sourceOffset + (cutTo - c.timelineStart);
            right.timelineStart = cutTo;
            right.length = c.timelineEnd() - cutTo;
            right.fadeInSamples = 0;

            if (right.length >= minClipSamples)
                result.push_back (clampFades (right));
        }
    }

    result.push_back (segment);
    return result;
}

bool splitClip (const Clip& clip, juce::int64 position, Clip& first, Clip& second)
{
    if (position < clip.timelineStart + minClipSamples || position > clip.timelineEnd() - minClipSamples)
        return false;

    first = clip;
    second = clip;

    first.length = position - clip.timelineStart;

    second.timelineStart = position;
    second.sourceOffset = clip.sourceOffset + first.length;
    second.length = clip.length - first.length;

    // The fade-in stays with the left half and the fade-out with the right half.
    first.fadeOutSamples = 0;
    second.fadeInSamples = 0;
    first = clampFades (first);
    second = clampFades (second);
    return true;
}

Clip trimClipStart (const Clip& clip, juce::int64 requestedStart)
{
    const auto earliest = juce::jmax ((juce::int64) 0, clip.timelineStart - clip.sourceOffset);
    const auto latest = clip.timelineEnd() - minClipSamples;

    if (latest < earliest)
        return clip;

    const auto newStart = juce::jlimit (earliest, latest, requestedStart);
    const auto delta = newStart - clip.timelineStart;

    Clip result = clip;
    result.timelineStart = newStart;
    result.sourceOffset = clip.sourceOffset + delta;
    result.length = clip.length - delta;
    return clampFades (result);
}

Clip trimClipEnd (const Clip& clip, juce::int64 requestedEnd)
{
    const auto earliest = clip.timelineStart + minClipSamples;
    const auto latest = clip.sourceLength > 0 ? clip.timelineStart + (clip.sourceLength - clip.sourceOffset)
                                              : std::numeric_limits<juce::int64>::max();

    if (latest < earliest)
        return clip;

    Clip result = clip;
    result.length = juce::jlimit (earliest, latest, requestedEnd) - clip.timelineStart;
    return clampFades (result);
}
} // namespace ts9
