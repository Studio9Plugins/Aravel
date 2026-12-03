#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include "dsp/ChannelStrip.h"
#include "ui/GainReductionMeter.h"
#include "project/Project.h"

namespace ts9
{
/** Left panel. Shows the channel strip of the selected track. At the top, fixed: the heading, the track name and
    "Bypass all". Below, in a vertically scrolling area: the enable switch of each module with its controls (standard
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

    juce::Component content;          // everything that scrolls
    juce::Viewport viewport;

    juce::Label heading, trackLabel;
    std::array<juce::ToggleButton, numStripModules> moduleButtons;
    juce::ToggleButton bypassAllButton { "Bypass all" };

    juce::Label driveLabel, toneLabel;
    juce::Slider driveSlider, toneSlider;

    juce::Label gainLabel;
    juce::Slider gainSlider;
    juce::ToggleButton phaseInvertButton { "Phase invert" };

    juce::Label gateMeterLabel, thresholdLabel, ratioLabel;
    GainReductionMeter gateMeter { 60.0f };
    juce::Slider thresholdSlider, ratioSlider;
    juce::ToggleButton detectorHighPassButton { "Detector high-pass 120 Hz" };

    juce::ToggleButton eqHighPassButton { "High-pass 80 Hz (12 dB/oct)" };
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
