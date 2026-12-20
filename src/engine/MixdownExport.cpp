#include "engine/MixdownExport.h"
#include "dsp/ChannelStrip.h"
#include "engine/ClipRender.h"
#include "engine/Mp3Encoder.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <numeric>

namespace ts9::mixdown
{
static_assert (blockFrames <= ClipRenderer::maxBlock, "the renderer must take a whole block");

// =========================================================================================================
// Checks before the dialog
// =========================================================================================================
MainCheck checkMainTrack (const TrackInfo& main)
{
    MainCheck check;
    check.numClips = (int) main.clips.size();
    check.numTakes = (int) main.takes.size();

    if (main.clips.empty())
    {
        check.error = check.numTakes > 0
            ? "The Main track has takes, but no clip on its main lane, so nothing plays there. "
              "Open the Takes lanes and press Use Take on the one you want to export."
            : "The Main track is empty. Record the mixer's Main mix onto it (arm Main) or paste a clip there first.";
        return check;
    }

    bool any = false;

    for (const auto& clip : main.clips)
    {
        if (clip.length <= 0)
            continue;

        if (! clip.file.existsAsFile())
        {
            ++check.missingFiles;
            continue;
        }

        if (! any)
        {
            check.firstSample = clip.timelineStart;
            check.lastSample = clip.timelineEnd();
            any = true;
        }
        else
        {
            check.firstSample = juce::jmin (check.firstSample, clip.timelineStart);
            check.lastSample = juce::jmax (check.lastSample, clip.timelineEnd());
        }
    }

    if (! any)
    {
        check.error = check.missingFiles > 0
            ? "None of the audio files of the clips on the Main track can be found (they were moved or deleted), so there is nothing to export."
            : "The clips on the Main track are empty.";
        return check;
    }

    if (check.missingFiles > 0)
        check.warnings.add (juce::String (check.missingFiles) + (check.missingFiles == 1 ? " clip" : " clips")
                            + " on the Main track point to audio files that cannot be found: "
                            + (check.missingFiles == 1 ? "it" : "they") + " will be silent in the export.");

    check.ok = true;
    return check;
}

ExportRange resolveRange (juce::int64 songStart, juce::int64 songEnd, const MainCheck& check)
{
    ExportRange range;
    range.start = juce::jmax ((juce::int64) 0, songStart);
    range.hasStartFlag = true;   // the START flag is always there (0:00 by default)
    range.hasEndFlag = songEnd >= 0;
    range.end = range.hasEndFlag ? songEnd : check.lastSample;

    if (range.end <= range.start)
    {
        range.error = range.hasEndFlag ? "The song END flag is not after the song START flag, so there is nothing to export."
                                       : "The Main track ends before the song START flag, so there is nothing to export.";
        return range;
    }

    if (check.ok && (check.lastSample <= range.start || check.firstSample >= range.end))
    {
        range.error = "There is no Main audio between the song START and END flags.";
        return range;
    }

    range.valid = true;
    return range;
}

StripStatus describeStrip (const ChannelStripSettings& settings)
{
    static const char* const names[numStripModules] = { "Tape Saturation", "Gain", "Gate/Expander", "Compressor", "5 Band EQ", "Limiter" };

    StripStatus status;

    if (settings.bypassAll)
    {
        status.enabled = false;
        status.summary = "DISABLED (the Channel Strip switch is off): Main is exported as recorded, with no processing";
        return status;
    }

    status.enabled = true;

    for (size_t i = 0; i < settings.enabled.size() && i < (size_t) numStripModules; ++i)
        if (settings.enabled[i])
            status.activeModules.add (names[i]);

    status.summary = status.activeModules.isEmpty()
                       ? juce::String ("ENABLED, but every module is switched off: Main is exported unprocessed")
                       : "ENABLED: " + status.activeModules.joinIntoString (", ");
    return status;
}

// =========================================================================================================
// Sample rate conversion
// =========================================================================================================
namespace
{
double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    const double q = x * x * 0.25;

