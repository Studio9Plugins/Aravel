#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <functional>
#include <vector>
#include "engine/CaptureEngine.h"
#include "engine/DeviceProfile.h"
#include "engine/MonitorOutput.h"
#include "engine/PlaybackEngine.h"
#include "engine/SetupCheck.h"
#include "transport/Transport.h"

namespace ts9
{
/** Owns the audio device. It clears the outputs, feeds the capture engine, mixes
    the track playback into the outputs and advances the transport.
    It also runs the loopback pulses of the setup check. */
class AudioEngine : public juce::AudioIODeviceCallback
{
public:
    explicit AudioEngine (Transport& transportToUse);
    ~AudioEngine() override;

    /** Opens the audio device from `savedState` (what AudioDeviceManager::createStateXml() gave last time),
        or, with no saved state, a TASCAM Model 12/16/24 if one is connected and otherwise the default device.
        `maxInputs` / `maxOutputs` are the most channels that the device may open (24 / 32 covers every model and a monitor pair); the
        tracks and the captured inputs follow `profile`. Returns an error message, or an empty string. */
    juce::String initialise (int maxInputs, int maxOutputs, const DeviceProfile& profile,
                             const juce::XmlElement* savedState = nullptr);

    /** The mixer model of the open project. When it differs from the current one, the audio device is restarted so
        that the capture inputs and playback tracks are laid out again (message thread, not while recording). */
    void setModel (Model);
    const DeviceProfile& getProfile() const noexcept   { return *profile; }

    /** Input monitoring: while the transport is stopped, and on the armed tracks while recording, the USB input of
        each track goes through its channel strip back to the track's USB output (see PlaybackEngine::Route).
        On by default. It is always off during the setup check. */
    void setInputMonitoring (bool on) noexcept         { inputMonitoring.store (on); }
    bool isInputMonitoring() const noexcept            { return inputMonitoring.load(); }

    /** Main's live input on the monitor output (see PlaybackEngine::setMonitorTracks). On by default; off during a
        real-time export, which plays Main's recording. It is always off during the setup check. */
    void setLiveMain (bool on) noexcept                { liveMain.store (on); }
    void shutdown();

    double getSampleRate() const noexcept   { return sampleRate.load(); }
    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
    CaptureEngine& getCapture() noexcept    { return capture; }
    PlaybackEngine& getPlayback() noexcept  { return playback; }
    /** The separate device for listening (the computer's speakers, a headset). */
    MonitorOutput& getMonitorOutput() noexcept { return monitorOutput; }

    /** Message thread. The device that is open now (open == false when there is none). */
    DeviceInfo getDeviceInfo() const;

    /** Setup check (worker thread: it blocks). Plays `pulse` on USB output `outputChannel` and, from the same
        moment, records `numSamples` from the two USB inputs. Returns false if there is no device, the sizes are
        too big, or `shouldCancel()` says so. Only one test runs at a time. */
    bool runLoopback (int outputChannel, const std::vector<float>& pulse, int inputLeft, int inputRight, int numSamples,
                      std::vector<float>& recordedLeft, std::vector<float>& recordedRight,
                      const std::function<bool()>& shouldCancel);

    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;

private:
    void selectModel12IfPresent();

    Transport& transport;
    juce::AudioDeviceManager deviceManager;
    CaptureEngine capture;
    PlaybackEngine playback;
    MonitorOutput monitorOutput;
    static constexpr int monitorBlock = 8192;      // the largest block that the separate monitor device gets
    std::vector<float> monitorBuffer[2];
    const DeviceProfile* profile = &DeviceProfile::get (Model::model12);
    std::atomic<bool> inputMonitoring { true };
    std::atomic<bool> liveMain { true };
    std::atomic<double> sampleRate { 48000.0 };

    // Loopback test. The buffers are allocated once and never resized, so the audio thread can use them without locks.
    // State: 0 idle, 1 running (the audio thread plays and records), 2 finished.
    static constexpr int maxLoopPulse = 8192;
    static constexpr int maxLoopRecord = 192000;
    juce::CriticalSection loopLock;
    std::atomic<int> loopState { 0 };
    std::vector<float> loopPulse, loopRecL, loopRecR;
    int loopPulseLen = 0, loopRecLen = 0, loopOut = 0, loopInL = 0, loopInR = 0, loopPos = 0;
};
} // namespace ts9
