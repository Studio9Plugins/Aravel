#include "transport/InternalTransport.h"

namespace ts9
{
void InternalTransport::play()   { state.store (TransportState::playing);   notifyCommand(); }
void InternalTransport::stop()   { state.store (TransportState::stopped);   notifyCommand(); }
void InternalTransport::record() { state.store (TransportState::recording); notifyCommand(); }

void InternalTransport::locate (juce::int64 samples)
{
    position.store (juce::jmax<juce::int64> (0, samples));
    notifyCommand();
}

void InternalTransport::advance (int numSamples) noexcept
{
    if (state.load() == TransportState::stopped)
        return;

    const auto before = position.fetch_add (numSamples);
    const auto end = songEnd.load();

    if (end >= 0 && before < end && before + numSamples >= end)   // the playhead reached the song end
    {
        position.store (end);
        state.store (TransportState::stopped);
    }
}
} // namespace ts9