    for (int k = 1; k < 300; ++k)
    {
        term *= q / ((double) k * (double) k);
        sum += term;

        if (term < sum * 1e-17)
            break;
    }

    return sum;
}
} // namespace

Resampler::Resampler (double inputRate, double outputRate, int numChannels)
    : channels (juce::jlimit (1, 2, numChannels))
{
    const auto in = (juce::int64) std::llround (inputRate);
    const auto out = (juce::int64) std::llround (outputRate);

    if (in <= 0 || out <= 0)
    {
        valid = false;
        return;
    }

    const auto divisor = std::gcd (in, out);
    up = out / divisor;
    down = in / divisor;

    if (up == down)
    {
        passThrough = true;
        return;
    }

    if (up > 2048)
    {
        valid = false;
        return;
    }

    // The low-pass sits just below the lower of the two Nyquist frequencies (cutoff in cycles per input sample).
    const double ratio = (double) up / (double) down;
    const double cutoff = juce::jmax (0.05, 0.5 * juce::jmin (1.0, ratio) - 0.02);
    halfWidth = (int) std::ceil (70.0 / (2.0 * cutoff));
    taps = 2 * halfWidth;

    const double pi = juce::MathConstants<double>::pi;
    const double beta = 9.6;                       // Kaiser window, about 96 dB of stopband
    const double i0Beta = besselI0 (beta);

    coeff.assign ((size_t) up * (size_t) taps, 0.0f);
    std::vector<double> row ((size_t) taps, 0.0);

    for (juce::int64 phase = 0; phase < up; ++phase)
    {
        const double fraction = (double) phase / (double) up;
        double sum = 0.0;

        for (int k = 0; k < taps; ++k)
        {
            const int j = k - halfWidth + 1;        // the input sample i0 + j
            const double tau = fraction - (double) j;
            const double u = tau / (double) halfWidth;
            double h = 0.0;

            if (std::abs (u) < 1.0)
            {
                const double x = 2.0 * cutoff * tau;
                const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
                h = 2.0 * cutoff * sinc * besselI0 (beta * std::sqrt (1.0 - u * u)) / i0Beta;
            }

            row[(size_t) k] = h;
            sum += h;
        }

        const double norm = std::abs (sum) > 1e-12 ? 1.0 / sum : 1.0;   // unity gain at DC for every phase

        for (int k = 0; k < taps; ++k)
            coeff[(size_t) phase * (size_t) taps + (size_t) k] = (float) (row[(size_t) k] * norm);
    }

    for (int c = 0; c < channels; ++c)
        history[c].assign ((size_t) halfWidth, 0.0f);   // the signal before the start is silence

    historyBase = -(juce::int64) halfWidth;
}

void Resampler::process (const float* const* in, int numIn, std::vector<float>* out)
{
    if (numIn <= 0)
        return;

    totalIn += numIn;

    if (passThrough)
    {
        for (int c = 0; c < channels; ++c)
            out[c].insert (out[c].end(), in[c], in[c] + numIn);

        produced += numIn;
        return;
    }

    if (! valid)
        return;

    for (int c = 0; c < channels; ++c)
    {
        history[c].insert (history[c].end(), in[c], in[c] + numIn);
        out[c].reserve (out[c].size() + (size_t) ((double) numIn * (double) up / (double) down) + 8);
    }

    produce (out, -1);
}

void Resampler::finish (std::vector<float>* out)
{
    if (passThrough || ! valid)
        return;

    const juce::int64 target = (totalIn * up + down / 2) / down;

    if (target <= produced)
        return;

    // Zeros after the end, so that the last samples are computed with the tail of the filter.
    const juce::int64 lastI0 = ((target - 1) * down) / up;
    const juce::int64 inputEnd = historyBase + (juce::int64) history[0].size();
    const juce::int64 needed = lastI0 + halfWidth + 1 - inputEnd;

    if (needed > 0)
        for (int c = 0; c < channels; ++c)
            history[c].insert (history[c].end(), (size_t) needed, 0.0f);

    produce (out, target);
}

