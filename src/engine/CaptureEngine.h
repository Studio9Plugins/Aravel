#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>
#include "engine/WavWriter.h"
#include "project/LivePeaks.h"

namespace ts9
{
/** Records USB input channels to mono or stereo WAV files, crash-safe.

    A recording is made of "streams": one mono input channel, or two neighbouring input
    channels (left, right) that go into one stereo file.

    Audio thread:  process() copies each active channel into its own lock-free
                   FIFO (no allocation, no locks, no disk access). A stereo stream is
                   one unit: if either FIFO is full, both blocks are dropped, so the
                   two channels never drift apart.
    Writer thread: drains the FIFOs to disk (interleaving a stereo stream) and refreshes
                   the WAV headers about once a second, so a crash loses at most ~1 s of audio.

    Every input channel up to the prepared count has a FIFO, but only the ones
    named in start() are active. If the device delivers fewer channels than a
    requested one (or a null pointer), silence is recorded so the file stays
    aligned with the others.

    The per-channel calls (isChannelActive, pollStatus) take a USB input channel. The waveform
    calls (readLivePeaks, getLivePeaksSnapshot) take the FIRST channel of a stream.

    prepare(), start() and stop() are for the message thread. process() is for
    the audio thread. prepare() must not run while process() is being called. */
class CaptureEngine : private juce::Thread
{
public:
    struct Request
    {
        int inputChannel = 0;   // zero-based USB input channel (the left one of a stereo stream)
        juce::File file;
        int numChannels = 1;    // 1 = mono file, 2 = stereo file (inputChannel and the next one)
    };

    struct ChannelStatus
    {
        bool active = false;
        float peak = 0.0f;           // peak since the last pollStatus() (0..1)
        bool clipped = false;        // latched until the next start()
        bool overrun = false;        // the FIFO was full: audio was dropped
        bool writeFailed = false;    // disk error (full, removed, ...)
        juce::int64 samplesWritten = 0;   // sample frames in the file
    };

    CaptureEngine();
    ~CaptureEngine() override;

    /** Allocates the FIFOs. Stops any recording in progress. Cheap when nothing changed. */
    void prepare (int numChannels, double sampleRate, double fifoSeconds = 3.0);

    /** Opens the files and starts recording. `startSample` is the timeline position of the first recorded
        sample; the audio thread corrects it to the exact position of the first block it records.

        Without a window (the default) everything is recorded while the transport runs. With `windowStart` and
        `windowEnd` (timeline samples, a punch in/out) only that part of the timeline is recorded: the files are
        opened now, recording begins exactly at windowStart and ends at windowEnd, and isWindowFinished() then
        turns true. Returns false (see getLastError()) on failure. */
    bool start (const std::vector<Request>& requests, juce::int64 startSample,
                juce::int64 windowStart = -1, juce::int64 windowEnd = -1);

    /** Blocks until everything is written and the files are closed. Safe to call when idle. */
    void stop();

    bool isRecording() const noexcept             { return recording.load(); }
    juce::int64 getStartSample() const noexcept   { return startSampleValue.load(); }

    /** True once audio is being written (always, without a window; from the punch-in to the punch-out with one). */
    bool isCapturing() const noexcept             { return capturing.load(); }

    /** With a window: the punch-out has been reached, nothing more will be recorded. */
    bool isWindowFinished() const noexcept        { return windowFinished.load(); }
    int getNumChannels() const noexcept           { return (int) channels.size(); }
    /** The channel belongs to a recording that has been started (before a punch-in too). */
    bool isChannelActive (int channel) const noexcept
    {
        return juce::isPositiveAndBelow (channel, (int) channels.size()) && channels[(size_t) channel]->active.load();
    }

    /** The channel is being written right now: playback of that track stays silent only then, so the old
        material is heard during the pre-roll and after the punch-out. */
    bool isChannelCapturing (int channel) const noexcept
    {
        return isChannelActive (channel) && capturing.load();
    }
    const juce::String& getLastError() const noexcept { return lastError; }

    /** Message thread. Calls `fn` with the waveform peaks of the take being recorded in the stream that
        starts at this channel (what has reached the disk so far). The peaks stay locked while `fn` runs,
        so keep it short. */
    void readLivePeaks (int firstChannel, const std::function<void (const WaveformPeaks&)>& fn) const;

    /** The finished peaks of the last take of the stream that starts at this channel (valid until the next start()). */
    std::shared_ptr<const WaveformPeaks> getLivePeaksSnapshot (int firstChannel) const;

    /** Message thread. Returns the channel's status and resets its peak. */
    ChannelStatus pollStatus (int channel);

    /** Input meters. They run all the time (recording or not), for every USB input channel the device delivers.
        pollMeter() returns the peak (0..1) since the last call. The clip indicator stays lit until it is cleared.
        These only touch atomics, so a const engine can be polled by the UI. */
    float pollMeter (int channel) const noexcept;
    bool isMeterClipped (int channel) const noexcept;
    void clearMeterClip (int channel) const noexcept;

    /** Audio thread. `position` is the timeline position of the first sample of this block. Nothing is recorded
        while the transport is not running. (The defaults suit tests: transport running, position 0.) */
    void process (const float* const* inputs, int numInputChannels, int numSamples,
                  juce::int64 position = 0, bool transportRunning = true) noexcept;

private:
    static constexpr int maxStreamChannels = WavWriter::maxChannels;

    struct Channel
    {
        std::vector<float> storage;
        std::unique_ptr<juce::AbstractFifo> fifo;
        WavWriter writer;                       // first channel of a stream only; writer thread while recording
        LivePeaks live;                         // first channel of a stream only (UI reads, writer thread adds)
        int streamFirst = 0;                    // first input channel of the stream this channel belongs to
        int streamCount = 1;                    // channels in that stream (set in start(), before recording)
        std::atomic<bool> active { false };
        std::atomic<float> peak { 0.0f };
        std::atomic<bool> clipped { false };
        std::atomic<bool> overrun { false };
        std::atomic<bool> writeFailed { false };
        std::atomic<juce::int64> written { 0 };
        std::atomic<float> meterPeak { 0.0f };        // input meter, independent of recording
        std::atomic<bool> meterClip { false };
    };

    void run() override;
    bool drainAll();

    std::vector<std::unique_ptr<Channel>> channels;
    double sampleRate = 0.0;
    int fifoCapacity = 0;

    std::atomic<bool> recording { false };
    std::atomic<bool> inCallback { false };
    std::atomic<juce::int64> startSampleValue { 0 };
    std::atomic<bool> gotStartPosition { false };   // the first recorded block has set startSampleValue
    std::atomic<bool> capturing { false };
    std::atomic<bool> windowFinished { false };
    juce::int64 windowStartValue = -1, windowEndValue = -1;   // set before recording starts; -1 = no window
    juce::String lastError;
};
} // namespace ts9
