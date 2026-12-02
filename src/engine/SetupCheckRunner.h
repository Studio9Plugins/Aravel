#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include "engine/AudioEngine.h"
#include "engine/DeviceProfile.h"
#include "engine/SetupCheck.h"

namespace ts9
{
/** Runs the setup check on a worker thread: a pulse on each USB output in turn, recorded back from the Main mix of the model.
    The caller polls getStep() / isFinished() (for example from a Timer) and then reads the report. */
class SetupCheckRunner : private juce::Thread
{
public:
    /** The number of USB outputs that the check tests: those of the project's model (10, 14 or 22). */
    int getNumSteps() const noexcept   { return profile->usbOutputs; }
    const DeviceProfile& getProfile() const noexcept   { return *profile; }

    explicit SetupCheckRunner (AudioEngine&);
    ~SetupCheckRunner() override;

    /** Returns false if it is already running or there is no audio device. */
    bool start();
    void cancel();

    bool isRunning() const noexcept    { return running.load(); }
    bool isFinished() const noexcept   { return finished.load(); }
    int getStep() const noexcept       { return step.load(); }   // the USB output being tested, 0-based

    setupcheck::Report getReport() const;
    DeviceInfo getDeviceInfo() const;

private:
    void run() override;

    AudioEngine& engine;
    const DeviceProfile* profile;   // the model of the project: set in the constructor and again in start()
    std::atomic<int> step { 0 };
    std::atomic<bool> running { false };
    std::atomic<bool> finished { false };

    mutable juce::CriticalSection lock;
    setupcheck::Report report;
    DeviceInfo info;
};
} // namespace ts9
