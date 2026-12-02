#pragma once
#include <juce_core/juce_core.h>
#include <memory>

namespace ts9
{
/** Minimal mono or stereo, 24-bit PCM WAV writer used for crash-safe recording.

    The header is written at open() with zero sizes, and updateHeader() patches the
    RIFF and data sizes in place. Call updateHeader() about once a second while
    recording: if the app or the machine dies, the file on disk is still a valid
    WAV that holds everything up to the last update. close() does a final update.

    Not thread-safe: use it from one thread (the capture writer thread). */
class WavWriter
{
public:
    static constexpr int maxChannels = 2;

    WavWriter() = default;
    ~WavWriter() { close(); }

    /** Creates (replaces) the file and its parent folder, and writes the header. */
    bool open (const juce::File& file, int sampleRate, int numChannels = 1);

    /** Converts float samples (clamped to -1..1) to 24-bit and appends them. One pointer per channel
        (as many as open() was given); the samples are interleaved in the file.
        Returns false on a write error or when the 4 GB WAV limit would be passed. */
    bool write (const float* const* channels, int numSamples);

    /** Mono convenience. Fails if the file was opened with more than one channel. */
    bool write (const float* samples, int numSamples);

    /** Flushes and patches the sizes in the header. */
    void updateHeader();

    void close();

    bool isOpen() const noexcept                       { return stream != nullptr; }
    int getNumChannels() const noexcept                { return numChannels; }

    /** Number of sample frames written (one frame = one sample per channel). */
    juce::int64 getNumSamplesWritten() const noexcept  { return samplesWritten; }

    static constexpr int headerBytes = 44;

private:
    void writeHeader (juce::uint32 dataBytes);

    std::unique_ptr<juce::FileOutputStream> stream;
    int sampleRate = 48000;
    int numChannels = 1;
    juce::int64 samplesWritten = 0;
};
} // namespace ts9
