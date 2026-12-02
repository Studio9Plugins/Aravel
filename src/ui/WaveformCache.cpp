#include "ui/WaveformCache.h"
#include <algorithm>

namespace ts9
{
WaveformCache::WaveformCache() : juce::Thread ("TS9 waveform builder")
{
    startThread();
}

WaveformCache::~WaveformCache()
{
    stopThread (5000);
}

std::shared_ptr<const WaveformPeaks> WaveformCache::getPeaks (const juce::File& file)
{
    const auto key = file.getFullPathName();
    const juce::ScopedLock sl (lock);

    if (auto it = ready.find (key); it != ready.end())
        return it->second;

    if (std::find (requested.begin(), requested.end(), key) == requested.end())
    {
        requested.push_back (key);
        queue.push_back (file);
        notify();
    }

    return nullptr;
}

void WaveformCache::setPeaks (const juce::File& file, std::shared_ptr<const WaveformPeaks> peaks)
{
    const auto key = file.getFullPathName();

    {
        const juce::ScopedLock sl (lock);
        ready[key] = std::move (peaks);

        if (std::find (requested.begin(), requested.end(), key) == requested.end())
            requested.push_back (key);
    }

    sendChangeMessage();
}

void WaveformCache::run()
{
    while (! threadShouldExit())
    {
        juce::File file;
        bool haveWork = false;

        {
            const juce::ScopedLock sl (lock);

            if (! queue.empty())
            {
                file = queue.front();
                queue.erase (queue.begin());
                haveWork = true;
            }
        }

        if (! haveWork)
        {
            wait (-1);
            continue;
        }

        auto peaks = WaveformPeaks::build (file);

        {
            const juce::ScopedLock sl (lock);
            ready[file.getFullPathName()] = peaks;
        }

        sendChangeMessage();   // thread-safe: delivered asynchronously on the message thread
    }
}
} // namespace ts9
