#include "engine/WavWriter.h"
#include <cmath>

namespace ts9
{
bool WavWriter::open (const juce::File& file, int rate, int channels)
{
    close();

    if (channels < 1 || channels > maxChannels)
        return false;

    if (! file.getParentDirectory().createDirectory())
        return false;

    file.deleteFile();   // FileOutputStream appends to an existing file otherwise

    auto s = std::make_unique<juce::FileOutputStream> (file);
    if (s->failedToOpen())
        return false;

    stream = std::move (s);
    sampleRate = rate;
    numChannels = channels;
    samplesWritten = 0;

    writeHeader (0);
    stream->flush();
    return true;
}

void WavWriter::writeHeader (juce::uint32 dataBytes)
{
    const int rate = sampleRate;
    const int frameBytes = 3 * numChannels;

    stream->write ("RIFF", 4);
    stream->writeInt ((int) (36u + dataBytes));
    stream->write ("WAVE", 4);
    stream->write ("fmt ", 4);
    stream->writeInt (16);                      // fmt chunk size
    stream->writeShort (1);                     // PCM
    stream->writeShort ((short) numChannels);
    stream->writeInt (rate);
    stream->writeInt (rate * frameBytes);       // byte rate
    stream->writeShort ((short) frameBytes);    // block align
    stream->writeShort (24);                    // bits per sample
    stream->write ("data", 4);
    stream->writeInt ((int) dataBytes);
}

bool WavWriter::write (const float* const* src, int numSamples)
{
    if (stream == nullptr)
        return false;

    const juce::int64 maxSamples = ((juce::int64) 0xFFFFFFFF - 36) / (3 * numChannels);
    if (samplesWritten + numSamples > maxSamples)
        return false;

    constexpr int chunk = 512;
    juce::uint8 bytes[chunk * 3 * maxChannels];

    int done = 0;

    while (done < numSamples)
    {
        const int n = juce::jmin (numSamples - done, chunk);
        juce::uint8* p = bytes;

        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                float v = src[ch][done + i];
                if (! std::isfinite (v))
                    v = 0.0f;
                v = juce::jlimit (-1.0f, 1.0f, v);

                const int s = (int) std::lrintf (v * 8388607.0f);
                *p++ = (juce::uint8) (s & 0xff);
                *p++ = (juce::uint8) ((s >> 8) & 0xff);
                *p++ = (juce::uint8) ((s >> 16) & 0xff);
            }
        }

        if (! stream->write (bytes, (size_t) n * 3 * (size_t) numChannels))
            return false;

        samplesWritten += n;
        done += n;
    }

    return true;
}

bool WavWriter::write (const float* samples, int numSamples)
{
    if (numChannels != 1)
        return false;

    const float* channel[1] = { samples };
    return write (channel, numSamples);
}

void WavWriter::updateHeader()
{
    if (stream == nullptr)
        return;

    const auto end = stream->getPosition();
    const auto dataBytes = (juce::uint32) (samplesWritten * 3 * numChannels);

    stream->flush();
    stream->setPosition (4);
    stream->writeInt ((int) (36u + dataBytes));
    stream->setPosition (40);
    stream->writeInt ((int) dataBytes);
    stream->flush();
    stream->setPosition (end);
}

void WavWriter::close()
{
    if (stream == nullptr)
        return;

    updateHeader();
    stream.reset();
}
} // namespace ts9
