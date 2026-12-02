#pragma once
#include <atomic>
#include "transport/Transport.h"

namespace ts9
{
/** "No sync" mode: the app owns the timeline. */
class InternalTransport : public Transport
{
public:
    TransportState getState() const noexcept override         { return state.load(); }
    juce::int64 getPositionSamples() const noexcept override  { return position.load(); }

    void play() override;
    void stop() override;
    void record() override;
    void locate (juce::int64 samples) override;
    bool isPlayheadLocked() const noexcept override           { return false; }

    /** Playing or recording stops when the playhead reaches this position (samples); -1 for no end marker.
        Starting at or after the marker is allowed and plays on. */
    void setSongEnd (juce::int64 samples) noexcept            { songEnd.store (samples); }
    juce::int64 getSongEnd() const noexcept override          { return songEnd.load(); }
    void advance (int numSamples) noexcept override;

private:
    std::atomic<TransportState> state { TransportState::stopped };
    std::atomic<juce::int64> position { 0 };
    std::atomic<juce::int64> songEnd { -1 };
};
} // namespace ts9
