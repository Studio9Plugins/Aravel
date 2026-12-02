#pragma once
#include <juce_core/juce_core.h>
#include "project/Clip.h"

namespace ts9
{
/** The most takes a track keeps (a placeholder for the "Max takes per track" setting). */
constexpr int maxTakesPerTrack = 16;

/** One recording pass on a track: the whole recorded audio as one clip (after the latency shift). The comp lane
    (the track's clips, which are what plays) is made from takes by swiping over a take lane, or by recording. */
struct Take
{
    int number = 0;          // Take 1, Take 2 ... (never reused on a track)
    juce::String name;
    Clip clip;               // the recorded region on the timeline; no fades

    bool operator== (const Take& other) const
    {
        return number == other.number && name == other.name && clip == other.clip;
    }

    bool operator!= (const Take& other) const   { return ! (*this == other); }
};
} // namespace ts9
