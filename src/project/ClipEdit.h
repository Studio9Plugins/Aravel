#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "project/Clip.h"
#include "project/Tempo.h"

namespace ts9
{
/** No clip is ever made shorter than this. */
constexpr juce::int64 minClipSamples = 64;

/** Where a clip that started at `originalStart` (samples) ends up after being dragged
    by `deltaSeconds`: the new start is snapped to the grid and never before 0. */
juce::int64 movedClipStart (juce::int64 originalStart, double deltaSeconds, double sampleRate,
                            const Tempo& tempo, SnapValue snap);
/** Snaps a timeline position (samples) to the grid; never before 0. */
juce::int64 snapToSamples (juce::int64 position, double sampleRate, const Tempo& tempo, SnapValue snap);

/** A copy of `source` (same file, offset, length) placed at `position` on the timeline.
    The position is never before 0. */
Clip pastedClip (const Clip& source, juce::int64 position);

/** A copy of `source` placed directly after its end. */
Clip duplicatedClip (const Clip& source);

/** How an audio file is turned into the channels of the track its clip sits on. A clip can go on any track:
    a mono file on a stereo track plays the same audio on both channels (dual mono), and a stereo file on a
    mono track plays the mix of its two channels. The file is never changed. */
enum class ChannelConversion { none, dualMono, mixToMono };

ChannelConversion getChannelConversion (int fileChannels, int trackChannels);

/** The part of `take` between `from` and `to` (timeline samples) as a clip, limited to the take's own extent and
    without fades. Returns false when nothing (or less than minClipSamples) is left. */
bool takeSegment (const Clip& take, juce::int64 from, juce::int64 to, Clip& out);

/** Puts `segment` on top of the comp lane. The clips underneath are cut away over the segment, except for
    `crossfadeSamples` at each end of it, so the segment crossfades with what was there (an overlap of the
    clips is what makes a crossfade). The segment is the last clip of the result. */
std::vector<Clip> insertCompSegment (const std::vector<Clip>& comp, const Clip& segment, juce::int64 crossfadeSamples);

/** Where the playhead returns to after a punch, and where a punch starts to play from at the earliest: the
    pre-roll position, `preRollSamples` before the punch-in (never before 0). */
juce::int64 punchPreRollPosition (juce::int64 punchIn, juce::int64 preRollSamples);

/** Where a punch recording starts to play: from `current` when that is before the punch-in (the user placed the
    playhead earlier, so the lead-in is longer or shorter than the pre-roll), otherwise from the pre-roll position. */
juce::int64 punchPlayStart (juce::int64 current, juce::int64 punchIn, juce::int64 preRollSamples);

/** Splits `clip` at `position` into two clips that together play exactly the same audio.
    Returns false (and changes nothing) if the position is not inside the clip. */
bool splitClip (const Clip& clip, juce::int64 position, Clip& first, Clip& second);

/** Moves the clip's start edge to `requestedStart`, keeping the audio where it is.
    The result is limited to the start of the file and to the clip's end. */
Clip trimClipStart (const Clip& clip, juce::int64 requestedStart);

/** Moves the clip's end edge to `requestedEnd`. The result is limited to the end of the file
    (when it is known) and to the clip's start. */
Clip trimClipEnd (const Clip& clip, juce::int64 requestedEnd);
} // namespace ts9
