#include "ui/SetupCheckComponent.h"
#include "ui/Colours.h"

namespace ts9
{
SetupCheckComponent::SetupCheckComponent (AudioEngine& e, std::function<void (double)> onLatencyMeasured)
    : runner (e), onLatency (std::move (onLatencyMeasured))
{
    copyButton.onClick = [this]
    {
        if (haveReport)
            juce::SystemClipboard::copyTextToClipboard (setupcheck::reportToText (report));
    };
    runButton.onClick = [this] { confirmThenRun(); };

    copyButton.setEnabled (false);
    runButton.setEnabled (false);
    addAndMakeVisible (copyButton);
    addAndMakeVisible (runButton);

    setSize (680, 600);
    startTimerHz (10);

    // The test sends loud pings: ask first (once the window is on screen).
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SetupCheckComponent> (this)]
    {
        if (safe != nullptr)
            safe->confirmThenRun();
    });
}

SetupCheckComponent::~SetupCheckComponent()
{
    stopTimer();
    runner.cancel();   // the destructor of the runner waits for the worker thread
}

void SetupCheckComponent::confirmThenRun()
{
    if (confirming || runner.isRunning())
        return;

    confirming = true;

    auto* window = new juce::AlertWindow ("Before the audio test",
        "Make sure you have followed the Quick Start Guide steps to set up the mixer for audio routing tests.\n\n"
        "A loud ping noise is sent to all channels. If the mixer is not set up correctly, it may damage your speakers "
        "or your hearing!",
        juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Ready", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SetupCheckComponent> (this)] (int result)
        {
            if (safe == nullptr)
                return;

            safe->confirming = false;

            if (result == 1)
            {
                safe->runAgain();
            }
            else
            {
                safe->runButton.setEnabled (true);   // nothing was sent; Run again asks again
                safe->repaint();
            }
        }),
        true);
}

void SetupCheckComponent::runAgain()
{
    haveReport = false;
    cancelledOrFailed = ! runner.start();
    copyButton.setEnabled (false);
    runButton.setEnabled (false);
    repaint();
}

void SetupCheckComponent::timerCallback()
{
    if (runner.isRunning())
    {
        repaint (0, 40, getWidth(), 50);   // the progress text
        return;
    }

    if (runner.isFinished() && ! haveReport)
    {
        report = runner.getReport();
        deviceInfo = runner.getDeviceInfo();
        haveReport = true;
        copyButton.setEnabled (true);
        runButton.setEnabled (true);

        if (report.latencyKnown && onLatency != nullptr)
            onLatency (report.latencyMs);

        repaint();
    }
    else if (! runner.isFinished() && ! runButton.isEnabled())
    {
        runButton.setEnabled (true);   // it stopped without a report (no device, cancelled)
        repaint();
    }
}

void SetupCheckComponent::resized()
{
    auto b = getLocalBounds().reduced (20, 14);
    auto buttons = b.removeFromBottom (32);
    runButton.setBounds (buttons.removeFromRight (110));
    buttons.removeFromRight (8);
    copyButton.setBounds (buttons.removeFromRight (110));
}

