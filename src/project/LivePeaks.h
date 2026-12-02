#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <memory>
#include "project/WaveformPeaks.h"

namespace ts9
{
/** Waveform peaks that grow while a take is being recorded (mono or stereo).

    One thread (the capture writer) calls add() as audio reaches the disk; the UI
    thread reads the peaks with read() to draw the waveform live. The peaks use the
    same 256-sample buckets as WaveformPeaks, so a finished take can hand them
    straight to the waveform cache. */
class LivePeaks
{
public:
    /** Starts from nothing. `numChannels` is 1 or 2. */
    void reset (int numChannels = 1);

    /** One pointer per channel, `numChannels` as given to reset(). */
    void add (const float* const* channels, int numSamples);

    /** Mono convenience. */
    void add (const float* samples, int numSamples);

    /** Calls `fn` with the peaks while holding the lock. Only completed buckets are included. */
    void read (const std::function<void (const WaveformPeaks&)>& fn) const;

    /** A copy of everything so far, with the unfinished last bucket included. */
    std::shared_ptr<const WaveformPeaks> snapshot() const;

private:
    mutable juce::CriticalSection lock;
    WaveformPeaks peaks;
    float accMin[WaveformPeaks::maxChannels] = {}, accMax[WaveformPeaks::maxChannels] = {};
    int accCount = 0;
};
} // namespace ts9