void Resampler::produce (std::vector<float>* out, juce::int64 limit)
{
    const juce::int64 inputEnd = historyBase + (juce::int64) history[0].size();

    for (;;)
    {
        if (limit >= 0 && produced >= limit)
            break;

        const juce::int64 position = produced * down;
        const juce::int64 i0 = position / up;
        const int phase = (int) (position % up);

        if (i0 + halfWidth >= inputEnd)     // the filter needs input that has not arrived yet
            break;

        const float* h = coeff.data() + (size_t) phase * (size_t) taps;
        const auto offset = (size_t) (i0 - halfWidth + 1 - historyBase);

        for (int c = 0; c < channels; ++c)
        {
            const float* x = history[c].data() + offset;
            double acc = 0.0;

            for (int k = 0; k < taps; ++k)
                acc += (double) x[k] * (double) h[k];

            out[c].push_back ((float) acc);
        }

        ++produced;
    }

    // Forget the input that no later output needs.
    const juce::int64 nextI0 = (produced * down) / up;
    const juce::int64 drop = (nextI0 - halfWidth + 1) - historyBase;

    if (drop > 0)
    {
        const auto count = (size_t) juce::jmin (drop, (juce::int64) history[0].size());

        for (int c = 0; c < channels; ++c)
            history[c].erase (history[c].begin(), history[c].begin() + (std::ptrdiff_t) count);

        historyBase += (juce::int64) count;
    }
}

// =========================================================================================================
// 16 / 24-bit WAV file
// =========================================================================================================
bool PcmWavWriter::open (const juce::File& file, int sampleRate, int numChannels, int bitDepth)
{
    close();
    frames = 0;
    failed = false;

    if (sampleRate <= 0 || (numChannels != 1 && numChannels != 2) || (bitDepth != 16 && bitDepth != 24))
        return false;

    channels = numChannels;
    bits = bitDepth;

    file.getParentDirectory().createDirectory();
    file.deleteFile();   // a FileOutputStream appends to an existing file

    auto s = std::make_unique<juce::FileOutputStream> (file);

    if (s->failedToOpen())
        return false;

    const int blockAlign = numChannels * bitDepth / 8;

    bool ok = s->write ("RIFF", 4);
    ok = s->writeInt (0) && ok;                       // patched by close()
    ok = s->write ("WAVE", 4) && ok;
    ok = s->write ("fmt ", 4) && ok;
    ok = s->writeInt (16) && ok;
    ok = s->writeShort (1) && ok;                     // PCM
    ok = s->writeShort ((short) numChannels) && ok;
    ok = s->writeInt (sampleRate) && ok;
    ok = s->writeInt (sampleRate * blockAlign) && ok;
    ok = s->writeShort ((short) blockAlign) && ok;
    ok = s->writeShort ((short) bitDepth) && ok;
    ok = s->write ("data", 4) && ok;
    ok = s->writeInt (0) && ok;                       // patched by close()

    if (! ok)
        return false;

    stream = std::move (s);
    return true;
}

bool PcmWavWriter::write (const juce::int32* samples, int numFrames)
{
    if (stream == nullptr || failed)
        return false;

    if (numFrames <= 0)
        return true;

    const int bytesPerSample = bits / 8;
    const juce::int64 add = (juce::int64) numFrames * channels * bytesPerSample;
    const juce::int64 already = frames * channels * bytesPerSample;

    if (already + add > (juce::int64) 0xFFFFFFFFLL - 36)    // the 4 GB limit of a WAV file
    {
        failed = true;
        return false;
    }

    bytes.resize ((size_t) add);
    auto* p = bytes.data();
    const int count = numFrames * channels;

    for (int i = 0; i < count; ++i)
    {
        const auto u = (juce::uint32) samples[i];
        *p++ = (juce::uint8) (u & 0xff);
        *p++ = (juce::uint8) ((u >> 8) & 0xff);

        if (bytesPerSample == 3)
            *p++ = (juce::uint8) ((u >> 16) & 0xff);
    }

    if (! stream->write (bytes.data(), bytes.size()))
    {
        failed = true;
        return false;
    }

    frames += numFrames;
    return true;
}