void SetupCheckComponent::paint (juce::Graphics& g)
{
    using setupcheck::Status;

    g.fillAll (colours::panel);

    const int left = 20;
    const int width = getWidth() - 40;
    int y = 14;

    auto heading = [&] (const juce::String& text)
    {
        g.setColour (colours::mutedText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (text, left, y, width, 18, juce::Justification::centredLeft);
        y += 22;
    };

    g.setColour (colours::text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText ("Setup check", left, y, 200, 24, juce::Justification::centredLeft);
    y += 34;

    // Banner
    const auto banner = juce::Rectangle<int> (left, y, width, 36);
    juce::String bannerText, bannerDetail;
    juce::Colour bannerColour = colours::accent;

    if (runner.isRunning())
    {
        bannerText = "Running";
        bannerDetail = "Testing USB output " + juce::String (juce::jmin (runner.getStep() + 1, runner.getNumSteps()))
                         + " of " + juce::String (runner.getNumSteps()) + ". Keep the " + juce::String (runner.getProfile().name) + " in PC mode with the faders up.";
    }
    else if (haveReport)
    {
        bannerText = report.issues == 0 ? "All good" : juce::String (report.issues) + (report.issues == 1 ? " issue found" : " issues found");
        bannerDetail = juce::String (report.tracksPassed) + " of " + juce::String ((int) report.tracks.size()) + " tracks passed the pulse test.";
        bannerColour = report.issues == 0 ? juce::Colour (0xff4caf7d) : colours::accent;
    }
    else
    {
        bannerText = "Not run";
        bannerDetail = "There is no audio device open, or the check was cancelled. Choose the " + juce::String (runner.getProfile().name) + " in Settings.";
        bannerColour = colours::record;
    }

    g.setColour (bannerColour.withAlpha (0.15f));
    g.fillRoundedRectangle (banner.toFloat(), 4.0f);
    g.setColour (bannerColour);
    g.drawRoundedRectangle (banner.toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (bannerText, banner.reduced (12, 0).removeFromLeft (150), juce::Justification::centredLeft);
    g.setColour (colours::text);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (bannerDetail, banner.reduced (12, 0).withTrimmedLeft (150), juce::Justification::centredLeft);
    y += 50;

    if (! haveReport)
        return;

    // Device checks
    heading ("DEVICE");

    for (const auto& d : report.device)
    {
        g.setColour (d.ok ? juce::Colour (0xff4caf7d) : colours::record);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (d.ok ? "OK" : "!!", left, y, 28, 20, juce::Justification::centredLeft);
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (d.text, left + 30, y, width - 30, 20, juce::Justification::centredLeft);
        y += 22;
    }

    y += 10;
    heading ("TRACK PULSE TEST");

    const int colTrack = left, colResult = left + 70, colLevel = left + 190, colFix = left + 270;

    g.setColour (colours::mutedText);
    g.setFont (juce::FontOptions (10.0f));
    g.drawText ("TRACK", colTrack, y, 60, 16, juce::Justification::centredLeft);
    g.drawText ("RESULT", colResult, y, 100, 16, juce::Justification::centredLeft);
    g.drawText ("LEVEL", colLevel, y, 70, 16, juce::Justification::centredLeft);
    g.drawText ("FIX", colFix, y, 200, 16, juce::Justification::centredLeft);
    y += 20;

    for (const auto& t : report.tracks)
    {
        const auto colour = t.status == Status::ok ? juce::Colour (0xff4caf7d)
                          : (t.status == Status::lowLevel ? colours::accent : colours::record);

        if (t.status != Status::ok)
        {
            g.setColour (colour.withAlpha (0.12f));
            g.fillRect (left, y, width, 24);
        }

        g.setColour (colours::text);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (t.label, colTrack, y, 60, 24, juce::Justification::centredLeft);

        g.setColour (colour);
        g.drawText (t.status == Status::ok ? "OK" : (t.status == Status::lowLevel ? "Low level" : "No signal"),
                    colResult, y, 110, 24, juce::Justification::centredLeft);

        g.setColour (colours::text);
        g.drawText (t.status == Status::noSignal ? juce::String ("None") : juce::String (t.peakDb, 0) + " dB",
                    colLevel, y, 70, 24, juce::Justification::centredLeft);
        g.drawText (t.fix, colFix, y, width - (colFix - left), 24, juce::Justification::centredLeft);

        g.setColour (colours::grid);
        g.drawHorizontalLine (y + 24, (float) left, (float) (left + width));
        y += 26;
    }

    y += 12;
    heading ("LATENCY");
    g.setColour (colours::text);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (report.latencyKnown ? "Round trip " + juce::String (report.latencyMs, 1)
                                          + " ms. It is stored as the measured latency; recordings are shifted by it when the latency mode is Auto."
                                    : juce::String ("The round trip could not be measured (no track passed the test)."),
                left, y, width, 20, juce::Justification::centredLeft);
}
} // namespace ts9
