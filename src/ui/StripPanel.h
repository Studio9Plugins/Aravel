#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>
#include "dsp/ChannelStrip.h"
#include "ui/GainReductionMeter.h"
#include "ui/ToggleSwitch.h"
#include "BinaryData.h"
#include "project/Project.h"

namespace ts9
{
/** Left panel. Shows the channel strip of the selected track. At the top, fixed: the heading, the track name and
    the Channel Strip switch (off = bypass all). Below, in a vertically scrolling area: the enable switch of each module with its controls (standard
    JUCE controls for now): Tape Saturation, Gain with Phase invert, Gate/Expander and Compressor (each with a gain
    reduction meter above its Threshold slider) the 5 Band EQ (high-pass box, four bands with Freq and Gain) and the Limiter (gain reduction meter above its Ceiling). Changes are reported through onSettingsChanged; the owner stores them in
    the selected track. */
class StripPanel : public juce::Component
{
public:
    StripPanel();

    /** Shows this track's strip settings (does not call onSettingsChanged). */
    void setTrack (const TrackInfo& track, const DeviceProfile& profile);

    std::function<void (const ChannelStripSettings&)> onSettingsChanged;

    /** The gain reduction of the shown track's Gate/Expander, Compressor and Limiter in dB (0 or negative); call it from a timer. */
    void setReductionMeters (float gateReductionDb, float compressorReductionDb, float limiterReductionDb);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showSettings();
    void updateEnabledStates();
    void settingsEdited();
    int layoutContent (int width);

    ChannelStripSettings current;

    /** The scrolling area. It outlines every module in a rounded rectangle (orange, 3 px). */
    struct Content : public juce::Component
    {
        void paint (juce::Graphics& g) override;
        std::vector<juce::Rectangle<int>> moduleFrames;
    };

    Content content;                  // everything that scrolls
    juce::Viewport viewport;

    juce::Label heading, trackLabel;
    // Enable switches: the pictures ToggleOn / ToggleOff with their text to the right.
    // One switch per module, in the order of StripModule: Tape Saturation, Track Gain, Gate / Expander, Compressor, EQ, Limiter.
    std::array<std::unique_ptr<ToggleSwitch>, numStripModules> moduleButtons;
    ToggleSwitch channelStripButton { "Channel Strip", true };   // on = the strip is active (off = bypass all)

    juce::Label driveLabel, toneLabel;
    juce::Slider driveSlider, toneSlider;

    juce::Label gainLabel;
    juce::Slider gainSlider;
    ToggleSwitch phaseInvertButton { "Phase" };

    juce::Label gateMeterLabel, thresholdLabel, ratioLabel;
    GainReductionMeter gateMeter { 60.0f };
    juce::Slider thresholdSlider, ratioSlider;
    ToggleSwitch detectorHighPassButton { "High Pass" };   // the gate detector's 120 Hz high-pass

    ToggleSwitch eqHighPassButton { "Low Cut" };          // the EQ's 80 Hz, 12 dB/oct high-pass
    std::array<juce::Label, 4> eqBandLabels, eqFreqLabels, eqGainLabels;
    std::array<juce::Slider, 4> eqFreqSliders, eqGainSliders;

    juce::Label limiterMeterLabel, limiterCeilingLabel;
    GainReductionMeter limiterMeter { 24.0f };
    juce::Slider limiterCeilingSlider;

    juce::Label compMeterLabel;
    GainReductionMeter compMeter { 24.0f };
    juce::Label compThresholdLabel, compRatioLabel, compAttackLabel, compReleaseLabel, compMakeupLabel;
    juce::Slider compThresholdSlider, compRatioSlider, compAttackSlider, compReleaseSlider, compMakeupSlider;
};
} // namespace ts9
