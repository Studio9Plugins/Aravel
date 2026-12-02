#pragma once
#include <juce_events/juce_events.h>
#include <juce_core/juce_core.h>
#include <map>
#include <memory>
#include <vector>
#include "project/WaveformPeaks.h"

namespace ts9
{
/** Builds waveform peaks on a background thread, once per file.

    getPeaks() never blocks: it returns null while the peaks are being built
    (and queues the work the first time), then the finished peaks. Listeners are
    told through the ChangeBroadcaster (on the message thread) whenever a file
    has finished, so the UI can repaint. A file that cannot be read gets empty
    peaks (numSamples == 0), so it is not tried again. */
class WaveformCache : public juce::ChangeBroadcaster, private juce::Thread
{
public:
    WaveformCache();
    ~WaveformCache() override;

    std::shared_ptr<const WaveformPeaks> getPeaks (const juce::File&);

    /** Supplies peaks that are already known (for example from a take that was just recorded),
        so the file does not have to be read again. */
    void setPeaks (const juce::File&, std::shared_ptr<const WaveformPeaks>);

private:
    void run() override;

    juce::CriticalSection lock;
    std::map<juce::String, std::shared_ptr<const WaveformPeaks>> ready;
    std::vector<juce::File> queue;
    std::vector<juce::String> requested;
};
} // namespace ts9
