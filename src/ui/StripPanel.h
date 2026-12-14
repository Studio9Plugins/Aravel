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
#include "project/StripPreset.h"

namespace ts9
{
/** Left panel. Shows the channel strip of the selected track. At the top, fixed: the heading, the track name and
    the Channel Strip switch (off = bypass all). Below, in a vertically scrolling area: the enable switch of each module with its controls (standard
    JUCE controls for now): Tape Saturation, Gain with Phase invert, Gate/Expander and Compressor (each with a gain
    reduction meter above its Threshold slider) the 5 Band EQ (high-pass box, four bands with Freq and Gain) and the Limiter (gain reduction meter above its Ceiling). Changes are reported through onSettingsChanged; the owner stores them in
    the selected track.

    User presets (see project/StripPreset.h): the Presets button to the right of the CHANNEL STRIP heading opens a menu with
    Save Preset As..., the saved presets (click = load into the shown track), Delete Preset and Open Presets Folder.
    The same menu is offered in the File menu through createPresetMenu / handlePresetMenuResult. A preset does not
    store or change the Channel Strip (bypass all) switch. */
class StripPanel : public juce::Component
{
public:
    StripPanel();

    /** Shows this track's strip settings (does not call onSettingsChanged). */
    void setTrack (const TrackInfo& track, const DeviceProfile& profile);

    std::function<void (const ChannelStripSettings&)> onSettingsChanged;

    /** The All Channel Strips switch in the transport bar is off: every strip is bypassed, whatever the track's own
        switch says. The panel shows its Channel Strip switch off and locked; the track's own state is not changed. */
    void setAllStripsOff (bool off);

    /** The gain reduction of the shown track's Gate/Expander, Compressor and Limiter in dB (0 or negative); call it from a timer. */
    void setReductionMeters (float gateReductionDb, float compressorReductionDb, float limiterReductionDb);

    /** Forgets which preset each track uses ("Preset: None" for every track). Called when another song is opened and
        when a song template replaced the strips. The preset names are only kept while the song is open (not saved). */
    void clearPresetNames();

    /** A short message for the status line ("Preset ... saved"). */
    std::function<void (const juce::String&)> onStatusMessage;

    /** The preset menu, built from the files in the presets folder right now. Its item IDs are idBase + 1 ... idBase + 1999
        (so idBase must leave that range free). Pass the chosen ID minus idBase to handlePresetMenuResult. */
    juce::PopupMenu createPresetMenu (int idBase);

    /** Does what the chosen preset menu item says (ID relative to the idBase of createPresetMenu; 0 does nothing). */
    void handlePresetMenuResult (int relativeId);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    bool allStripsOff = false;
    bool isBypassed() const noexcept   { return current.bypassAll || allStripsOff; }
    void showSettings();
    void updateEnabledStates();
    void settingsEdited();
    int layoutContent (int width);

    // Presets: one function per menu action; each one that can fail tells the user why.
    void showPresetsMenu();
    void askPresetName (const ChannelStripSettings& snapshot, const juce::String& initialName, const juce::String& problem);
    void savePresetNamed (const ChannelStripSettings& snapshot, const juce::String& name);
    void writePreset (const ChannelStripSettings& snapshot, const juce::File& file);
    void loadPreset (const juce::File& file);
    void askDeletePreset (const juce::File& file);
    void openPresetsFolder();
    void reportStatus (const juce::String& message);
    void setPresetName (const juce::String& name);   // the preset of the shown track ("" = none)
    void updatePresetLabel();

    ChannelStripSettings current;
    std::vector<juce::File> menuPresets;       // the presets of the menu that was built last (menu IDs index it)
    juce::String lastPresetName;               // suggested as the name of the next Save As
    std::array<juce::String, DeviceProfile::maxTracks> presetNames;   // per track: the preset it was loaded from or saved as
    int shownTrack = 0;                        // the track whose strip is shown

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
    juce::TextButton presetsButton { "Presets" };
    juce::Label presetLabel;                   // "Preset: Vocals" / "Preset: None"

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
