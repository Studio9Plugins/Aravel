#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <vector>
#include "dsp/StripSettings.h"
#include "project/Clip.h"
#include "project/Project.h"

namespace ts9::mixdown
{
/** Export of the Main track as a stereo song mixdown (File > Export Main Mix).

    The Main track's comp lane (the clips that play) is rendered exactly as it plays, by the same ClipRenderer and the
    same ChannelStrip as the playback: fades, crossfades, then the Main strip (unless its Channel Strip switch is off).
    The result is converted to the chosen sample rate, rounded to 16 or 24 bits (16-bit with TPDF dither) and written
    as a WAV, MP3 (LAME), FLAC or Ogg Vorbis file. Everything here is plain logic (juce_core,
    juce_audio_basics, juce_audio_formats and the LAME library only), so it is tested without an audio device.

    The render works on a copy of the clips and of the strip settings (`Source`), so the song can be edited while it
    runs. */

constexpr int numOutputChannels = 2;    // Main is stereo on every model
constexpr int blockFrames = 2048;       // frames rendered per step (at most ClipRenderer::maxBlock)

enum class RenderMode
{
    offline,    // as fast as the computer can
    realtime    // paced to the clock: a song of 3 minutes takes 3 minutes
};

/** The file formats of the Export window (its tabs). The numbers are stored in the settings: do not reorder. */
enum class Format
{
    wav = 0,
    mp3 = 1,
    flac = 2,
    oggVorbis = 3
};

constexpr int numFormats = 4;

const char* formatName (Format) noexcept;       // "WAV", "MP3", "FLAC", "Ogg Vorbis"
const char* fileExtension (Format) noexcept;    // ".wav", ".mp3", ".flac", ".ogg"
bool isFormatAvailable (Format) noexcept;       // all four

// ------------------------------------------------------------------------------------------ checks before the dialog
/** What is on the Main track, and whether it can be exported. */
struct MainCheck
{
    bool ok = false;
    juce::String error;                   // why not (when !ok)
    juce::StringArray warnings;           // things to know (clips whose file is missing ...)
    int numClips = 0;                     // clips on the comp lane (what plays)
    int numTakes = 0;
    int missingFiles = 0;                 // clips whose audio file cannot be found
    juce::int64 firstSample = 0;          // extent of the readable clips (timeline samples)
    juce::int64 lastSample = 0;
};

/** Is there anything to export on the Main track? Its comp lane must have at least one clip whose audio file exists. */
MainCheck checkMainTrack (const TrackInfo& mainTrack);

/** The part of the timeline that is exported: [start, end). */
struct ExportRange
{
    bool valid = false;
    juce::String error;
    juce::int64 start = 0;
    juce::int64 end = 0;
    bool hasStartFlag = true;             // the START flag always exists (it sits at 0:00 until moved), so it never counts as missing
    bool hasEndFlag = false;              // a song END flag is set
};

/** From the song flags: START (always set, 0:00 by default) to END; without an END flag up to the end of the
    last readable clip on Main. */
ExportRange resolveRange (juce::int64 songStart, juce::int64 songEnd, const MainCheck& check);

/** Is Main's Channel Strip on, and which modules run in it. */
struct StripStatus
{
    bool enabled = false;                 // false = the Channel Strip switch is off ("Bypass all"): the mix is exported unprocessed
    juce::StringArray activeModules;      // the names of the modules that are switched on
    juce::String summary;                 // one line for the dialog
};

StripStatus describeStrip (const ChannelStripSettings&);

// ------------------------------------------------------------------------------------------ the render
/** What is rendered (a copy: the song can change meanwhile). */
struct Source
{
    std::vector<Clip> clips;              // the Main comp lane
    double sampleRate = 48000.0;          // the project's rate (the clip positions are in these samples)
    ChannelStripSettings strip;           // Main's channel strip
};

/** The FLAC settings (Format::flac). Lossless: 16 or 24 bit (16-bit with dither like WAV), compression level only changes
    the size and the time. JUCE's writer treats level 0 as "default", so the levels offered are 1 (fastest) to 8 (smallest). */
constexpr int minFlacLevel = 1;
constexpr int maxFlacLevel = 8;
constexpr int defaultFlacLevel = 5;

struct FlacOptions
{
    int bitDepth = 24;                    // 16 or 24
    bool dither = true;                   // TPDF dither, only for 16 bits
    int compressionLevel = defaultFlacLevel;
};

/** The Ogg Vorbis settings (Format::oggVorbis): JUCE's quality index 0 to 10 (variable bitrate, quality = index / 10). */
constexpr int maxOggQuality = 10;
constexpr int defaultOggQuality = 6;

struct OggOptions
{
    int quality = defaultOggQuality;      // 0 (about 64 kbps) to 10 (about 500 kbps)
};

/** The bitrate that JUCE names for a quality index (64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 500 kbps). */
int oggTypicalKbps (int quality) noexcept;

/** The MP3 settings (Format::mp3). */
struct Mp3Options
{
    bool vbr = false;                     // false = constant bitrate
    int bitrateKbps = 320;                // CBR: 96, 112, 128, 160, 192, 224, 256 or 320
    int vbrQuality = 2;                   // VBR: 0 (best) to 9 (smallest)
    bool jointStereo = true;              // false = plain stereo
};

struct Options
{
    juce::File file;                      // the file to write (its folder is created when needed)
    Format format = Format::wav;
    double outputRate = 48000.0;          // 44100 or 48000 (any rate with a small ratio to the project rate works)
    int bitDepth = 24;                    // WAV: 16 or 24
    bool dither = true;                   // WAV: TPDF dither, only for 16 bits
    Mp3Options mp3;                       // MP3 (no bit depth, no dither)
    FlacOptions flac;                     // FLAC
    OggOptions ogg;                       // Ogg Vorbis (no bit depth, no dither)
    juce::int64 start = 0;                // first timeline sample that is exported
    juce::int64 end = 0;                  // the sample after the last one that is exported
    RenderMode mode = RenderMode::offline;
};

struct Result
{
    bool ok = false;
    bool cancelled = false;
    juce::String error;
    juce::File file;
    Format format = Format::wav;
    juce::int64 fileBytes = 0;            // size of the finished file
    juce::int64 framesWritten = 0;        // at the output rate
    double durationSeconds = 0.0;
    double peakDb = -200.0;               // highest sample of the exported signal, dBFS (-200 = silence)
    juce::int64 clippedSamples = 0;       // samples above full scale (the file holds them limited to full scale)
    int missingClips = 0;                 // clips whose audio file could not be read (they came out silent)
    double elapsedSeconds = 0.0;
};

/** About how large the file of these options will be for a song of `seconds` (WAV: exact; MP3 CBR: exact apart from the
    few bytes of header; MP3 VBR, Ogg Vorbis: the typical bitrate of the quality; FLAC: about 60 % of the WAV size for
    music; so only a guide). */
juce::int64 estimateFileBytes (const Options&, double seconds);

/** Renders the mixdown on the calling thread. `progress` (optional) gets 0..1; `cancel` (optional) stops it. The file
    is written under a temporary name and only replaces `options.file` when everything went well. */
Result renderMainMix (const Source&, const Options&, std::atomic<double>* progress = nullptr,
                      const std::atomic<bool>* cancel = nullptr);

/** The render on its own thread, for the dialog. The destructor cancels and waits. */
class Job : private juce::Thread
{
public:
    Job (Source sourceToRender, Options optionsToUse);
    ~Job() override;

