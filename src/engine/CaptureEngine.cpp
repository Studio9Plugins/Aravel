#include "engine/CaptureEngine.h"
#include <cmath>

namespace ts9
{
CaptureEngine::CaptureEngine() : juce::Thread ("TS9 capture writer") {}

CaptureEngine::~CaptureEngine()
{
    stop();
}

void CaptureEngine::prepare (int numChannels, double rate, double fifoSeconds)
{
    stop();

    const int capacity = (int) std::ceil (rate * fifoSeconds);

    if ((int) channels.size() == numChannels && sampleRate == rate && fifoCapacity == capacity)
        return;

    channels.clear();
    sampleRate = rate;
    fifoCapacity = capacity;

    for (int i = 0; i < numChannels; ++i)
    {
        auto c = std::make_unique<Channel>();
        c->storage.assign ((size_t) capacity, 0.0f);
        c->fifo = std::make_unique<juce::AbstractFifo> (capacity);
        c->streamFirst = i;
        channels.push_back (std::move (c));
    }
}

bool CaptureEngine::start (const std::vector<Request>& requests, juce::int64 startSample,
                           juce::int64 windowStart, juce::int64 windowEnd)
{
    if (recording.load())
        return false;

    lastError.clear();

    if (requests.empty())
    {
        lastError = "No tracks to record";
        return false;
    }

    if (windowEnd >= 0 && (windowStart < 0 || windowEnd <= windowStart))
    {
        lastError = "The punch range is not valid";
        return false;
    }

    std::vector<bool> used (channels.size(), false);

    for (auto& r : requests)
    {
        if (r.numChannels < 1 || r.numChannels > maxStreamChannels)
        {
            lastError = "A track has one or two channels";
            return false;
        }

        if (! juce::isPositiveAndBelow (r.inputChannel, (int) channels.size())
            || r.inputChannel + r.numChannels > (int) channels.size())
        {
            lastError = "Input channel " + juce::String (r.inputChannel + 1) + " is not available";
            return false;
        }

        for (int k = 0; k < r.numChannels; ++k)
        {
            if (used[(size_t) (r.inputChannel + k)])
            {
                lastError = "Input channel " + juce::String (r.inputChannel + k + 1) + " is used by two tracks";
                return false;
            }

            used[(size_t) (r.inputChannel + k)] = true;
        }
    }

    for (size_t i = 0; i < channels.size(); ++i)
    {
        auto& c = *channels[i];
        c.fifo->reset();
        c.streamFirst = (int) i;
        c.streamCount = 1;
        c.peak.store (0.0f);
        c.clipped.store (false);
        c.overrun.store (false);
        c.writeFailed.store (false);
        c.written.store (0);
        c.live.reset();
    }

    for (auto& r : requests)
    {
        auto& lead = *channels[(size_t) r.inputChannel];

        if (! lead.writer.open (r.file, (int) sampleRate, r.numChannels))
        {
            lastError = "Could not create " + r.file.getFullPathName();

            for (auto& ch : channels)
            {
                ch->writer.close();
                ch->active.store (false);
            }
            return false;
        }

        lead.live.reset (r.numChannels);

        for (int k = 0; k < r.numChannels; ++k)
        {
            auto& c = *channels[(size_t) (r.inputChannel + k)];
            c.streamFirst = r.inputChannel;
            c.streamCount = r.numChannels;
            c.active.store (true);
        }
    }

    startSampleValue.store (startSample);
    gotStartPosition.store (false);
    windowStartValue = windowEnd >= 0 ? windowStart : -1;
    windowEndValue = windowEnd >= 0 ? windowEnd : -1;
    windowFinished.store (false);
    capturing.store (windowEndValue < 0);   // with a window, writing begins at the punch-in
    recording.store (true);
    startThread();
    return true;
}

void CaptureEngine::stop()
{
    if (! recording.exchange (false))
        return;

    // The audio callback sets inCallback before it reads `recording`, so once
    // inCallback is seen false here no later block can push into the FIFOs.
    for (int i = 0; i < 500 && inCallback.load(); ++i)
        juce::Thread::sleep (1);

    stopThread (10000);   // run() does a final drain before it returns
    capturing.store (false);

    for (size_t ch = 0; ch < channels.size(); ++ch)
    {
        auto& lead = *channels[ch];

        if (! lead.active.load() || lead.streamFirst != (int) ch)
            continue;

        const auto frames = lead.writer.getNumSamplesWritten();

        for (int k = 0; k < lead.streamCount; ++k)
        {
            channels[ch + (size_t) k]->written.store (frames);
            channels[ch + (size_t) k]->active.store (false);
        }

        lead.writer.close();
    }
}

void CaptureEngine::readLivePeaks (int firstChannel, const std::function<void (const WaveformPeaks&)>& fn) const
{
    if (juce::isPositiveAndBelow (firstChannel, (int) channels.size()))
        channels[(size_t) firstChannel]->live.read (fn);
}

std::shared_ptr<const WaveformPeaks> CaptureEngine::getLivePeaksSnapshot (int firstChannel) const
{
    if (! juce::isPositiveAndBelow (firstChannel, (int) channels.size()))
        return nullptr;

    return channels[(size_t) firstChannel]->live.snapshot();
}

CaptureEngine::ChannelStatus CaptureEngine::pollStatus (int channel)
{
    ChannelStatus s;

    if (! juce::isPositiveAndBelow (channel, (int) channels.size()))
        return s;

    auto& c = *channels[(size_t) channel];
    s.active = c.active.load();
    s.peak = c.peak.exchange (0.0f);
    s.clipped = c.clipped.load();
    s.overrun = c.overrun.load();
    s.writeFailed = c.writeFailed.load();
    s.samplesWritten = c.written.load();
    return s;
}

float CaptureEngine::pollMeter (int channel) const noexcept
{
    if (! juce::isPositiveAndBelow (channel, (int) channels.size()))
        return 0.0f;

    return channels[(size_t) channel]->meterPeak.exchange (0.0f);
}

bool CaptureEngine::isMeterClipped (int channel) const noexcept
{
    return juce::isPositiveAndBelow (channel, (int) channels.size()) && channels[(size_t) channel]->meterClip.load();
}

void CaptureEngine::clearMeterClip (int channel) const noexcept
{
    if (juce::isPositiveAndBelow (channel, (int) channels.size()))
        channels[(size_t) channel]->meterClip.store (false);
}

void CaptureEngine::process (const float* const* inputs, int numInputChannels, int numSamples,
                             juce::int64 position, bool transportRunning) noexcept
{
    inCallback.store (true);

    // Input meters: every channel, all the time.
    for (int ch = 0; ch < juce::jmin ((int) channels.size(), numInputChannels); ++ch)
    {
        if (inputs[ch] == nullptr)
            continue;

        auto& c = *channels[(size_t) ch];
        const auto range = juce::FloatVectorOperations::findMinAndMax (inputs[ch], numSamples);
        const float level = juce::jmax (std::abs (range.getStart()), std::abs (range.getEnd()));

        if (level > c.meterPeak.load (std::memory_order_relaxed))
            c.meterPeak.store (level, std::memory_order_relaxed);

        if (level >= 0.9999f)
            c.meterClip.store (true, std::memory_order_relaxed);
    }

    // Which part of this block is recorded: all of it, or the part inside the punch window, or none (the
    // transport is stopped, or the window has not started or has ended).
    int from = 0, toRecord = numSamples;

    if (! transportRunning)
    {
        toRecord = 0;
    }
    else if (windowEndValue >= 0)
    {
        if (position >= windowEndValue)
        {
            toRecord = 0;
            capturing.store (false);
            windowFinished.store (true);
        }
        else if (position + numSamples <= windowStartValue)
        {
            toRecord = 0;
        }
        else
        {
            from = (int) juce::jmax ((juce::int64) 0, windowStartValue - position);
            const int to = (int) juce::jmin ((juce::int64) numSamples, windowEndValue - position);
            toRecord = to - from;

            if (to < numSamples)    // the punch-out is inside this block: this is the last one
            {
                capturing.store (false);
                windowFinished.store (true);
            }
            else
            {
                capturing.store (true);
            }
        }
    }

    if (toRecord > 0 && ! gotStartPosition.load())
    {
        startSampleValue.store (position + from);   // the exact timeline position of the first recorded sample
        gotStartPosition.store (true);
    }

    if (recording.load() && toRecord > 0)
    {
        for (size_t ch = 0; ch < channels.size(); ++ch)
        {
            auto& lead = *channels[ch];

            // A stream is handled once, from its first channel.
            if (! lead.active.load (std::memory_order_relaxed) || lead.streamFirst != (int) ch)
                continue;

            const int count = lead.streamCount;
            int s1[maxStreamChannels], n1[maxStreamChannels], s2[maxStreamChannels], n2[maxStreamChannels];
            bool room = true;

            for (int k = 0; k < count; ++k)
            {
                channels[ch + (size_t) k]->fifo->prepareToWrite (toRecord, s1[k], n1[k], s2[k], n2[k]);

                if (n1[k] + n2[k] < toRecord)
                    room = false;
            }

            if (! room)   // drop the block for every channel of the stream, so they stay aligned
            {
                for (int k = 0; k < count; ++k)
                    channels[ch + (size_t) k]->overrun.store (true);

                continue;
            }

            for (int k = 0; k < count; ++k)
            {
                auto& c = *channels[ch + (size_t) k];
                const int inputIndex = (int) ch + k;
                const float* src = (inputIndex < numInputChannels && inputs[inputIndex] != nullptr) ? inputs[inputIndex] + from : nullptr;
                float* base = c.storage.data();

                if (src != nullptr)
                {
                    const auto range = juce::FloatVectorOperations::findMinAndMax (src, toRecord);
                    const float level = juce::jmax (std::abs (range.getStart()), std::abs (range.getEnd()));

                    if (level > c.peak.load (std::memory_order_relaxed))
                        c.peak.store (level, std::memory_order_relaxed);

                    if (level >= 0.9999f)
                        c.clipped.store (true, std::memory_order_relaxed);

                    juce::FloatVectorOperations::copy (base + s1[k], src, n1[k]);
                    if (n2[k] > 0)
                        juce::FloatVectorOperations::copy (base + s2[k], src + n1[k], n2[k]);
                }
                else
                {
                    juce::FloatVectorOperations::clear (base + s1[k], n1[k]);
                    if (n2[k] > 0)
                        juce::FloatVectorOperations::clear (base + s2[k], n2[k]);
                }

                c.fifo->finishedWrite (n1[k] + n2[k]);
            }
        }
    }

    inCallback.store (false);
}

bool CaptureEngine::drainAll()
{
    bool movedAnything = false;

    for (size_t ch = 0; ch < channels.size(); ++ch)
    {
        auto& lead = *channels[ch];

        if (! lead.active.load() || lead.streamFirst != (int) ch)
            continue;

        const int count = lead.streamCount;

        int ready = lead.fifo->getNumReady();
        for (int k = 1; k < count; ++k)
            ready = juce::jmin (ready, channels[ch + (size_t) k]->fifo->getNumReady());

        if (ready <= 0)
            continue;

        int s1[maxStreamChannels], n1[maxStreamChannels], s2[maxStreamChannels], n2[maxStreamChannels];

        for (int k = 0; k < count; ++k)
            channels[ch + (size_t) k]->fifo->prepareToRead (ready, s1[k], n1[k], s2[k], n2[k]);

        if (! lead.writeFailed.load())
        {
            // The FIFOs of a stream are always written and read together, so their segments line up.
            jassert (count == 1 || (n1[0] == n1[1] && n2[0] == n2[1]));

            const float* seg1[maxStreamChannels];
            const float* seg2[maxStreamChannels];

            for (int k = 0; k < count; ++k)
            {
                seg1[k] = channels[ch + (size_t) k]->storage.data() + s1[k];
                seg2[k] = channels[ch + (size_t) k]->storage.data() + s2[k];
            }

            bool ok = lead.writer.write (seg1, n1[0]);

            if (ok)
                lead.live.add (seg1, n1[0]);

            if (ok && n2[0] > 0)
            {
                ok = lead.writer.write (seg2, n2[0]);

                if (ok)
                    lead.live.add (seg2, n2[0]);
            }

            if (! ok)
                for (int k = 0; k < count; ++k)
                    channels[ch + (size_t) k]->writeFailed.store (true);

            const auto frames = lead.writer.getNumSamplesWritten();
            for (int k = 0; k < count; ++k)
                channels[ch + (size_t) k]->written.store (frames);
        }

        for (int k = 0; k < count; ++k)
            channels[ch + (size_t) k]->fifo->finishedRead (n1[k] + n2[k]);

        movedAnything = true;
    }

    return movedAnything;
}

void CaptureEngine::run()
{
    auto lastHeaderUpdate = juce::Time::getMillisecondCounter();

    while (! threadShouldExit())
    {
        const bool moved = drainAll();

        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastHeaderUpdate >= 1000)
        {
            for (size_t ch = 0; ch < channels.size(); ++ch)
                if (channels[ch]->active.load() && channels[ch]->streamFirst == (int) ch)
                    channels[ch]->writer.updateHeader();

            lastHeaderUpdate = now;
        }

        if (! moved)
            wait (10);
    }

    drainAll();   // final drain after stop() has let the audio thread finish
}
} // namespace ts9
