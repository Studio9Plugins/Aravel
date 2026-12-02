#include "engine/ClipRender.h"
#include "engine/WavWriter.h"
#include "project/ClipEdit.h"
#include "project/ClipFade.h"
#include <algorithm>
#include <cmath>

namespace ts9
{
ClipRenderer::ClipRenderer()
{
    formatManager.registerFormat (new juce::WavAudioFormat(), true);
    clipTmp.assign ((size_t) maxBlock * maxChannels, 0.0f);
    gainBuf.assign ((size_t) maxBlock, 0.0f);
    maskBuf.assign ((size_t) maxBlock, 0.0f);
}

juce::AudioFormatReader* ClipRenderer::getReader (const juce::File& file)
{
    const auto key = file.getFullPathName();
    auto it = readers.find (key);

    if (it == readers.end())
        it = readers.emplace (key, std::unique_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (file))).first;

    return it->second.get();   // may be null if the file is missing or unreadable
}

int ClipRenderer::render (const std::vector<Clip>& clips, int nch, juce::int64 start, int n, float* const* dest)
{
    jassert (n <= maxBlock && nch >= 1 && nch <= maxChannels);
    n = juce::jmin (n, maxBlock);
    nch = juce::jlimit (1, maxChannels, nch);

    for (int c = 0; c < nch; ++c)
        juce::FloatVectorOperations::clear (dest[c], n);

    // Later clips are mixed over earlier ones.
    const auto minCrossfade = minCrossfadeSamples (sampleRate);
    int missing = 0;

    for (size_t ci = 0; ci < clips.size(); ++ci)
    {
        const auto& clip = clips[ci];
        const auto a = juce::jmax (start, clip.timelineStart);
        const auto b = juce::jmin (start + n, clip.timelineEnd());

        if (b <= a)
            continue;

        auto* reader = getReader (clip.file);

        if (reader == nullptr)
        {
            ++missing;
            continue;
        }

        const int count = (int) (b - a);
        const auto sourcePos = clip.sourceOffset + (a - clip.timelineStart);

        float* tmp[maxChannels] = { nullptr, nullptr };
        for (int c = 0; c < maxChannels; ++c)
            tmp[c] = clipTmp.data() + (size_t) c * (size_t) maxBlock;

        // The file's channels become the track's channels.
        const int fileChannels = juce::jlimit (1, maxChannels, (int) reader->numChannels);

        switch (getChannelConversion (fileChannels, nch))
        {
            case ChannelConversion::dualMono:
                reader->read (tmp, 1, sourcePos, count);
                juce::FloatVectorOperations::copy (tmp[1], tmp[0], count);
                break;

            case ChannelConversion::mixToMono:
                reader->read (tmp, 2, sourcePos, count);
                juce::FloatVectorOperations::add (tmp[0], tmp[1], count);
                juce::FloatVectorOperations::multiply (tmp[0], 0.5f, count);   // the mix, not the sum: it cannot clip
                break;

            case ChannelConversion::none:
                reader->read (tmp, nch, sourcePos, count);
                break;
        }

        // One gain and one crossfade mask for the clip, so both channels of a stereo clip move together.
        computeClipGains (clip, needsCrossfadeIn (clips, ci), needsCrossfadeOut (clips, ci), minCrossfade,
                          a, count, gainBuf.data(), maskBuf.data());

        for (int c = 0; c < nch; ++c)
            mixClip (dest[c] + (a - start), tmp[c], gainBuf.data(), maskBuf.data(), count);
    }

    return missing;
}

MergeResult mergeClipsToFile (const std::vector<Clip>& clips, int trackChannels, double sampleRate, const juce::File& file)
{
    MergeResult result;

    if (clips.empty())
    {
        result.error = "There are no clips to merge";
        return result;
    }

    if (trackChannels < 1 || trackChannels > ClipRenderer::maxChannels || sampleRate <= 0.0)
    {
        result.error = "The track format is not valid";
        return result;
    }

    juce::int64 start = clips.front().timelineStart, end = clips.front().timelineEnd();

    for (const auto& c : clips)
    {
        start = juce::jmin (start, c.timelineStart);
        end = juce::jmax (end, c.timelineEnd());
    }

    const auto total = end - start;

    if (total <= 0)
    {
        result.error = "The clips are empty";
        return result;
    }

    WavWriter writer;

    if (! writer.open (file, (int) std::lround (sampleRate), trackChannels))
    {
        result.error = "Could not create " + file.getFullPathName();
        return result;
    }

    ClipRenderer renderer;
    renderer.setSampleRate (sampleRate);

    std::vector<float> left ((size_t) ClipRenderer::maxBlock), right ((size_t) ClipRenderer::maxBlock);
    float* dest[ClipRenderer::maxChannels] = { left.data(), right.data() };
    const float* source[ClipRenderer::maxChannels] = { left.data(), right.data() };

    for (juce::int64 pos = start; pos < end; pos += ClipRenderer::maxBlock)
    {
        const int n = (int) juce::jmin ((juce::int64) ClipRenderer::maxBlock, end - pos);
        result.missingClips = juce::jmax (result.missingClips, renderer.render (clips, trackChannels, pos, n, dest));

        if (! writer.write (source, n))
        {
            writer.close();
            file.deleteFile();
            result.error = "Could not write the merged file (disk full, or the file would be too long)";
            return result;
        }
    }

    writer.close();

    result.ok = true;
    result.clip.file = file;
    result.clip.timelineStart = start;
    result.clip.sourceOffset = 0;
    result.clip.length = total;
    result.clip.sourceLength = total;
    result.clip.numChannels = trackChannels;
    return result;
}
} // namespace ts9
