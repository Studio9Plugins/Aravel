#pragma once
#include <juce_core/juce_core.h>
#include <functional>

namespace ts9
{
enum class TransportState { stopped, playing, recording };

/** Where the playhead comes from. The engine only talks to this interface, so
    the internal transport (No sync) and the Model 12 follower can be swapped. */
class Transport
{
public:
    virtual ~Transport() = default;

    virtual TransportState getState() const noexcept = 0;
    virtual juce::int64 getPositionSamples() const noexcept = 0;

    virtual void play() = 0;
    virtual void stop() = 0;
    virtual void record() = 0;
    virtual void locate (juce::int64 samples) = 0;

    /** True when something outside the app owns the playhead (the Model 12). */
    virtual bool isPlayheadLocked() const noexcept = 0;

    /** The song end marker (samples), or -1 for none. The engine plays up to it and not past it. */
    virtual juce::int64 getSongEnd() const noexcept   { return -1; }

    /** Called from the audio thread once per block. */
    virtual void advance (int numSamples) noexcept = 0;

    /** Set by the playback reader: called on the calling (message) thread right after play, stop, record or locate,
        so that the reader wakes at once instead of polling. Never called from the audio thread. */
    std::function<void()> onCommand;

protected:
    void notifyCommand() const   { if (onCommand != nullptr) onCommand(); }
};
} // namespace ts9
