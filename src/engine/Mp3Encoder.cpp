#include "engine/Mp3Encoder.h"
#include <lame.h>
#include <algorithm>
#include <cmath>

namespace ts9
{
struct Mp3Encoder::Impl
{
    ~Impl()
    {
        if (gfp != nullptr)
            lame_close (gfp);
    }

    lame_t gfp = nullptr;
    std::unique_ptr<juce::FileOutputStream> stream;
    std::vector<unsigned char> buffer;
    std::vector<float> left, right;      // the input, limited to -1..1
    juce::int64 bytes = 0;
    bool failed = false;
};

Mp3Encoder::Mp3Encoder() : impl (std::make_unique<Impl>()) {}

Mp3Encoder::~Mp3Encoder()
{
    if (impl->stream != nullptr)
    {
        impl->stream->flush();
        impl->stream.reset();   // an unfinished file is left as it is (the caller deletes it)
    }
}

const std::vector<int>& Mp3Encoder::validBitrates()
{
    static const std::vector<int> rates { 96, 112, 128, 160, 192, 224, 256, 320 };
    return rates;
}

bool Mp3Encoder::isValidBitrate (int kbps)
{
    const auto& rates = validBitrates();
    return std::find (rates.begin(), rates.end(), kbps) != rates.end();
}

int Mp3Encoder::typicalVbrKbps (int vbrQuality)
{
    static const int kbps[10] = { 245, 225, 190, 175, 165, 130, 115, 100, 85, 65 };
    return kbps[juce::jlimit (0, 9, vbrQuality)];
}

juce::String Mp3Encoder::getLameVersion()
{
    return juce::String (get_lame_version());
}

bool Mp3Encoder::isOpen() const noexcept            { return impl->gfp != nullptr && impl->stream != nullptr; }
juce::int64 Mp3Encoder::getBytesWritten() const noexcept   { return impl->bytes; }

bool Mp3Encoder::open (const juce::File& file, const Settings& settings, juce::String& error)
{
    if (isOpen())
    {
        error = "The MP3 encoder is already open.";
        return false;
    }

    if (! isValidSampleRate (settings.sampleRate))
    {
        error = "MP3 export supports 32, 44.1 and 48 kHz, not " + juce::String (settings.sampleRate) + " Hz.";
        return false;
    }

    if (! settings.vbr && ! isValidBitrate (settings.bitrateKbps))
    {
        error = "The MP3 bitrate " + juce::String (settings.bitrateKbps) + " kbps is not supported.";
        return false;
    }

    if (settings.vbr && (settings.vbrQuality < 0 || settings.vbrQuality > 9))
    {
        error = "The MP3 VBR quality must be 0 to 9.";
        return false;
    }

    impl->gfp = lame_init();

    if (impl->gfp == nullptr)
    {
        error = "The MP3 encoder (LAME) could not be started.";
        return false;
    }

    auto* g = impl->gfp;
    lame_set_in_samplerate (g, settings.sampleRate);
    lame_set_out_samplerate (g, settings.sampleRate);          // the same rate: LAME does not resample
    lame_set_num_channels (g, numChannels);
    lame_set_mode (g, settings.jointStereo ? JOINT_STEREO : STEREO);
    lame_set_quality (g, juce::jlimit (0, 9, settings.algorithmQuality));
    lame_set_write_id3tag_automatic (g, 0);                    // no ID3 tags yet
    lame_set_bWriteVbrTag (g, 1);                              // the Xing / Info header, rewritten by close()

    if (settings.vbr)
    {
        lame_set_VBR (g, vbr_mtrh);
        lame_set_VBR_q (g, settings.vbrQuality);
    }
    else
    {
        lame_set_VBR (g, vbr_off);
        lame_set_brate (g, settings.bitrateKbps);
    }

    if (lame_init_params (g) < 0)
    {
        error = "The MP3 encoder (LAME) does not accept these settings.";
        lame_close (g);
        impl->gfp = nullptr;
        return false;
    }

    auto stream = std::make_unique<juce::FileOutputStream> (file);

    if (stream->failedToOpen())
    {
        error = "The file cannot be created: " + stream->getStatus().getErrorMessage();
        lame_close (g);
        impl->gfp = nullptr;
        return false;
    }

    stream->setPosition (0);
    stream->truncate();
    impl->stream = std::move (stream);
    impl->bytes = 0;
    impl->failed = false;
    return true;
}

bool Mp3Encoder::write (const float* left, const float* right, int numFrames)
{
    if (! isOpen() || impl->failed)
        return false;

    if (numFrames <= 0)
        return true;

    impl->left.resize ((size_t) numFrames);
    impl->right.resize ((size_t) numFrames);

    for (int i = 0; i < numFrames; ++i)
    {
        const float l = left[i], r = right[i];
        impl->left[(size_t) i] = std::isfinite (l) ? juce::jlimit (-1.0f, 1.0f, l) : 0.0f;
        impl->right[(size_t) i] = std::isfinite (r) ? juce::jlimit (-1.0f, 1.0f, r) : 0.0f;
    }

    // The size LAME asks for: 1.25 x the number of samples + 7200 bytes.
    impl->buffer.resize ((size_t) numFrames * 5 / 4 + 7200);

    const int produced = lame_encode_buffer_ieee_float (impl->gfp, impl->left.data(), impl->right.data(), numFrames,
                                                        impl->buffer.data(), (int) impl->buffer.size());

    if (produced < 0)
    {
        impl->failed = true;
        return false;
    }

    if (produced > 0)
    {
        if (! impl->stream->write (impl->buffer.data(), (size_t) produced))
        {
            impl->failed = true;
            return false;
        }

        impl->bytes += produced;
    }

    return true;
}

bool Mp3Encoder::close()
{
    if (! isOpen())
        return false;

    bool ok = ! impl->failed;

    if (ok)
    {
        impl->buffer.resize (16384);
        const int produced = lame_encode_flush (impl->gfp, impl->buffer.data(), (int) impl->buffer.size());

        if (produced < 0 || (produced > 0 && ! impl->stream->write (impl->buffer.data(), (size_t) produced)))
            ok = false;
        else
            impl->bytes += juce::jmax (0, produced);
    }

    if (ok)
    {
        // The first frame of the stream is a placeholder that LAME reserved. Now that the length is known it is
        // replaced by the Xing / Info header frame (same size as the placeholder). Without ID3 tags it is at position 0.
        const size_t needed = lame_get_lametag_frame (impl->gfp, nullptr, 0);

        if (needed > 0 && needed < 65536)
        {
            std::vector<unsigned char> tag (needed);
            const size_t got = lame_get_lametag_frame (impl->gfp, tag.data(), tag.size());

            if (got == 0 || got > tag.size())
            {
                ok = false;
            }
            else
            {
                impl->stream->flush();

                if (! impl->stream->setPosition (0) || ! impl->stream->write (tag.data(), got))
                    ok = false;
            }
        }
    }

    impl->stream->flush();
    impl->stream.reset();
    lame_close (impl->gfp);
    impl->gfp = nullptr;
    return ok;
}
} // namespace ts9
