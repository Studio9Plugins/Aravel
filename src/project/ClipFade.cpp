#include "project/ClipFade.h"
#include <cmath>

namespace ts9
{
juce::int64 minCrossfadeSamples (double sampleRate) noexcept
{
    return juce::jmax ((juce::int64) 1, (juce::int64) std::llround (sampleRate * minCrossfadeSeconds));
}

Clip clampFades (const Clip& clip)
{
    Clip result = clip;
    result.fadeInSamples = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, clip.length), clip.fadeInSamples);
    result.fadeOutSamples = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, clip.length - result.fadeInSamples),
                                          clip.fadeOutSamples);
    return result;
}

Clip withFadeIn (const Clip& clip, juce::int64 requestedSamples)
{
    Clip result = clip;
    result.fadeInSamples = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, clip.length - clip.fadeOutSamples),
                                         requestedSamples);
    return result;
}

Clip withFadeOut (const Clip& clip, juce::int64 requestedSamples)
{
    Clip result = clip;
    result.fadeOutSamples = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, clip.length - clip.fadeInSamples),
                                          requestedSamples);
    return result;
}

bool needsCrossfadeIn (const std::vector<Clip>& clips, size_t index) noexcept
{
    if (index >= clips.size())
        return false;

    const auto s = clips[index].timelineStart;

    for (size_t j = 0; j < index; ++j)
        if (clips[j].timelineStart <= s && s < clips[j].timelineEnd())
            return true;

    return false;
}

bool needsCrossfadeOut (const std::vector<Clip>& clips, size_t index) noexcept
{
    if (index >= clips.size())
        return false;

    const auto e = clips[index].timelineEnd();

    for (size_t j = 0; j < index; ++j)
        if (clips[j].timelineStart < e && e < clips[j].timelineEnd())
            return true;

    return false;
}

EdgeLengths effectiveEdgeLengths (const Clip& clip, bool crossfadeIn, bool crossfadeOut, juce::int64 minCrossfade) noexcept
{
    EdgeLengths e;
    e.in = crossfadeIn ? juce::jmax (clip.fadeInSamples, minCrossfade) : clip.fadeInSamples;
    e.out = crossfadeOut ? juce::jmax (clip.fadeOutSamples, minCrossfade) : clip.fadeOutSamples;

    const auto total = e.in + e.out;

    if (total > clip.length && total > 0)
    {
        const double scale = (double) juce::jmax ((juce::int64) 0, clip.length) / (double) total;
        e.in = (juce::int64) std::floor ((double) e.in * scale);
        e.out = (juce::int64) std::floor ((double) e.out * scale);
    }

    return e;
}

void computeClipGains (const Clip& clip, bool crossfadeIn, bool crossfadeOut, juce::int64 minCrossfade,
                       juce::int64 start, int numSamples, float* gain, float* mask) noexcept
{
    const auto edges = effectiveEdgeLengths (clip, crossfadeIn, crossfadeOut, minCrossfade);
    const auto clipStart = clip.timelineStart;
    const auto clipEnd = clip.timelineEnd();

    for (int i = 0; i < numSamples; ++i)
    {
        const auto pos = start + i;

        if (pos < clipStart || pos >= clipEnd)
        {
            gain[i] = 0.0f;
            mask[i] = 0.0f;
            continue;
        }

        const auto o = pos - clipStart;   // 0-based distance from the start
        const auto r = clipEnd - pos;     // 1-based distance to the end

        float g = 1.0f, m = 1.0f;

        if (edges.in > 0 && o < edges.in)
        {
            const float ramp = ((float) o + 0.5f) / (float) edges.in;
            (crossfadeIn ? m : g) *= ramp;
        }

        if (edges.out > 0 && r <= edges.out)
        {
            const float ramp = ((float) r - 0.5f) / (float) edges.out;
            (crossfadeOut ? m : g) *= ramp;
        }

        gain[i] = g;
        mask[i] = m;
    }
}

void mixClip (float* dest, const float* clipAudio, const float* gain, const float* mask, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        const float m = mask[i];

        if (m >= 1.0f)
        {
            dest[i] = clipAudio[i] * gain[i];
        }
        else if (m > 0.0f)
        {
            const float angle = m * juce::MathConstants<float>::halfPi;
            dest[i] = dest[i] * std::cos (angle) + clipAudio[i] * gain[i] * std::sin (angle);
        }
    }
}
} // namespace ts9
