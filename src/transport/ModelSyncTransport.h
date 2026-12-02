#pragma once
#include <atomic>
#include "transport/Transport.h"

namespace ts9
{
/** PLACEHOLDER for "Sync: Model 12". The Model 12 owns the timeline, so the
    app's own commands are ignored and the playhead is locked.

    The MIDI layer is not written yet (it follows the MIDI transport spike):
    it will call setExternalState / setExternalPosition. Not used by the app yet. */
class ModelSyncTransport : public Transport
{
public:
    TransportState getState() const noexcept override         { return state.load(); }
    juce::int64 getPositionSamples() const noexcept override  { return position.load(); }

    void play() override {}
    void stop() override {}
    void record() override {}
    void locate (juce::int64) override {}
    bool isPlayheadLocked() const noexcept override           { return true; }
    void advance (int) noexcept override {}

    void setExternalState (TransportState s) noexcept         { state.store (s); }
    void setExternalPosition (juce::int64 samples) noexcept   { position.store (samples); }

private:
    std::atomic<TransportState> state { TransportState::stopped };
    std::atomic<juce::int64> position { 0 };
};
} // namespace ts9
