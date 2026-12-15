#include "engine/PlaybackEngine.h"
#include "engine/DeviceProfile.h"
#include <cmath>

namespace ts9
{
PlaybackEngine::PlaybackEngine (Transport& t) : juce::Thread ("TS9 playback reader"), transport (t)
{
    transport.onCommand = [this] { notify(); };   // play, stop, record and locate wake the reader at once
    static_assert (chunkSize <= ClipRenderer::maxBlock, "the renderer must take a whole chunk");
}

PlaybackEngine::~PlaybackEngine()
{
    transport.onCommand = nullptr;
    shutdown();
}

void PlaybackEngine::shutdown()
{
    stopThread (5000);
    renderer.clearReaders();
}

void PlaybackEngine::prepare (int numTracks, double rate, int maxBlockSize)
{
    shutdown();

    // Keep the clips of tracks that still exist after a device restart.
    std::vector<std::shared_ptr<const std::vector<Clip>>> keptClips;
    for (auto& t : tracks)
    {
        const juce::ScopedLock sl (t->clipLock);
        keptClips.push_back (t->clips);
    }

    sampleRate = rate;
    blockCapacity = juce::jmax (1, maxBlockSize);
    ringSize = (juce::int64) std::ceil (rate * ringSeconds);
    lookahead = (juce::int64) std::ceil (rate * lookaheadSeconds);
    keepBehind = juce::jmin ((juce::int64) 8192, ringSize / 4);
    rampStep = (float) (1.0 / juce::jmax (1.0, rate * 0.005));
    chunk.assign ((size_t) chunkSize * maxChannels, 0.0f);
    renderer.setSampleRate (rate);

    tracks.clear();

    const int count = juce::jlimit (0, profile->numTracks, numTracks);

    for (int i = 0; i < count; ++i)
    {
        const auto& layout = profile->getTrack (i);

        auto t = std::make_unique<Track>();
        t->index = i;
        t->numChannels = layout.numChannels;
        t->firstIn = layout.firstUsbIn;
        t->firstOut.store (layout.firstUsbOut);
        t->isMain = layout.isMain;
        t->scratch.assign ((size_t) blockCapacity * (size_t) t->numChannels, 0.0f);
        t->strip.prepare (rate, blockCapacity);

        if ((size_t) i < keptClips.size())
        {
            t->clips = keptClips[(size_t) i];
            t->hasClips.store (! t->clips->empty());
        }

        tracks.push_back (std::move (t));
    }

    applyMainOutput();

    if (! tracks.empty())
        startThread();
}

void PlaybackEngine::setMainOutput (int firstOutputChannel)
{
    mainOutputChannel.store (firstOutputChannel);
    notify();
    applyMainOutput();
}

void PlaybackEngine::setMonitor (int firstOutputChannel, float gain)
{
    monitorChannel.store (firstOutputChannel);
    monitorGain.store (juce::jlimit (0.0f, 1.0f, gain));
    notify();   // a track with no USB output of its own (Main) may need its ring now
}

void PlaybackEngine::setMonitorTracks (juce::uint32 trackMask)
{
    if (monitorTracks.exchange (trackMask) != trackMask)
        notify();   // a track with no USB output of its own (Main) may need its ring now
}

void PlaybackEngine::applyMainOutput()
{
    const int mainOut = mainOutputChannel.load();

    for (int i = 0; i < (int) tracks.size(); ++i)   // the stereo pairs and Main
    {
        const auto& layout = profile->getTrack (i);
        const int own = layout.firstUsbOut;
        int out = own;

        if (layout.isMain)
            out = mainOut;                              // Main has no output of its own
        else if (mainPairUsesOutputs (mainOut, own, layout.numChannels))
            out = -1;                                   // Main plays on a channel of this track: the track is switched off

        tracks[(size_t) i]->firstOut.store (out);
    }
}

void PlaybackEngine::setClips (int track, std::vector<Clip> clips)
{
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return;

    auto& t = *tracks[(size_t) track];
    auto shared = std::make_shared<const std::vector<Clip>> (std::move (clips));

    {
        const juce::ScopedLock sl (t.clipLock);
        t.hasClips.store (! shared->empty());
        t.clips = std::move (shared);
    }

    t.generation.fetch_add (1);   // the reader throws away what it buffered and refills
    notify();
}

void PlaybackEngine::setMuted (int track, bool shouldBeMuted)
{
    if (juce::isPositiveAndBelow (track, (int) tracks.size()))
        tracks[(size_t) track]->muted.store (shouldBeMuted);
}

void PlaybackEngine::setSoloed (int track, bool shouldBeSoloed)
{
    if (juce::isPositiveAndBelow (track, (int) tracks.size()))
        tracks[(size_t) track]->soloed.store (shouldBeSoloed);
}

void PlaybackEngine::setStripSettings (int track, const ChannelStripSettings& settings)
{
    if (juce::isPositiveAndBelow (track, (int) tracks.size()))
        tracks[(size_t) track]->strip.setSettings (settings);
}

float PlaybackEngine::getGateReductionDb (int track) const noexcept
{
    return juce::isPositiveAndBelow (track, (int) tracks.size()) ? tracks[(size_t) track]->strip.getGateReductionDb() : 0.0f;
}

float PlaybackEngine::getCompressorReductionDb (int track) const noexcept
{
    return juce::isPositiveAndBelow (track, (int) tracks.size()) ? tracks[(size_t) track]->strip.getCompressorReductionDb() : 0.0f;
}

float PlaybackEngine::getLimiterReductionDb (int track) const noexcept
{
    return juce::isPositiveAndBelow (track, (int) tracks.size()) ? tracks[(size_t) track]->strip.getLimiterReductionDb() : 0.0f;
}

float PlaybackEngine::pollOutputMeter (int track, int channel) const noexcept
{
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()) || ! juce::isPositiveAndBelow (channel, maxChannels))
        return 0.0f;

    return tracks[(size_t) track]->meterPeak[channel].exchange (0.0f);
}

