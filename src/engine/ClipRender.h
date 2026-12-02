#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <map>
#include <memory>
#include <vector>
#include "project/Clip.h"

namespace ts9
{
/** Renders a track's clips, as they play: later clips on top, fades, crossfades where clips overlap, and the
    conversion of each file to the track's channels (dual mono, stereo to mono mix). Used by the playback reader
    thread and by Merge Clips. Not thread-safe: one thread uses an instance. */
class ClipRenderer
{
public:
    static constexpr int maxBlock = 8192;
    static constexpr int maxChannels = 2;

    ClipRenderer();

    void setSampleRate (double rate) noexcept   { sampleRate = rate; }

    /** Forget the open files (they may have changed). */
    void clearReaders()                         { readers.clear(); }

    /** Renders `numSamples` (at most maxBlock) of the timeline from `start` into `dest` (`numChannels` channels,
        which are cleared first). Returns how many clips could not be read (missing or damaged files). */
    int render (const std::vector<Clip>& clips, int numChannels, juce::int64 start, int numSamples, float* const* dest);

private:
    juce::AudioFormatReader* getReader (const juce::File&);

    double sampleRate = 48000.0;
    juce::AudioFormatManager formatManager;
    std::map<juce::String, std::unique_ptr<juce::AudioFormatReader>> readers;
    std::vector<float> clipTmp;                 // one clip's audio; channel c starts at c * maxBlock
    std::vector<float> gainBuf, maskBuf;        // that clip's gain and crossfade mask (the same for both channels)
};

struct MergeResult
{
    bool ok = false;
    juce::String error;
    Clip clip;                  // the merged clip: the new file, from the first clip's start to the last clip's end
    int missingClips = 0;       // clips whose audio file could not be read (they came out silent)
};

/** Renders all the clips of a track into one new WAV file (`trackChannels` channels, 24-bit), exactly as they play. */
MergeResult mergeClipsToFile (const std::vector<Clip>& clips, int trackChannels, double sampleRate, const juce::File& file);
} // namespace ts9
