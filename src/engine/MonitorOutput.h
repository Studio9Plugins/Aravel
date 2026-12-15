#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <memory>
#include "engine/MonitorLink.h"

namespace ts9
{
/** A second audio device, only for listening: the computer's speakers, a headset, another interface. The mixer's audio
    callback push()es the monitor signal, the second device plays it through a MonitorLink (which keeps the two clocks in
    step). Nothing here touches the mixer's device: choosing, losing or changing this device never interrupts a recording.

    The chosen device is remembered by name. When it is unplugged the monitor is silent (it never jumps to another device,
    so a pulled headset does not suddenly play on the speakers), and when it is back it plays again.

    Everything is for the message thread, except push() and isActive(). Sends a change message when the list of devices or
    the state changed. */
class MonitorOutput : public juce::ChangeBroadcaster,
                      private juce::AudioIODeviceCallback,
                      private juce::AudioIODeviceType::Listener
{
public:
    MonitorOutput();
    ~MonitorOutput() override;

    enum class State { off, playing, notConnected, failed };

    /** The devices that can be chosen now: all outputs of this computer, without the mixer (its own mix would come back
        into it: a loop), the device that the app records with and, on macOS, Aggregate Devices (they may contain it). */
    juce::StringArray getDeviceNames() const;

    /** Looks for devices again (the system usually reports changes by itself, but not on Linux). */
    void rescan();

    /** "" = off. A name that is not there now is waited for. */
    void setDevice (const juce::String& name);
    const juce::String& getDevice() const noexcept      { return chosen; }

    State getState() const noexcept                     { return state; }
    const juce::String& getError() const noexcept       { return error; }
    const MonitorLink& getLink() const noexcept         { return link; }

    /** Call regularly (a few times a second): follows changes of the mixer's device and reopens a device that stopped.
        `mainDevice`: the name of the output device that the app records with. */
    void update (const juce::String& mainDevice);

    /** The sample rate of push(). Any thread. */
    void setSourceRate (double rate) noexcept           { sourceRate.store (rate); }

    /** Audio thread: is there a device to push() to? */
    bool isActive() const noexcept                      { return active.load (std::memory_order_acquire); }
    void push (const float* left, const float* right, int numSamples) noexcept;

private:
    void open();
    void close();
    void setState (State, const juce::String& errorText = {});
    void readAggregates();

    void audioDeviceListChanged() override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;

    static double now() noexcept   { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

    MonitorLink link;
    std::unique_ptr<juce::AudioIODeviceType> type;
    std::unique_ptr<juce::AudioIODevice> device;
    juce::String chosen, mainDeviceName, error;
    juce::StringArray aggregates;
    State state = State::off;
    juce::uint32 nextTry = 0;

    std::atomic<double> sourceRate { 48000.0 };
    std::atomic<double> linkRate { 0.0 };          // the source rate that the link was prepared for
    std::atomic<bool> active { false };
    std::vector<float> scratch[2];
};
} // namespace ts9