bool PcmWavWriter::close()
{
    if (stream == nullptr)
        return false;

    const auto dataBytes = (juce::uint32) (frames * channels * (bits / 8));
    bool ok = ! failed;

    stream->flush();

    if (ok)
    {
        ok = stream->setPosition (4) && stream->writeInt ((int) (36u + dataBytes));
        ok = ok && stream->setPosition (40) && stream->writeInt ((int) dataBytes);
    }

    stream->flush();
    stream.reset();
    return ok;
}

// =========================================================================================================
// The render
// =========================================================================================================
namespace
{
/** Where the converted frames end up: the WAV writer or an encoder. It gets planar stereo floats exactly as they come
    out of the resampler (not limited); each sink does its own rounding / limiting. */
class Sink
{
public:
    virtual ~Sink() = default;
    virtual bool open (const juce::File& file, int sampleRate, juce::String& error) = 0;
    virtual bool write (const float* const* planar, int numFrames) = 0;
    virtual bool close() = 0;
};

/** Rounds floats to integer samples of 16 or 24 bits (16-bit with TPDF dither): shared by the WAV and FLAC sinks. */
class Quantiser
{
public:
    Quantiser (int bitDepth, bool ditherOn)
        : dither (ditherOn && bitDepth == 16), scale ((double) (1 << (bitDepth - 1)))
    {
    }

    /** The sample as an integer in the range of the bit depth (not shifted). */
    juce::int32 quantise (float in, int channel) noexcept
    {
        double v = (double) in;

        if (! std::isfinite (v))
            v = 0.0;

        double s = v * scale;

        if (dither)
            s += random01 (channel) - random01 (channel);   // triangular, +/- 1 LSB

        s = std::floor (s + 0.5);
        s = juce::jlimit (-scale, scale - 1.0, s);
        return (juce::int32) s;
    }

private:
    double random01 (int channel) noexcept
    {
        auto x = rng[channel];
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rng[channel] = x;
        return (double) (x >> 8) * (1.0 / 16777216.0);
    }

    const bool dither;
    const double scale;
    juce::uint32 rng[numOutputChannels] = { 0x1234567u, 0x9e3779b9u };
};

/** 16 or 24-bit PCM WAV: rounding (16 bits with TPDF dither) and the file. */
class WavSink : public Sink
{
public:
    WavSink (int bitDepth, bool ditherOn) : bits (bitDepth), quantiser (bitDepth, ditherOn) {}

    bool open (const juce::File& file, int sampleRate, juce::String&) override
    {
        return writer.open (file, sampleRate, numOutputChannels, bits);
    }

    bool write (const float* const* in, int numFrames) override
    {
        interleaved.resize ((size_t) numFrames * numOutputChannels);

        for (int i = 0; i < numFrames; ++i)
            for (int c = 0; c < numOutputChannels; ++c)
                interleaved[(size_t) (i * numOutputChannels + c)] = quantiser.quantise (in[c][i], c);

        return writer.write (interleaved.data(), numFrames);
    }

    bool close() override   { return writer.close(); }

private:
    PcmWavWriter writer;
    const int bits;
    Quantiser quantiser;
    std::vector<juce::int32> interleaved;
};

/** Opens `file` for writing from the start (an existing file is emptied). Null and `error` set when it cannot be created. */
std::unique_ptr<juce::FileOutputStream> openOutputStream (const juce::File& file, juce::String& error)
{
    auto stream = std::make_unique<juce::FileOutputStream> (file);

    if (stream->failedToOpen())
    {
        error = "The file cannot be created: " + stream->getStatus().getErrorMessage();
        return nullptr;
    }

    stream->setPosition (0);
    stream->truncate();
    return stream;
}

/** FLAC through JUCE's FlacAudioFormat (libFLAC): the samples are rounded like WAV (16 bits with dither), so a 24-bit
    FLAC holds exactly what the 24-bit WAV would hold. The writer finishes the file when it is deleted. */
class FlacSink : public Sink
{
public:
    explicit FlacSink (const FlacOptions& optionsToUse)
        : options (optionsToUse), quantiser (optionsToUse.bitDepth, optionsToUse.dither)
    {
    }

