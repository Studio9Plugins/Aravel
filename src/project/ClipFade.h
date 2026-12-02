#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "project/Clip.h"

namespace ts9
{
/** Where two clips overlap on a track, the later clip crossfades in (and out) over at least this long. */
constexpr double minCrossfadeSeconds = 0.010;

juce::int64 minCrossfadeSamples (double sampleRate) noexcept;

/** Keeps the fades inside the clip: the fade-in first, then the fade-out in what is left. */
Clip clampFades (const Clip& clip);

/** Sets a fade length (samples). The result is limited to what the clip has room for next to the other fade. */
Clip withFadeIn (const Clip& clip, juce::int64 requestedSamples);
Clip withFadeOut (const Clip& clip, juce::int64 requestedSamples);

/** True when an earlier clip in the list is still playing under the start / end edge of clips[index].
    Those edges crossfade with the clip underneath instead of fading to silence. */
bool needsCrossfadeIn (const std::vector<Clip>& clips, size_t index) noexcept;
bool needsCrossfadeOut (const std::vector<Clip>& clips, size_t index) noexcept;

struct EdgeLengths { juce::int64 in = 0; juce::int64 out = 0; };

/** The ramp length at each edge in samples: the user's fade, or at least `minCrossfade` on a crossfading edge.
    The two ramps never overlap: if they would, both are shortened in proportion. */
EdgeLengths effectiveEdgeLengths (const Clip& clip, bool crossfadeIn, bool crossfadeOut, juce::int64 minCrossfade) noexcept;

/** Fills `gain` and `mask` for the timeline samples [start, start + numSamples).
    gain: level of the clip's audio (the linear fades on edges that do not crossfade).
    mask: how much the clip replaces what is underneath: 1 in the body, a 0..1 ramp on a crossfading edge,
          0 outside the clip. */
void computeClipGains (const Clip& clip, bool crossfadeIn, bool crossfadeOut, juce::int64 minCrossfade,
                       juce::int64 start, int numSamples, float* gain, float* mask) noexcept;

/** Mixes one clip into `dest`: dest = dest * cos(mask) + clip * gain * sin(mask) (equal power),
    so mask 1 replaces what is underneath and mask 0 leaves it alone. */
void mixClip (float* dest, const float* clipAudio, const float* gain, const float* mask, int numSamples) noexcept;
} // namespace ts9
