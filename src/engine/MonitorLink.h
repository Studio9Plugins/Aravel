#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

namespace ts9
{
/** Carries the stereo monitor signal from the mixer's audio callback to the callback of another audio device (the
    computer's speakers, a headset).

    Two devices never run at exactly the same speed, so a plain buffer between them would slowly run empty or full. pull()
    therefore resamples: it watches how much is buffered and reads a tiny bit faster or slower (at most 0.3 %, in practice
    a few hundredths of a percent) to keep that constant. The same resampler converts between different sample rates.

    push() is for one thread (the mixer's callback) and pull() for one other thread (the second device's callback). Neither
    locks nor allocates. Plain computation, with the time passed in, so it is unit tested without devices. */
class MonitorLink
{
public:
    MonitorLink();

    /** Call while pull() cannot run (push() may). Starts again with an empty buffer. */
    void prepare (double sourceSampleRate, double sinkSampleRate);

    /** Adds a block. `now`: seconds on a steady clock, the same one as for pull(). Dropped when nobody pulls. */
    void push (const float* left, const float* right, int numSamples, double now) noexcept;

    /** Fills a block (replacing what is in it). Silent until enough is buffered, and when the source stops. */
    void pull (float* left, float* right, int numSamples, double now) noexcept;

    /** How often the buffer ran empty while the source was running. */
    int getUnderrunCount() const noexcept        { return underruns.load (std::memory_order_relaxed); }
    /** The delay that the link adds, in milliseconds (0 while it is not playing). */
    double getLatencyMs() const noexcept         { return latencyMs.load (std::memory_order_relaxed); }
    /** The current speed correction in parts per million: how much faster the source runs than the sink. */
    double getCorrectionPpm() const noexcept     { return correctionPpm.load (std::memory_order_relaxed); }

    static constexpr int capacity = 1 << 16;     // samples per channel, a power of two (1.4 s at 48 kHz)

private:
    static constexpr int taps = 32, half = taps / 2, phases = 512;
    static constexpr double maxCorrection = 0.003;
    static constexpr double baseMargin = 0.005, marginStep = 0.005, maxMargin = 0.040;   // seconds

    void restart (juce::int64 writtenNow) noexcept;
    void addTail (float* left, float* right, int from, int to) noexcept;

    std::vector<float> buffer[2];

    // Written by push(). `arrival` + time * rate = how many samples have arrived, counting the part of the next block that
    // is still on its way: that moves smoothly, while `written` jumps by a block at a time.
    std::atomic<juce::int64> written { 0 };
    std::atomic<double> arrival { 0.0 };
    std::atomic<int> largestPush { 0 };
    std::atomic<double> sourceRate { 48000.0 };

    // Written by pull(): everything before this index may be overwritten.
    std::atomic<juce::int64> released { 0 };

    // pull() only.
    std::vector<float> table;                    // (phases + 1) filters of `taps` coefficients
    double nominalStep = 1.0, sinkRate = 48000.0;
    bool playing = false, flush = true;
    juce::int64 firstValid = 0;                  // the first sample that may be used after a restart
    juce::int64 readIndex = 0;                   // the position that is read: readIndex + readFraction
    double readFraction = 0.0;
    double smoothedError = 0.0;
    double margin = baseMargin;
    int largestPull = 0;
    float fade = 0.0f, fadeStep = 1.0f;
    float last[2] = { 0.0f, 0.0f };              // the last sample that was played
    float tail[2] = { 0.0f, 0.0f };              // dies away from there when the sound has to stop at once (no click)
    float tailDecay = 0.0f;

    std::atomic<int> underruns { 0 };
    std::atomic<double> latencyMs { 0.0 }, correctionPpm { 0.0 };
};
} // namespace ts9