    bool open (const juce::File& file, int sampleRate, juce::String& error) override
    {
        target = file;
        auto file_stream = openOutputStream (file, error);

        if (file_stream == nullptr)
            return false;

        stream = file_stream.get();
        std::unique_ptr<juce::OutputStream> out (std::move (file_stream));

        juce::FlacAudioFormat format;
        writer = format.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate ((double) sampleRate)
                                                                              .withNumChannels (numOutputChannels)
                                                                              .withBitsPerSample (options.bitDepth)
                                                                              .withQualityOptionIndex (options.compressionLevel));

        if (writer == nullptr)
        {
            stream = nullptr;
            error = "The FLAC encoder could not be started.";
            return false;
        }

        return true;
    }

    bool write (const float* const* in, int numFrames) override
    {
        if (writer == nullptr || (stream != nullptr && stream->getStatus().failed()))
            return false;

        ints.resize ((size_t) numFrames * numOutputChannels);
        const int shift = 32 - options.bitDepth;   // JUCE's writer wants the samples left-justified in 32 bits

        for (int c = 0; c < numOutputChannels; ++c)
            for (int i = 0; i < numFrames; ++i)
                ints[(size_t) c * (size_t) numFrames + (size_t) i]
                    = (juce::int32) ((juce::uint32) quantiser.quantise (in[c][i], c) << shift);

        const int* channels[numOutputChannels + 1] = { ints.data(), ints.data() + numFrames, nullptr };
        return writer->write (channels, numFrames);
    }

    bool close() override
    {
        if (writer == nullptr)
            return false;

        const bool streamOk = stream == nullptr || ! stream->getStatus().failed();
        writer.reset();   // finishes the FLAC stream (and writes its header) and closes the file
        stream = nullptr;
        return streamOk && target.getSize() > 0;
    }

private:
    FlacOptions options;
    Quantiser quantiser;
    juce::File target;
    juce::FileOutputStream* stream = nullptr;   // owned by the writer
    std::unique_ptr<juce::AudioFormatWriter> writer;
    std::vector<juce::int32> ints;
};

/** Ogg Vorbis through JUCE's OggVorbisAudioFormat (libvorbis, variable bitrate). The floats are limited to +/-1; no dither. */
class OggSink : public Sink
{
public:
    explicit OggSink (const OggOptions& optionsToUse) : options (optionsToUse) {}

    bool open (const juce::File& file, int sampleRate, juce::String& error) override
    {
        target = file;
        auto file_stream = openOutputStream (file, error);

        if (file_stream == nullptr)
            return false;

        stream = file_stream.get();
        std::unique_ptr<juce::OutputStream> out (std::move (file_stream));

        juce::OggVorbisAudioFormat format;
        writer = format.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate ((double) sampleRate)
                                                                              .withNumChannels (numOutputChannels)
                                                                              .withBitsPerSample (32)
                                                                              .withQualityOptionIndex (options.quality));

        if (writer == nullptr)
        {
            stream = nullptr;
            error = "The Ogg Vorbis encoder could not be started.";
            return false;
        }

        return true;
    }

    bool write (const float* const* in, int numFrames) override
    {
        if (writer == nullptr || (stream != nullptr && stream->getStatus().failed()))
            return false;

        for (int c = 0; c < numOutputChannels; ++c)
        {
            limited[c].resize ((size_t) numFrames);

            for (int i = 0; i < numFrames; ++i)
            {
                const float v = in[c][i];
                limited[c][(size_t) i] = std::isfinite (v) ? juce::jlimit (-1.0f, 1.0f, v) : 0.0f;
            }
        }

        const float* channels[numOutputChannels] = { limited[0].data(), limited[1].data() };
        return writer->writeFromFloatArrays (channels, numOutputChannels, numFrames);
    }

    bool close() override
    {
        if (writer == nullptr)
            return false;

        const bool streamOk = stream == nullptr || ! stream->getStatus().failed();
        writer.reset();   // writes the end of the Ogg stream and closes the file
        stream = nullptr;
        return streamOk && target.getSize() > 0;
    }