bool PlaybackEngine::isOutputClipped (int track, int channel) const noexcept
{
    return juce::isPositiveAndBelow (track, (int) tracks.size()) && juce::isPositiveAndBelow (channel, maxChannels)
        && tracks[(size_t) track]->meterClip[channel].load();
}

void PlaybackEngine::clearOutputClip (int track, int channel) const noexcept
{
    if (juce::isPositiveAndBelow (track, (int) tracks.size()) && juce::isPositiveAndBelow (channel, maxChannels))
        tracks[(size_t) track]->meterClip[channel].store (false);
}

juce::int64 PlaybackEngine::getBufferedUntil (int track) const noexcept
{
    if (! juce::isPositiveAndBelow (track, (int) tracks.size()))
        return 0;

    return tracks[(size_t) track]->validTo.load();
}

// ----------------------------------------------------------- audio thread
bool PlaybackEngine::readRing (Track& t, juce::int64 start, int n, float* const* dst) const noexcept
{
    const int nch = t.numChannels;

    for (int c = 0; c < nch; ++c)
        juce::FloatVectorOperations::clear (dst[c], n);

    if (! t.ringReady.load (std::memory_order_acquire))   // nothing buffered yet: the reader allocates the ring on first use
        return false;

    const auto vf = t.validFrom.load();
    const auto vt = t.validTo.load();
    const auto a = juce::jmax (start, vf);
    const auto b = juce::jmin (start + n, vt);

    if (b <= a)
        return false;

    for (int c = 0; c < nch; ++c)
    {
        const float* ring = t.ring.data() + (size_t) c * (size_t) ringSize;
        auto remaining = b - a;
        auto* d = dst[c] + (a - start);
        auto idx = a % ringSize;

        while (remaining > 0)
        {
            const auto count = juce::jmin (remaining, ringSize - idx);
            juce::FloatVectorOperations::copy (d, ring + idx, (int) count);
            d += count;
            remaining -= count;
            idx = 0;
        }
    }

    // The reader moved validFrom past what we just copied: it may have been overwritten.
    if (t.validFrom.load() > a)
    {
        for (int c = 0; c < nch; ++c)
            juce::FloatVectorOperations::clear (dst[c], n);

        return false;
    }

    return a == start && b == start + n;
}

