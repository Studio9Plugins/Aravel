#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "engine/AudioEngine.h"
#include "engine/SetupCheckRunner.h"

namespace ts9
{
/** The Setup check window. It starts the check when it opens: a pulse on each USB output in turn, recorded back
    from Main 11/12. It lists the device checks, a result for every track with a hint how to fix it, and the
    measured round-trip latency. The measured latency is handed to `onLatencyMeasured`. */
class SetupCheckComponent : public juce::Component, private juce::Timer
{
public:
    SetupCheckComponent (AudioEngine&, std::function<void (double latencyMs)> onLatencyMeasured);
    ~SetupCheckComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void runAgain();
    void confirmThenRun();   // the warning about the loud pings, then runAgain()

    SetupCheckRunner runner;
    std::function<void (double)> onLatency;

    setupcheck::Report report;
    DeviceInfo deviceInfo;
    bool haveReport = false;
    bool cancelledOrFailed = false;
    bool confirming = false;

    juce::TextButton copyButton { "Copy report" }, runButton { "Run again" };
};
} // namespace ts9