private:
    OggOptions options;
    juce::File target;
    juce::FileOutputStream* stream = nullptr;   // owned by the writer
    std::unique_ptr<juce::AudioFormatWriter> writer;
    std::vector<float> limited[numOutputChannels];
};

/** MP3 through LAME. The floats go to the encoder as they are (it limits them to full scale); no dither. */
class Mp3Sink : public Sink
{
public:
    explicit Mp3Sink (const Mp3Options& optionsToUse) : options (optionsToUse) {}

    bool open (const juce::File& file, int sampleRate, juce::String& error) override
    {
        Mp3Encoder::Settings settings;
        settings.sampleRate = sampleRate;
        settings.vbr = options.vbr;
        settings.bitrateKbps = options.bitrateKbps;
        settings.vbrQuality = options.vbrQuality;
        settings.jointStereo = options.jointStereo;
        return encoder.open (file, settings, error);
    }

    bool write (const float* const* in, int numFrames) override   { return encoder.write (in[0], in[1], numFrames); }
    bool close() override                                         { return encoder.close(); }

private:
    Mp3Options options;
    Mp3Encoder encoder;
};

/** The end of the chain: sample rate conversion, the measuring of the level, and the sink. */
class OutputStage
{
public:
    OutputStage (double inputRate, double outputRate, Sink& sinkToUse)
        : sink (sinkToUse), resampler (inputRate, outputRate, numOutputChannels)
    {
    }

    bool isValid() const noexcept   { return resampler.isValid(); }

    bool push (const float* const* in, int numFrames)
    {
        if (resampler.isPassThrough())
            return deliver (in, numFrames);

        for (auto& v : resampled)
            v.clear();

        resampler.process (in, numFrames, resampled);
        return deliverResampled();
    }

    bool finish()
    {
        if (resampler.isPassThrough())
            return true;

        for (auto& v : resampled)
            v.clear();

        resampler.finish (resampled);
        return deliverResampled();
    }

    double peak = 0.0;                  // linear, of the signal that is written
    juce::int64 clipped = 0;            // samples above full scale
    juce::int64 frames = 0;             // frames written

private:
    bool deliverResampled()
    {
        if (resampled[0].empty())
            return true;

        const float* channels[numOutputChannels] = { resampled[0].data(), resampled[1].data() };
        return deliver (channels, (int) resampled[0].size());
    }

    bool deliver (const float* const* in, int numFrames)
    {
        for (int i = 0; i < numFrames; ++i)
        {
            for (int c = 0; c < numOutputChannels; ++c)
            {
                double v = (double) in[c][i];

                if (! std::isfinite (v))
                    v = 0.0;

                const double a = std::abs (v);

                if (a > peak)
                    peak = a;

                if (a > 1.0)
                    ++clipped;
            }
        }

        frames += numFrames;
        return sink.write (in, numFrames);
    }

    Sink& sink;
    Resampler resampler;
    std::vector<float> resampled[numOutputChannels];
};
} // namespace

const char* formatName (Format format) noexcept
{
    switch (format)
    {
        case Format::wav:       return "WAV";
        case Format::mp3:       return "MP3";
        case Format::flac:      return "FLAC";
        case Format::oggVorbis: return "Ogg Vorbis";
    }

    return "";
}

const char* fileExtension (Format format) noexcept
{
    switch (format)
    {
        case Format::wav:       return ".wav";
        case Format::mp3:       return ".mp3";
        case Format::flac:      return ".flac";
        case Format::oggVorbis: return ".ogg";
    }

    return "";
}

bool isFormatAvailable (Format) noexcept
{
    return true;
}

int oggTypicalKbps (int quality) noexcept
{
    static const int kbps[11] = { 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 500 };
    return kbps[juce::jlimit (0, maxOggQuality, quality)];
}