void PlaybackEngine::process (const float* const* inputs, int numInputChannels,
                              float* const* outputs, int numOutputChannels, int numSamples,
                              juce::int64 position, bool playing, bool monitoring, const CaptureEngine& capture,
                              bool liveMain, float* const* separateMonitor) noexcept
{
    bool anySolo = false;
    for (auto& t : tracks)
        if (t->soloed.load (std::memory_order_relaxed))
            anySolo = true;

    // With monitoring the gains move over about 5 ms; without it they jump (a step of 1 reaches any target at once).
    const float step = monitoring ? rampStep : 1.0f;

    // The monitor pair: after the mixer's own outputs only, so nothing else of the app writes to it.
    float* mon[2] = { nullptr, nullptr };
    {
        const int mon0 = monitorChannel.load (std::memory_order_relaxed);

        if (mon0 == separateDevice)
        {
            if (separateMonitor != nullptr)
            {
                mon[0] = separateMonitor[0];
                mon[1] = separateMonitor[1];
            }
        }
        else if (mon0 >= profile->usbOutputs && mon0 + 2 <= numOutputChannels
            && outputs[mon0] != nullptr && outputs[mon0 + 1] != nullptr)
        {
            mon[0] = outputs[mon0];
            mon[1] = outputs[mon0 + 1];
        }
    }

    const auto monTracks = monitorTracks.load (std::memory_order_relaxed);

    for (auto& tp : tracks)
    {
        auto& t = *tp;
        const int nch = t.numChannels;

        const Route route = capture.isChannelCapturing (t.firstIn) ? Route::rec
                                                                   : (playing ? Route::play : Route::idle);
        t.route.store ((int) route, std::memory_order_relaxed);

        const bool audible = ! t.muted.load (std::memory_order_relaxed)
                               && ! (anySolo && ! t.soloed.load (std::memory_order_relaxed));

        const int out0 = t.firstOut.load (std::memory_order_relaxed);

        float* outs[maxChannels] = { nullptr, nullptr };
        bool haveOutputs = out0 >= 0 && out0 + nch <= numOutputChannels;

        for (int c = 0; haveOutputs && c < nch; ++c)
        {
            outs[c] = outputs[out0 + c];
            haveOutputs = outs[c] != nullptr;
        }

        const bool toMixer = haveOutputs && audible;

        // The monitor plays exactly the chosen tracks, whatever their mute, solo and USB output.
        const bool toMonitor = mon[0] != nullptr && ((monTracks >> t.index) & 1u) != 0;

        // Playback that starts (from stop, or after a mute) plays at full level at once, as it always did.
        const bool heard = audible || toMonitor;

        if (route == Route::play && (t.lastRoute == Route::idle || ! t.wasAudible))
            t.playGain = 1.0f;

        t.lastRoute = route;
        t.wasAudible = heard;

        if (! toMixer && ! toMonitor)
        {
            t.playGain = 0.0f;
            t.monGain = 0.0f;
            t.strip.clearReductionMeters();
            continue;
        }

        const float* ins[maxChannels] = { nullptr, nullptr };
        const bool mainLive = t.isMain && liveMain && toMonitor;
        bool haveInputs = (! t.isMain || mainLive) && inputs != nullptr;

        for (int c = 0; haveInputs && c < nch; ++c)
        {
            ins[c] = (t.firstIn + c < numInputChannels) ? inputs[t.firstIn + c] : nullptr;
            haveInputs = ins[c] != nullptr;
        }

        const float playTarget = (route == Route::play && t.hasClips.load (std::memory_order_relaxed)) ? 1.0f : 0.0f;
        const bool passInput = t.isMain ? playTarget == 0.0f : (route != Route::play && monitoring);
        const float monTarget = (passInput && haveInputs) ? 1.0f : 0.0f;

        // Main is either its recording or its live input, never a cross-fade of both: the live input is the mixer's own
        // mix and must not reach a mixer output, not even for a few samples.
        const bool mainIsLive = t.isMain && monTarget > 0.0f;

        if (mainIsLive)
            t.playGain = 0.0f;
        else if (t.isMain)
            t.monGain = 0.0f;

        const float trackStep = mainIsLive ? rampStep : step;

        // Nothing to play or monitor, and nothing left to fade out: no ring read, no strip, no meter.
        if (playTarget == 0.0f && monTarget == 0.0f && t.playGain == 0.0f && t.monGain == 0.0f)
        {
            t.strip.clearReductionMeters();     // the strip is not running: its meters read 0
            continue;
        }

        for (int done = 0; done < numSamples; done += blockCapacity)
        {
            const int n = juce::jmin (blockCapacity, numSamples - done);

            float* data[maxChannels] = { nullptr, nullptr };
            for (int c = 0; c < nch; ++c)
                data[c] = t.scratch.data() + (size_t) c * (size_t) blockCapacity;

            if (playTarget > 0.0f || t.playGain > 0.0f)
            {
                const bool complete = readRing (t, position + done, n, data);

                if (! complete && playTarget > 0.0f && t.hasClips.load (std::memory_order_relaxed))
                    underruns.fetch_add (1, std::memory_order_relaxed);
            }
            else
            {
                for (int c = 0; c < nch; ++c)
                    juce::FloatVectorOperations::clear (data[c], n);
            }

            // The strip gets the playback and/or the input, cross-faded when the route changes.
            const bool useInput = ins[0] != nullptr && (monTarget > 0.0f || t.monGain > 0.0f);
            float gp = t.playGain, gm = t.monGain;

            if (gp == playTarget && gm == monTarget)
            {
                // Settled (the usual state): no ramp, so whole-block vector operations give the same result as the loop below.
                for (int c = 0; c < nch; ++c)
                {
                    if (gp != 1.0f)
                        juce::FloatVectorOperations::multiply (data[c], gp, n);

                    if (useInput && ins[c] != nullptr && gm != 0.0f)
                        juce::FloatVectorOperations::addWithMultiply (data[c], ins[c] + done, gm, n);
                }
            }
            else
            {
                for (int i = 0; i < n; ++i)
                {
                    gp += juce::jlimit (-trackStep, trackStep, playTarget - gp);
                    gm += juce::jlimit (-trackStep, trackStep, monTarget - gm);

                    for (int c = 0; c < nch; ++c)
                        data[c][i] = data[c][i] * gp + (useInput && ins[c] != nullptr ? ins[c][done + i] * gm : 0.0f);
                }
            }

            t.playGain = gp;
            t.monGain = gm;

            juce::AudioBuffer<float> buffer (data, nch, n);
            t.strip.process (buffer);

            // The output meter (after the strip, as sent to the mixer) is shown on the Play route only. A muted track that
            // is only heard on the monitor shows nothing, like any muted track.
            if (route == Route::play && audible && ! mainIsLive)
            {
                for (int c = 0; c < nch; ++c)
                {
                    const auto range = juce::FloatVectorOperations::findMinAndMax (data[c], n);
                    const float level = juce::jmax (std::abs (range.getStart()), std::abs (range.getEnd()));

                    if (level > t.meterPeak[c].load (std::memory_order_relaxed))
                        t.meterPeak[c].store (level, std::memory_order_relaxed);

                    if (level >= 0.9999f)
                        t.meterClip[c].store (true, std::memory_order_relaxed);
                }
            }

            if (toMixer && ! mainIsLive)
                for (int c = 0; c < nch; ++c)
                    juce::FloatVectorOperations::add (outs[c] + done, data[c], n);

            if (toMonitor)
            {
                for (int side = 0; side < 2; ++side)
                {
                    if (nch == 1)
                        juce::FloatVectorOperations::addWithMultiply (mon[side] + done, data[0], monoMonitorGain, n);
                    else
                        juce::FloatVectorOperations::add (mon[side] + done, data[side], n);
                }
            }
        }
    }

    // The monitor level, on the sum (ramped over the block when it changed, so a level change does not click).
    const float targetGain = monitorGain.load (std::memory_order_relaxed);

    if (mon[0] != nullptr)
    {
        if (targetGain == lastMonitorGain)
        {
            for (auto* m : mon)
                juce::FloatVectorOperations::multiply (m, targetGain, numSamples);
        }
        else
        {
            const float delta = (targetGain - lastMonitorGain) / (float) juce::jmax (1, numSamples);

            for (int i = 0; i < numSamples; ++i)
            {
                const float g = lastMonitorGain + delta * (float) (i + 1);
                mon[0][i] *= g;
                mon[1][i] *= g;
            }
        }
    }

    lastMonitorGain = targetGain;
}

