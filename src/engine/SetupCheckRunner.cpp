#include "engine/SetupCheckRunner.h"

namespace ts9
{
SetupCheckRunner::SetupCheckRunner (AudioEngine& e) : juce::Thread ("TS9 setup check"), engine (e), profile (&e.getProfile()) {}

SetupCheckRunner::~SetupCheckRunner()
{
    stopThread (5000);
}

bool SetupCheckRunner::start()
{
    if (isThreadRunning())
        return false;

    const auto deviceInfo = engine.getDeviceInfo();

    if (! deviceInfo.open)
        return false;

    profile = &engine.getProfile();

    {
        const juce::ScopedLock sl (lock);
        info = deviceInfo;
        report = setupcheck::Report();
    }

    step.store (0);
    finished.store (false);
    running.store (true);
    startThread();
    return true;
}

void SetupCheckRunner::cancel()
{
    signalThreadShouldExit();
}

setupcheck::Report SetupCheckRunner::getReport() const
{
    const juce::ScopedLock sl (lock);
    return report;
}

DeviceInfo SetupCheckRunner::getDeviceInfo() const
{
    const juce::ScopedLock sl (lock);
    return info;
}

void SetupCheckRunner::run()
{
    DeviceInfo deviceInfo;
    {
        const juce::ScopedLock sl (lock);
        deviceInfo = info;
    }

    std::vector<setupcheck::PulseResult> results ((size_t) profile->usbOutputs);

    const auto pulse = setupcheck::makePulse (deviceInfo.sampleRate);
    const int recordSamples = (int) (setupcheck::recordSeconds * deviceInfo.sampleRate);
    const int mainLeft = profile->getTrack (profile->mainTrackIndex()).firstUsbIn;

    const bool channelsOk = deviceInfo.activeInputs >= profile->usbInputs
                         && deviceInfo.activeOutputs >= profile->usbOutputs;

    if (channelsOk)   // without all the channels there is nothing sensible to measure
    {
        for (int out = 0; out < getNumSteps() && ! threadShouldExit(); ++out)
        {
            step.store (out);

            std::vector<float> left, right;

            if (engine.runLoopback (out, pulse, mainLeft, mainLeft + 1, recordSamples, left, right,
                                    [this] { return threadShouldExit(); }))
                results[(size_t) out] = setupcheck::analysePulse (pulse, left, right);

            juce::Thread::sleep (50);   // let the mixer settle before the next pulse
        }
    }

    if (! threadShouldExit())
    {
        const auto result = setupcheck::buildReport (deviceInfo, results, *profile);

        const juce::ScopedLock sl (lock);
        report = result;
        finished.store (true);
    }

    running.store (false);
}
} // namespace ts9