juce::int64 estimateFileBytes (const Options& options, double seconds)
{
    seconds = juce::jmax (0.0, seconds);

    if (options.format == Format::mp3)
    {
        const double kbps = options.mp3.vbr ? (double) Mp3Encoder::typicalVbrKbps (options.mp3.vbrQuality)
                                            : (double) options.mp3.bitrateKbps;
        return (juce::int64) (seconds * kbps * 125.0);   // kbps x 1000 / 8 bytes per second
    }

    if (options.format == Format::oggVorbis)
        return (juce::int64) (seconds * (double) oggTypicalKbps (options.ogg.quality) * 125.0);

    if (options.format == Format::flac)
        return (juce::int64) (seconds * options.outputRate * numOutputChannels * (options.flac.bitDepth / 8) * 0.6);

    return (juce::int64) (seconds * options.outputRate * numOutputChannels * (options.bitDepth / 8)) + 44;
}

Result renderMainMix (const Source& source, const Options& options, std::atomic<double>* progress, const std::atomic<bool>* cancel)
{
    Result result;
    result.file = options.file;
    result.format = options.format;
    const double startedMs = juce::Time::getMillisecondCounterHiRes();

    auto finishWith = [&] (const juce::String& error) -> Result
    {
        result.error = error;
        result.elapsedSeconds = (juce::Time::getMillisecondCounterHiRes() - startedMs) / 1000.0;
        return result;
    };

    auto isCancelled = [cancel] { return cancel != nullptr && cancel->load(); };

    if (options.file == juce::File() || options.file.isDirectory())
        return finishWith ("There is no file name to export to.");

    if (source.sampleRate <= 0.0 || options.outputRate <= 0.0 || options.end <= options.start)
        return finishWith ("The export settings are not valid.");

    if (options.format == Format::wav && options.bitDepth != 16 && options.bitDepth != 24)
        return finishWith ("The export settings are not valid.");

    if (options.format == Format::flac)
    {
        if (options.flac.bitDepth != 16 && options.flac.bitDepth != 24)
            return finishWith ("FLAC export supports 16 and 24 bits.");

        if (options.flac.compressionLevel < minFlacLevel || options.flac.compressionLevel > maxFlacLevel)
            return finishWith ("The FLAC compression level is not valid.");
    }

    if (options.format == Format::oggVorbis && (options.ogg.quality < 0 || options.ogg.quality > maxOggQuality))
        return finishWith ("The Ogg Vorbis quality setting is not valid.");

    if (options.format == Format::mp3)
    {
        const int rate = (int) std::lround (options.outputRate);

        if (rate != 44100 && rate != 48000)
            return finishWith ("MP3 export supports 44.1 and 48 kHz.");

        if (! options.mp3.vbr && ! Mp3Encoder::isValidBitrate (options.mp3.bitrateKbps))
            return finishWith ("The MP3 bitrate is not supported.");

        if (options.mp3.vbr && (options.mp3.vbrQuality < 0 || options.mp3.vbrQuality > 9))
            return finishWith ("The MP3 quality setting is not valid.");
    }

    if (source.clips.empty())
        return finishWith ("There is nothing on the Main track to export.");

    const auto folderResult = options.file.getParentDirectory().createDirectory();

    if (folderResult.failed())
        return finishWith ("The export folder cannot be created: " + folderResult.getErrorMessage());

    juce::TemporaryFile temporary (options.file);   // the file only replaces an existing one when everything went well

    std::unique_ptr<Sink> sink;

    switch (options.format)
    {
        case Format::mp3:        sink = std::make_unique<Mp3Sink> (options.mp3); break;
        case Format::flac:       sink = std::make_unique<FlacSink> (options.flac); break;
        case Format::oggVorbis:  sink = std::make_unique<OggSink> (options.ogg); break;
        case Format::wav:        sink = std::make_unique<WavSink> (options.bitDepth, options.dither); break;
    }

    juce::String openError;

    if (! sink->open (temporary.getFile(), (int) std::lround (options.outputRate), openError))
        return finishWith (openError.isNotEmpty() ? openError
                                                  : "The file cannot be created in " + options.file.getParentDirectory().getFullPathName()
                                                        + ". Check that the folder exists and can be written to.");

    OutputStage stage (source.sampleRate, options.outputRate, *sink);

    if (! stage.isValid())
    {
        sink->close();
        return finishWith ("Converting " + juce::String (source.sampleRate, 0) + " Hz to " + juce::String (options.outputRate, 0)
                           + " Hz is not supported.");
    }

    ClipRenderer renderer;
    renderer.setSampleRate (source.sampleRate);

    auto strip = std::make_unique<ChannelStrip>();
    strip->prepare (source.sampleRate, blockFrames);
    strip->setSettings (source.strip);              // with Bypass all on, process() leaves the audio alone

    std::vector<float> left ((size_t) blockFrames, 0.0f), right ((size_t) blockFrames, 0.0f);
    float* planar[numOutputChannels] = { left.data(), right.data() };

    const juce::int64 total = options.end - options.start;
    juce::int64 done = 0;
    const double paceStartMs = juce::Time::getMillisecondCounterHiRes();

    while (done < total)
    {
        if (isCancelled())
        {
            sink->close();
            result.cancelled = true;
            return finishWith ("Cancelled");
        }

        const int n = (int) juce::jmin ((juce::int64) blockFrames, total - done);

        result.missingClips = juce::jmax (result.missingClips,
                                          renderer.render (source.clips, numOutputChannels, options.start + done, n, planar));

        juce::AudioBuffer<float> buffer (planar, numOutputChannels, n);
        strip->process (buffer);

        if (! stage.push (planar, n))
        {
            sink->close();
            return finishWith ("The file could not be written (disk full, or the file would be too long).");
        }

        done += n;

        if (progress != nullptr)
            progress->store (juce::jmin (1.0, (double) done / (double) total));

        if (options.mode == RenderMode::realtime)
        {
            // Paced to the clock: the block that was just rendered is due when its last sample would have played.
            const double dueMs = paceStartMs + 1000.0 * (double) done / source.sampleRate;

            for (;;)
            {
                if (isCancelled())
                    break;   // the check at the top of the loop (or after it) ends the render

                const double waitMs = dueMs - juce::Time::getMillisecondCounterHiRes();

                if (waitMs <= 0.0)
                    break;

                juce::Thread::sleep ((int) juce::jlimit (1.0, 20.0, waitMs));
            }
        }
    }

    if (isCancelled())
    {
        sink->close();
        result.cancelled = true;
        return finishWith ("Cancelled");
    }

    if (! stage.finish())
    {
        sink->close();
        return finishWith ("The file could not be written (disk full, or the file would be too long).");
    }

    if (! sink->close())
        return finishWith ("The file could not be completed.");

    if (! temporary.overwriteTargetFileWithTemporary())
        return finishWith ("The finished file could not be moved to " + options.file.getFullPathName()
                           + ". Is it open in another program?");

    result.ok = true;
    result.fileBytes = options.file.getSize();
    result.framesWritten = stage.frames;
    result.durationSeconds = (double) stage.frames / options.outputRate;
    result.peakDb = stage.peak > 0.0 ? 20.0 * std::log10 (stage.peak) : -200.0;
    result.clippedSamples = stage.clipped;

    if (progress != nullptr)
        progress->store (1.0);

    return finishWith ({});
}

// =========================================================================================================
// The render on its own thread
// =========================================================================================================
Job::Job (Source sourceToRender, Options optionsToUse)
    : juce::Thread ("Aravel mixdown export"), source (std::move (sourceToRender)), options (std::move (optionsToUse))
{
}

Job::~Job()
{
    cancelFlag.store (true);
    stopThread (10000);
}

void Job::start()
{
    startThread();
}

void Job::run()
{
    result = renderMainMix (source, options, &progress, &cancelFlag);
    finished.store (true, std::memory_order_release);
}
} // namespace ts9::mixdown