// ------------------------------------------------------------ reader thread
void PlaybackEngine::resetRing (Track& t, juce::int64 playhead)
{
    // The order matters: the audio thread reads the two values separately, and
    // in every intermediate state the window must look empty, never stale.
    if (playhead > t.validTo.load())
    {
        t.validFrom.store (playhead);
        t.validTo.store (playhead);
    }
    else
    {
        t.validTo.store (playhead);
        t.validFrom.store (playhead);
    }
}

void PlaybackEngine::render (Track& t, juce::int64 start, int n, float* const* dest)
{
    std::shared_ptr<const std::vector<Clip>> clips;
    {
        const juce::ScopedLock sl (t.clipLock);
        clips = t.clips;   // a reference to the immutable list, no copy of the clips
    }

    // Fades and crossfades are applied here (reader thread), so the audio callback only copies from the ring.
    renderer.render (*clips, t.numChannels, start, n, dest);
}

bool PlaybackEngine::fill (Track& t, juce::int64 playhead)
{
    auto vf = t.validFrom.load();
    auto vt = t.validTo.load();

    const int generation = t.generation.load();

    if (generation != t.seenGeneration)
    {
        t.seenGeneration = generation;
        renderer.clearReaders();         // files may have changed
        resetRing (t, playhead);
        vf = vt = playhead;
    }
    else if (playhead < vf || playhead > vt)   // a locate, or we fell behind
    {
        resetRing (t, playhead);
        vf = vt = playhead;
    }

    // No USB output (Main by default, or a pair that Main has taken): keep the window empty, unless the monitor plays it.
    const bool onMonitor = monitorChannel.load() >= 0 && ((monitorTracks.load() >> t.index) & 1u) != 0;

    if (t.firstOut.load() < 0 && ! onMonitor)
    {
        resetRing (t, playhead);
        return false;
    }

    if (! t.hasClips.load())
        return false;

    if (! t.ringReady.load (std::memory_order_relaxed))   // first use: take the memory now (this is not the audio thread)
    {
        t.ring.assign ((size_t) ringSize * (size_t) t.numChannels, 0.0f);
        t.ringReady.store (true, std::memory_order_release);
    }

    // Let go of data well behind the playhead so the ring never fills up.
    const auto keepFrom = playhead - keepBehind;
    if (keepFrom > vf)
    {
        vf = keepFrom;
        t.validFrom.store (vf);
    }

    const auto target = playhead + lookahead;
    if (vt >= target)
        return false;

    const auto n = juce::jmin (target - vt, (juce::int64) chunkSize, ringSize - (vt - vf));
    if (n <= 0)
        return false;

    const int nch = t.numChannels;

    float* dest[maxChannels] = { nullptr, nullptr };
    for (int c = 0; c < nch; ++c)
        dest[c] = chunk.data() + (size_t) c * (size_t) chunkSize;

    render (t, vt, (int) n, dest);

    for (int c = 0; c < nch; ++c)
    {
        float* ring = t.ring.data() + (size_t) c * (size_t) ringSize;
        auto idx = vt % ringSize;
        const float* src = dest[c];
        auto remaining = n;

        while (remaining > 0)
        {
            const auto count = juce::jmin (remaining, ringSize - idx);
            juce::FloatVectorOperations::copy (ring + idx, src, (int) count);
            src += count;
            remaining -= count;
            idx = 0;
        }
    }

    t.validTo.store (vt + n);
    return true;
}

void PlaybackEngine::run()
{
    while (! threadShouldExit())
    {
        const auto playhead = transport.getPositionSamples();
        bool worked = false;

        for (auto& t : tracks)
            worked = fill (*t, playhead) || worked;

        // While the transport runs the ring is topped up about 100 times a second. Stopped, nothing moves until a
        // command (play, locate, ...) or an edit calls notify(), so the thread sleeps much longer.
        if (! worked)
            wait (transport.getState() == TransportState::stopped ? idleWaitMs : 10);
    }
}
} // namespace ts9
