#pragma once
#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace ts9
{
/** MP3 encoder for the mixdown export: a thin wrapper around LAME (libmp3lame, statically linked, see cmake/Lame.cmake).

    Stereo only (Main is stereo on every model). The audio is given as floats in -1..1 (values outside are limited, not
    wrapped), already at the sample rate of the file: LAME does no sample rate conversion here. The stream is written to
    the file as it is produced. close() flushes the encoder and rewrites the first frame with the Xing / Info header
    (frame count, quality, encoder delay and padding), which is what lets players start and end the song without a gap.

    No ID3 tags yet (planned: LAME's id3tag_* functions; the Info header then has to be rewritten after the ID3v2 tag,
    not at position 0).

    Not thread-safe: use one object from one thread. Plain logic (juce_core only; lame.h is only included in the .cpp). */
class Mp3Encoder
{
public:
    static constexpr int numChannels = 2;

    struct Settings
    {
        int sampleRate = 48000;       // 32000, 44100 or 48000
        bool vbr = false;             // false = constant bitrate, true = variable bitrate
        int bitrateKbps = 320;        // CBR: one of validBitrates()
        int vbrQuality = 2;           // VBR: 0 (best, largest) to 9 (smallest)
        bool jointStereo = true;      // false = plain stereo
        int algorithmQuality = 2;     // LAME's -q: 0 (best, slowest) to 9; 2 is near best, fast enough for a song
    };

    Mp3Encoder();
    ~Mp3Encoder();

    /** The CBR bitrates of MPEG-1 Layer III that are offered: 96 ... 320. */
    static const std::vector<int>& validBitrates();
    static bool isValidBitrate (int kbps);
    static bool isValidSampleRate (int rate) noexcept   { return rate == 32000 || rate == 44100 || rate == 48000; }

    /** Typical average bitrate of a VBR quality (0..9) for music, from LAME's documentation (for size estimates only). */
    static int typicalVbrKbps (int vbrQuality);

    static juce::String getLameVersion();

    /** Creates (replaces) the file and prepares the encoder. On failure `error` says why. */
    bool open (const juce::File& file, const Settings&, juce::String& error);

    /** Encodes `numFrames` frames and writes them. False on an encoder or a write error. */
    bool write (const float* left, const float* right, int numFrames);

    /** Flushes the encoder, writes the Info header into the first frame and closes the file. False when anything failed. */
    bool close();

    bool isOpen() const noexcept;
    juce::int64 getBytesWritten() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mp3Encoder)
};
} // namespace ts9