    void start();
    void cancel() noexcept                { cancelFlag.store (true); }

    bool isFinished() const noexcept      { return finished.load (std::memory_order_acquire); }
    double getProgress() const noexcept   { return progress.load(); }

    /** Valid once isFinished(). */
    const Result& getResult() const noexcept   { return result; }

    const Options& getOptions() const noexcept { return options; }

private:
    void run() override;

    Source source;
    Options options;
    std::atomic<double> progress { 0.0 };
    std::atomic<bool> cancelFlag { false };
    std::atomic<bool> finished { false };
    Result result;
};

// ------------------------------------------------------------------------------------------ building blocks (tested)
/** Streaming sample rate converter: polyphase windowed-sinc (Kaiser), 2 channels at most, about 160 taps, passband to
    roughly 20 kHz, 96 dB stopband. Works for any pair of rates whose reduced ratio has at most 2048 phases
    (44.1 <-> 48 kHz, 88.2 / 96 kHz down to 44.1 / 48 kHz ...); `isValid()` is false for the others. */
class Resampler
{
public:
    Resampler (double inputRate, double outputRate, int numChannels);

    bool isValid() const noexcept         { return valid; }
    bool isPassThrough() const noexcept   { return passThrough; }

    /** Feeds `numIn` frames and appends the output frames that can be computed to `out[channel]`. */
    void process (const float* const* in, int numIn, std::vector<float>* out);

    /** After the last process(): appends the rest, so that the total output is round(total input x ratio) frames. */
    void finish (std::vector<float>* out);

    juce::int64 getTotalInputFrames() const noexcept    { return totalIn; }
    juce::int64 getTotalOutputFrames() const noexcept   { return produced; }

private:
    void produce (std::vector<float>* out, juce::int64 limit);

    int channels = 2;
    bool valid = true;
    bool passThrough = false;
    juce::int64 up = 1, down = 1;          // output = input x up / down
    int halfWidth = 0, taps = 0;
    std::vector<float> coeff;              // up rows of `taps` coefficients
    std::vector<float> history[2];
    juce::int64 historyBase = 0;           // the timeline index of history[c][0]
    juce::int64 totalIn = 0, produced = 0;
};

/** 16 or 24-bit PCM WAV writer for the mixdown (mono or stereo). The sizes in the header are patched by close(). */
class PcmWavWriter
{
public:
    PcmWavWriter() = default;
    ~PcmWavWriter() { close(); }

    bool open (const juce::File&, int sampleRate, int numChannels, int bitDepth);

    /** `samples` are interleaved, already rounded to the bit depth (the values -32768..32767 for 16 bits, -8388608..8388607
        for 24). Returns false on a write error or when the 4 GB WAV limit would be passed. */
    bool write (const juce::int32* samples, int numFrames);

    /** Patches the header and closes the file. False when it was not open or the file could not be completed. */
    bool close();

    bool isOpen() const noexcept                    { return stream != nullptr; }
    juce::int64 getFramesWritten() const noexcept   { return frames; }

private:
    std::unique_ptr<juce::FileOutputStream> stream;
    int channels = 2, bits = 24;
    juce::int64 frames = 0;
    bool failed = false;
    std::vector<juce::uint8> bytes;
};
} // namespace ts9::mixdown
