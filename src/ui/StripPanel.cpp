#include "ui/StripPanel.h"
#include "ui/Colours.h"
#include "engine/AppPaths.h"
#include <cmath>
#include <initializer_list>
#include <utility>

namespace ts9
{
namespace
{
void setUpSlider (juce::Slider& slider, double min, double max, double step, double defaultValue, const juce::String& suffix)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    slider.setRange (min, max, step);
    slider.setDoubleClickReturnValue (true, defaultValue);
    slider.setTextValueSuffix (suffix);
    slider.setScrollWheelEnabled (false);       // the wheel scrolls the panel; it must not change a value by accident
    slider.setColour (juce::Slider::thumbColourId, colours::accent);
    slider.setColour (juce::Slider::trackColourId, colours::accent.withAlpha (0.55f));
    slider.setColour (juce::Slider::backgroundColourId, colours::grid);
    slider.setColour (juce::Slider::textBoxTextColourId, colours::text);
    slider.setColour (juce::Slider::textBoxOutlineColourId, colours::border);
}

void setUpLabel (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, colours::mutedText);
    label.setFont (juce::FontOptions (12.0f));
}
} // namespace

StripPanel::StripPanel()
{
    static const char* names[numStripModules] = { "Tape Saturation", "Track Gain", "Gate / Expander", "Compressor", "EQ", "Limiter" };

    heading.setText ("CHANNEL STRIP", juce::dontSendNotification);
    heading.setColour (juce::Label::textColourId, colours::mutedText);
    heading.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (heading);

    trackLabel.setColour (juce::Label::textColourId, colours::text);
    trackLabel.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (trackLabel);

    for (size_t i = 0; i < moduleButtons.size(); ++i)
    {
        moduleButtons[i] = std::make_unique<ToggleSwitch> (names[i], true);
        moduleButtons[i]->setToggleState (true, juce::dontSendNotification);
        moduleButtons[i]->onClick = [this, i]
        {
            current.enabled[i] = moduleButtons[i]->getToggleState();
            settingsEdited();
        };
        content.addAndMakeVisible (*moduleButtons[i]);
    }

    // The Channel Strip switch is the opposite of "bypass all": on = the strip is active.
    channelStripButton.setToggleState (true, juce::dontSendNotification);
    channelStripButton.onClick = [this]
    {
        current.bypassAll = ! channelStripButton.getToggleState();
        settingsEdited();
    };
    addAndMakeVisible (channelStripButton);

    presetLabel.setFont (juce::FontOptions (12.0f));
    presetLabel.setColour (juce::Label::textColourId, colours::mutedText);
    presetLabel.setMinimumHorizontalScale (1.0f);   // a long name is cut with "..." instead of squeezed
    addAndMakeVisible (presetLabel);

    presetsButton.setTooltip ("Save and load channel strip presets");
    presetsButton.onClick = [this] { showPresetsMenu(); };
    addAndMakeVisible (presetsButton);

    detectorHighPassButton.setTooltip ("Gate detector high-pass, 120 Hz");
    eqHighPassButton.setTooltip ("Low Cut, 80 Hz, 12 dB/oct");
    phaseInvertButton.setTooltip ("Invert the phase (polarity)");

    setUpLabel (driveLabel, "Drive");
    setUpLabel (toneLabel, "Tone");
    content.addAndMakeVisible (driveLabel);
    content.addAndMakeVisible (toneLabel);

    setUpSlider (driveSlider, ChannelStripSettings::tapeDriveMinDb, ChannelStripSettings::tapeDriveMaxDb, 0.1,
                 ChannelStripSettings::tapeDriveDefaultDb, " dB");
    setUpSlider (toneSlider, 0.0, 100.0, 1.0, ChannelStripSettings::tapeToneDefault * 100.0, " %");

    driveSlider.onValueChange = [this]
    {
        current.tapeDriveDb = (float) driveSlider.getValue();
        settingsEdited();
    };

    toneSlider.onValueChange = [this]
    {
        current.tapeTone = (float) (toneSlider.getValue() / 100.0);
        settingsEdited();
    };

    content.addAndMakeVisible (driveSlider);
    content.addAndMakeVisible (toneSlider);

    setUpLabel (gainLabel, "Gain");
    content.addAndMakeVisible (gainLabel);

    setUpSlider (gainSlider, ChannelStripSettings::clipGainMinDb, ChannelStripSettings::clipGainMaxDb, 0.1, 0.0, " dB");
    gainSlider.onValueChange = [this]
    {
        current.clipGainDb = (float) gainSlider.getValue();
        settingsEdited();
    };
    content.addAndMakeVisible (gainSlider);

    setUpLabel (gateMeterLabel, "GR");
    content.addAndMakeVisible (gateMeterLabel);
    content.addAndMakeVisible (gateMeter);

    setUpLabel (thresholdLabel, "Thresh.");
    setUpLabel (ratioLabel, "Ratio");
    content.addAndMakeVisible (thresholdLabel);
    content.addAndMakeVisible (ratioLabel);

    setUpSlider (thresholdSlider, ChannelStripSettings::gateThresholdMinDb, ChannelStripSettings::gateThresholdMaxDb, 0.1,
                 ChannelStripSettings::gateThresholdDefaultDb, " dB");
    thresholdSlider.onValueChange = [this]
    {
        current.gateThresholdDb = (float) thresholdSlider.getValue();
        settingsEdited();
    };
    content.addAndMakeVisible (thresholdSlider);

    // The ratio has three steps, shown by name: Low 1.5:1, Mid 2:1, High 4:1.
    setUpSlider (ratioSlider, ChannelStripSettings::gateRatioLow, ChannelStripSettings::gateRatioHigh, 1.0,
                 ChannelStripSettings::gateRatioMid, {});
    ratioSlider.textFromValueFunction = [] (double value)
    {
        static const char* names[] = { "Low", "Mid", "High" };
        return juce::String (names[juce::jlimit (0, 2, juce::roundToInt (value))]);
    };
    ratioSlider.valueFromTextFunction = [] (const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        return t.startsWith ("l") ? 0.0 : (t.startsWith ("h") ? 2.0 : (t.startsWith ("m") ? 1.0 : t.getDoubleValue()));
    };
    ratioSlider.onValueChange = [this]
    {
        current.gateRatio = juce::jlimit (0, 2, juce::roundToInt (ratioSlider.getValue()));
        settingsEdited();
    };
    content.addAndMakeVisible (ratioSlider);

    detectorHighPassButton.onClick = [this]
    {
        current.gateDetectorHighPass = detectorHighPassButton.getToggleState();
        settingsEdited();
    };
    content.addAndMakeVisible (detectorHighPassButton);

    setUpLabel (compMeterLabel, "GR");
    content.addAndMakeVisible (compMeterLabel);
    content.addAndMakeVisible (compMeter);

    setUpLabel (compThresholdLabel, "Thresh.");
    setUpLabel (compRatioLabel, "Ratio");
    setUpLabel (compAttackLabel, "Attack");
    setUpLabel (compReleaseLabel, "Release");
    setUpLabel (compMakeupLabel, "Makeup");

    setUpSlider (compThresholdSlider, ChannelStripSettings::compThresholdMinDb, ChannelStripSettings::compThresholdMaxDb, 0.1,
                 ChannelStripSettings::compThresholdDefaultDb, " dB");
    setUpSlider (compRatioSlider, ChannelStripSettings::compRatioMin, ChannelStripSettings::compRatioMax, 0.1,
                 ChannelStripSettings::compRatioDefault, " :1");
    setUpSlider (compAttackSlider, ChannelStripSettings::compAttackMinMs, ChannelStripSettings::compAttackMaxMs, 0.1,
                 ChannelStripSettings::compAttackDefaultMs, " ms");
    setUpSlider (compReleaseSlider, ChannelStripSettings::compReleaseMinMs, ChannelStripSettings::compReleaseMaxMs, 1.0,
                 ChannelStripSettings::compReleaseDefaultMs, " ms");
    setUpSlider (compMakeupSlider, ChannelStripSettings::compMakeupMinDb, ChannelStripSettings::compMakeupMaxDb, 0.1,
                 ChannelStripSettings::compMakeupDefaultDb, " dB");

    // Ratio, attack and release are more useful with more room at the low end.
    compRatioSlider.setSkewFactorFromMidPoint (4.0);
    compAttackSlider.setSkewFactorFromMidPoint (5.0);
    compReleaseSlider.setSkewFactorFromMidPoint (120.0);

    compThresholdSlider.onValueChange = [this] { current.compThresholdDb = (float) compThresholdSlider.getValue(); settingsEdited(); };
    compRatioSlider.onValueChange     = [this] { current.compRatio = (float) compRatioSlider.getValue(); settingsEdited(); };
    compAttackSlider.onValueChange    = [this] { current.compAttackMs = (float) compAttackSlider.getValue(); settingsEdited(); };
    compReleaseSlider.onValueChange   = [this] { current.compReleaseMs = (float) compReleaseSlider.getValue(); settingsEdited(); };
    compMakeupSlider.onValueChange    = [this] { current.compMakeupDb = (float) compMakeupSlider.getValue(); settingsEdited(); };

    for (auto* label : { &compThresholdLabel, &compRatioLabel, &compAttackLabel, &compReleaseLabel, &compMakeupLabel })
        content.addAndMakeVisible (label);

    for (auto* slider : { &compThresholdSlider, &compRatioSlider, &compAttackSlider, &compReleaseSlider, &compMakeupSlider })
        content.addAndMakeVisible (slider);

    setUpLabel (limiterMeterLabel, "GR");
    setUpLabel (limiterCeilingLabel, "Ceiling");
    content.addAndMakeVisible (limiterMeterLabel);
    content.addAndMakeVisible (limiterMeter);
    content.addAndMakeVisible (limiterCeilingLabel);

    // The ceiling has three steps, shown by name: -6, -3 and -1 dBFS.
    setUpSlider (limiterCeilingSlider, 0.0, 2.0, 1.0, ChannelStripSettings::limiterCeilingDefault, {});
    limiterCeilingSlider.textFromValueFunction = [] (double value)
    {
        const int index = juce::jlimit (0, 2, juce::roundToInt (value));
        return juce::String (juce::roundToInt (ChannelStripSettings::limiterCeilingDb[(size_t) index])) + " dBFS";
    };
    limiterCeilingSlider.valueFromTextFunction = [] (const juce::String& text)
    {
        const int dB = juce::roundToInt (text.trim().getDoubleValue());
        return dB <= -5 ? 0.0 : (dB >= -2 ? 2.0 : 1.0);
    };
    limiterCeilingSlider.onValueChange = [this]
    {
        current.limiterCeiling = juce::jlimit (0, 2, juce::roundToInt (limiterCeilingSlider.getValue()));
        settingsEdited();
    };
    content.addAndMakeVisible (limiterCeilingSlider);

    eqHighPassButton.onClick = [this]
    {
        current.eqHighPass = eqHighPassButton.getToggleState();
        settingsEdited();
    };
    content.addAndMakeVisible (eqHighPassButton);

    static const char* bandNames[4] = { "Low shelf", "Low-mid bell", "High-mid bell", "High shelf" };

    for (size_t i = 0; i < 4; ++i)
    {
        setUpLabel (eqBandLabels[i], bandNames[i]);
        setUpLabel (eqFreqLabels[i], "Freq");
        setUpLabel (eqGainLabels[i], "Gain");
        content.addAndMakeVisible (eqBandLabels[i]);
        content.addAndMakeVisible (eqFreqLabels[i]);
        content.addAndMakeVisible (eqGainLabels[i]);

        const double lo = (double) ChannelStripSettings::eqFreqMinHz[i];
        const double hi = (double) ChannelStripSettings::eqFreqMaxHz[i];

        setUpSlider (eqFreqSliders[i], lo, hi, 1.0, (double) ChannelStripSettings::eqFreqDefaultHz[i], "");   // no suffix: textFromValueFunction adds Hz / kHz
        eqFreqSliders[i].setSkewFactorFromMidPoint (std::sqrt (lo * hi));       // a logarithmic sweep
        eqFreqSliders[i].textFromValueFunction = [] (double v)
        {
            return v >= 1000.0 ? juce::String (v / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        };
        eqFreqSliders[i].valueFromTextFunction = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            return t.contains ("k") ? t.getDoubleValue() * 1000.0 : t.getDoubleValue();
        };
        eqFreqSliders[i].onValueChange = [this, i]
        {
            current.eqFreqHz[i] = (float) eqFreqSliders[i].getValue();
            settingsEdited();
        };

        setUpSlider (eqGainSliders[i], ChannelStripSettings::eqGainMinDb, ChannelStripSettings::eqGainMaxDb, 0.1, 0.0, " dB");
        eqGainSliders[i].onValueChange = [this, i]
        {
            current.eqGainDb[i] = (float) eqGainSliders[i].getValue();
            settingsEdited();
        };

        content.addAndMakeVisible (eqFreqSliders[i]);
        content.addAndMakeVisible (eqGainSliders[i]);
    }

    phaseInvertButton.onClick = [this]
    {
        current.phaseInvert = phaseInvertButton.getToggleState();
        settingsEdited();
    };
    content.addAndMakeVisible (phaseInvertButton);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    viewport.setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);

    showSettings();
}

void StripPanel::setReductionMeters (float gateReductionDb, float compressorReductionDb, float limiterReductionDb)
{
    const bool limiterOn = current.enabled[(size_t) StripModule::limiter] && ! isBypassed();
    limiterMeter.setReduction (limiterOn ? limiterReductionDb : 0.0f);

    const bool gateOn = current.enabled[(size_t) StripModule::gateExpander] && ! isBypassed();
    const bool compOn = current.enabled[(size_t) StripModule::compressor] && ! isBypassed();

    gateMeter.setReduction (gateOn ? gateReductionDb : 0.0f);
    compMeter.setReduction (compOn ? compressorReductionDb : 0.0f);
}

void StripPanel::setTrack (const TrackInfo& track, const DeviceProfile& profile)
{
    const auto& layout = profile.getTrack (track.index);
    const auto id = layout.isMain ? juce::String ("Main") : "Track " + juce::String (layout.label);

    trackLabel.setText (track.name == id ? id : id + " - " + track.name, juce::dontSendNotification);
    heading.setText (track.numChannels == 2 ? "CHANNEL STRIP - STEREO" : "CHANNEL STRIP - MONO", juce::dontSendNotification);

    current = track.strip;
    shownTrack = juce::jlimit (0, (int) presetNames.size() - 1, track.index);
    updatePresetLabel();
    showSettings();
}

void StripPanel::clearPresetNames()
{
    for (auto& n : presetNames)
        n = {};

    updatePresetLabel();
}

void StripPanel::setPresetName (const juce::String& name)
{
    presetNames[(size_t) shownTrack] = name;
    updatePresetLabel();
}

void StripPanel::updatePresetLabel()
{
    const auto& name = presetNames[(size_t) shownTrack];
    presetLabel.setText ("Preset: " + (name.isEmpty() ? juce::String ("None") : name), juce::dontSendNotification);
}

void StripPanel::showSettings()
{
    for (size_t i = 0; i < moduleButtons.size(); ++i)
        moduleButtons[i]->setToggleState (current.enabled[i], juce::dontSendNotification);

    channelStripButton.setToggleState (! isBypassed(), juce::dontSendNotification);
    channelStripButton.setEnabled (! allStripsOff);   // while All Channel Strips is off, this switch is locked (it shows off)
    driveSlider.setValue (current.tapeDriveDb, juce::dontSendNotification);
    toneSlider.setValue (current.tapeTone * 100.0, juce::dontSendNotification);
    gainSlider.setValue (current.clipGainDb, juce::dontSendNotification);
    phaseInvertButton.setToggleState (current.phaseInvert, juce::dontSendNotification);
    thresholdSlider.setValue (current.gateThresholdDb, juce::dontSendNotification);
    ratioSlider.setValue (current.gateRatio, juce::dontSendNotification);
    detectorHighPassButton.setToggleState (current.gateDetectorHighPass, juce::dontSendNotification);
    compThresholdSlider.setValue (current.compThresholdDb, juce::dontSendNotification);
    compRatioSlider.setValue (current.compRatio, juce::dontSendNotification);
    compAttackSlider.setValue (current.compAttackMs, juce::dontSendNotification);
    compReleaseSlider.setValue (current.compReleaseMs, juce::dontSendNotification);
    compMakeupSlider.setValue (current.compMakeupDb, juce::dontSendNotification);
    eqHighPassButton.setToggleState (current.eqHighPass, juce::dontSendNotification);
    limiterCeilingSlider.setValue (current.limiterCeiling, juce::dontSendNotification);

    for (size_t i = 0; i < 4; ++i)
    {
        eqFreqSliders[i].setValue (current.eqFreqHz[i], juce::dontSendNotification);
        eqGainSliders[i].setValue (current.eqGainDb[i], juce::dontSendNotification);
    }
    updateEnabledStates();
}

void StripPanel::updateEnabledStates()
{
    const bool tapeOn = current.enabled[(size_t) StripModule::tapeSaturation] && ! isBypassed();

    driveSlider.setEnabled (tapeOn);
    toneSlider.setEnabled (tapeOn);
    driveLabel.setEnabled (tapeOn);
    toneLabel.setEnabled (tapeOn);
    driveLabel.setAlpha (tapeOn ? 1.0f : 0.5f);
    toneLabel.setAlpha (tapeOn ? 1.0f : 0.5f);

    const bool gainOn = current.enabled[(size_t) StripModule::gain] && ! isBypassed();

    gainSlider.setEnabled (gainOn);
    gainLabel.setEnabled (gainOn);
    phaseInvertButton.setEnabled (gainOn);
    gainLabel.setAlpha (gainOn ? 1.0f : 0.5f);
    phaseInvertButton.setAlpha (gainOn ? 1.0f : 0.5f);

    const bool gateOn = current.enabled[(size_t) StripModule::gateExpander] && ! isBypassed();

    thresholdSlider.setEnabled (gateOn);
    ratioSlider.setEnabled (gateOn);
    thresholdLabel.setEnabled (gateOn);
    ratioLabel.setEnabled (gateOn);
    detectorHighPassButton.setEnabled (gateOn);
    thresholdLabel.setAlpha (gateOn ? 1.0f : 0.5f);
    ratioLabel.setAlpha (gateOn ? 1.0f : 0.5f);
    detectorHighPassButton.setAlpha (gateOn ? 1.0f : 0.5f);
    gateMeter.setAlpha (gateOn ? 1.0f : 0.5f);
    gateMeterLabel.setAlpha (gateOn ? 1.0f : 0.5f);

    const bool compOn = current.enabled[(size_t) StripModule::compressor] && ! isBypassed();

    const bool eqOn = current.enabled[(size_t) StripModule::eq] && ! isBypassed();

    eqHighPassButton.setEnabled (eqOn);
    eqHighPassButton.setAlpha (eqOn ? 1.0f : 0.5f);

    for (size_t i = 0; i < 4; ++i)
    {
        for (auto* component : std::initializer_list<juce::Component*> { &eqBandLabels[i], &eqFreqLabels[i], &eqGainLabels[i],
                                                                         &eqFreqSliders[i], &eqGainSliders[i] })
        {
            component->setEnabled (eqOn);
            component->setAlpha (eqOn ? 1.0f : 0.5f);
        }
    }

    const bool limiterOn = current.enabled[(size_t) StripModule::limiter] && ! isBypassed();

    limiterCeilingSlider.setEnabled (limiterOn);
    limiterCeilingLabel.setEnabled (limiterOn);
    limiterMeterLabel.setEnabled (limiterOn);
    limiterCeilingSlider.setAlpha (limiterOn ? 1.0f : 0.5f);
    limiterCeilingLabel.setAlpha (limiterOn ? 1.0f : 0.5f);
    limiterMeterLabel.setAlpha (limiterOn ? 1.0f : 0.5f);
    limiterMeter.setAlpha (limiterOn ? 1.0f : 0.5f);

    compMeter.setAlpha (compOn ? 1.0f : 0.5f);
    compMeterLabel.setAlpha (compOn ? 1.0f : 0.5f);

    for (auto* slider : { &compThresholdSlider, &compRatioSlider, &compAttackSlider, &compReleaseSlider, &compMakeupSlider })
        slider->setEnabled (compOn);

    for (auto* label : { &compThresholdLabel, &compRatioLabel, &compAttackLabel, &compReleaseLabel, &compMakeupLabel })
    {
        label->setEnabled (compOn);
        label->setAlpha (compOn ? 1.0f : 0.5f);
    }

    for (auto& button : moduleButtons)
        button->setAlpha (isBypassed() ? 0.5f : 1.0f);
}

void StripPanel::settingsEdited()
{
    updateEnabledStates();

    if (onSettingsChanged)
        onSettingsChanged (current);
}

void StripPanel::Content::paint (juce::Graphics& g)
{
    // Each module sits in a rounded rectangle with a 1 px orange outline, so its controls stay together.
    g.setColour (colours::accent);

    for (const auto& frame : moduleFrames)
        g.drawRoundedRectangle (frame.toFloat().reduced (0.5f), 9.0f, 1.0f);
}

void StripPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::stripPanel);
}

void StripPanel::resized()
{
    auto b = getLocalBounds().reduced (10);
    auto headingRow = b.removeFromTop (22);
    presetsButton.setBounds (headingRow.removeFromRight (62));      // to the right of the CHANNEL STRIP text
    heading.setBounds (headingRow);
    trackLabel.setBounds (b.removeFromTop (28));
    channelStripButton.setBounds (b.removeFromTop (30));
    presetLabel.setBounds (b.removeFromTop (18));
    b.removeFromTop (6);

    viewport.setBounds (getLocalBounds().withTop (b.getY()));

    // The width of the scrolling area leaves room for the scroll bar even while it is hidden (no jumping layout).
    const int width = juce::jmax (100, viewport.getWidth() - viewport.getScrollBarThickness());
    content.setSize (width, layoutContent (width));
}

/** Places the controls of every module in the scrolling area and returns the height they need. */
int StripPanel::layoutContent (int width)
{
    const int margin = 6;          // between the panel edge and a module's outline
    const int framePad = 14;       // between a module's outline and its controls
    const int labelWidth = 52;
    int y = 4;
    int frameTop = 0;

    content.moduleFrames.clear();

    const auto row = [&] (int height)
    {
        juce::Rectangle<int> r (margin + framePad, y, width - 2 * (margin + framePad), height);
        y += height;
        return r;
    };

    const auto labelledRow = [&] (juce::Label& label, juce::Component& control)
    {
        auto r = row (26);
        label.setBounds (r.removeFromLeft (labelWidth));
        control.setBounds (r);
    };

    const auto beginModule = [&]
    {
        frameTop = y;
        y += 8;
    };

    const auto endModule = [&]
    {
        y += 8;
        content.moduleFrames.push_back ({ margin, frameTop, width - 2 * margin, y - frameTop });
        y += 8;
    };

    // Tape Saturation
    beginModule();
    moduleButtons[0]->setBounds (row (32));
    labelledRow (driveLabel, driveSlider);
    labelledRow (toneLabel, toneSlider);
    endModule();

    // Track Gain
    beginModule();
    moduleButtons[1]->setBounds (row (32));
    labelledRow (gainLabel, gainSlider);
    phaseInvertButton.setBounds (row (26));
    endModule();

    // Gate / Expander: the gain reduction meter sits just above Threshold.
    beginModule();
    moduleButtons[2]->setBounds (row (32));
    labelledRow (gateMeterLabel, gateMeter);
    labelledRow (thresholdLabel, thresholdSlider);
    labelledRow (ratioLabel, ratioSlider);
    detectorHighPassButton.setBounds (row (26));
    endModule();

    // Compressor: the gain reduction meter sits just above Threshold.
    beginModule();
    moduleButtons[3]->setBounds (row (32));
    labelledRow (compMeterLabel, compMeter);
    labelledRow (compThresholdLabel, compThresholdSlider);
    labelledRow (compRatioLabel, compRatioSlider);
    labelledRow (compAttackLabel, compAttackSlider);
    labelledRow (compReleaseLabel, compReleaseSlider);
    labelledRow (compMakeupLabel, compMakeupSlider);
    endModule();

    // EQ: the low cut switch, then four bands, each with a caption, Freq and Gain.
    beginModule();
    moduleButtons[4]->setBounds (row (32));
    eqHighPassButton.setBounds (row (26));

    for (size_t i = 0; i < 4; ++i)
    {
        eqBandLabels[i].setBounds (row (20));
        labelledRow (eqFreqLabels[i], eqFreqSliders[i]);
        labelledRow (eqGainLabels[i], eqGainSliders[i]);
        y += 2;
    }

    endModule();

    // Limiter: the gain reduction meter sits just above Ceiling.
    beginModule();
    moduleButtons[5]->setBounds (row (32));
    labelledRow (limiterMeterLabel, limiterMeter);
    labelledRow (limiterCeilingLabel, limiterCeilingSlider);
    endModule();

    content.repaint();
    return y;
}
// =========================================================================================================
// User presets: Documents/Aravel/Presets/<Name>.preset (JSON). See project/StripPreset.h.
// =========================================================================================================

namespace
{
enum PresetMenuId { menuSave = 1, menuOpenFolder = 2, menuNothing = 3,
                    menuLoadBase = 100,        // 100 ... 299: load preset i
                    menuDeleteBase = 1000 };   // 1000 ... 1199: delete preset i

constexpr int maxPresetsInMenu = 200;

void showPresetWarning (const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, message);
}

juce::String loadProblemTitle (strippreset::Problem p)
{
    switch (p)
    {
        case strippreset::Problem::missing:      return "Preset not found";
        case strippreset::Problem::damaged:      return "Preset file is damaged";
        case strippreset::Problem::notAPreset:   return "Not a matching preset";
        case strippreset::Problem::newerVersion: return "Preset is from a newer Aravel";
        case strippreset::Problem::none:         break;
    }

    return "Preset cannot be loaded";
}
} // namespace

void StripPanel::reportStatus (const juce::String& message)
{
    if (onStatusMessage)
        onStatusMessage (message);
}

juce::PopupMenu StripPanel::createPresetMenu (int idBase)
{
    juce::PopupMenu menu;
    menu.addItem (idBase + menuSave, "Save Preset As...");
    menu.addSeparator();

    menuPresets = strippreset::listPresets (apppaths::getPresetsFolder());

    juce::PopupMenu deleteMenu;
    const int shown = juce::jmin ((int) menuPresets.size(), maxPresetsInMenu);

    if (shown == 0)
    {
        menu.addItem (idBase + menuNothing, "(no presets saved yet)", false, false);
    }
    else
    {
        for (int i = 0; i < shown; ++i)
        {
            const auto name = strippreset::getDisplayName (menuPresets[(size_t) i]);
            menu.addItem (idBase + menuLoadBase + i, name);
            deleteMenu.addItem (idBase + menuDeleteBase + i, name);
        }

        if ((int) menuPresets.size() > shown)
            menu.addItem (idBase + menuNothing, "... " + juce::String ((int) menuPresets.size() - shown) + " more in the presets folder", false, false);
    }

    menu.addSeparator();
    menu.addSubMenu ("Delete Preset", deleteMenu, shown > 0);
    menu.addItem (idBase + menuOpenFolder, "Open Presets Folder");
    return menu;
}

void StripPanel::showPresetsMenu()
{
    createPresetMenu (0).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetsButton),
                                        [safe = juce::Component::SafePointer<StripPanel> (this)] (int result)
                                        {
                                            if (safe != nullptr && result != 0)
                                                safe->handlePresetMenuResult (result);
                                        });
}

void StripPanel::handlePresetMenuResult (int id)
{
    if (id == menuSave)
    {
        askPresetName (current, lastPresetName, {});
    }
    else if (id == menuOpenFolder)
    {
        openPresetsFolder();
    }
    else if (id >= menuLoadBase && id < menuLoadBase + maxPresetsInMenu)
    {
        const auto index = (size_t) (id - menuLoadBase);

        if (index < menuPresets.size())
            loadPreset (menuPresets[index]);
    }
    else if (id >= menuDeleteBase && id < menuDeleteBase + maxPresetsInMenu)
    {
        const auto index = (size_t) (id - menuDeleteBase);

        if (index < menuPresets.size())
            askDeletePreset (menuPresets[index]);
    }
}

/** Step 1 of Save As: the name. `problem` (when not empty) says why the last name could not be used. */
void StripPanel::askPresetName (const ChannelStripSettings& snapshot, const juce::String& initialName, const juce::String& problem)
{
    juce::String message = "Save the channel strip settings of " + trackLabel.getText() + " as a preset in\n"
                         + apppaths::getPresetsFolder().getFullPathName() + "\n\nThe Channel Strip on/off switch is not stored in a preset.";

    if (problem.isNotEmpty())
        message = problem + "\n\n" + message;

    auto* window = new juce::AlertWindow ("Save Channel Strip Preset", message, problem.isNotEmpty() ? juce::MessageBoxIconType::WarningIcon
                                                                                                     : juce::MessageBoxIconType::QuestionIcon);
    window->addTextEditor ("name", initialName, "Preset name:");

    if (auto* editor = window->getTextEditor ("name"))
    {
        editor->setInputRestrictions (strippreset::maxNameLength);
        editor->selectAll();
    }

    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<juce::AlertWindow> safeWindow (window);

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<StripPanel> (this), safeWindow, snapshot] (int result)
        {
            if (safe == nullptr || safeWindow == nullptr || result != 1)
                return;

            safe->savePresetNamed (snapshot, safeWindow->getTextEditorContents ("name"));
        }),
        true);
}

/** Step 2 of Save As: check the name, warn before an existing preset is replaced. */
void StripPanel::savePresetNamed (const ChannelStripSettings& snapshot, const juce::String& typed)
{
    const auto name = strippreset::cleanName (typed);

    if (name.isEmpty())
    {
        askPresetName (snapshot, typed, "\"" + typed.trim() + "\" cannot be used as a preset name. Please type a name made of letters, "
                                        "digits or spaces (not only dots or characters that file names do not allow).");
        return;
    }

    const auto file = strippreset::getPresetFile (apppaths::getPresetsFolder(), name);

    if (! file.exists())
    {
        writePreset (snapshot, file);
        return;
    }

    auto* window = new juce::AlertWindow ("Replace preset?",
                                          "A preset named \"" + name + "\" already exists.\n\n"
                                          "If you replace it, its saved settings are lost for good.",
                                          juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Replace", 1);
    window->addButton ("Choose another name", 2);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<StripPanel> (this), snapshot, file, name] (int result)
        {
            if (safe == nullptr)
                return;

            if (result == 1)
                safe->writePreset (snapshot, file);
            else if (result == 2)
                safe->askPresetName (snapshot, name, {});
        }),
        true);
}

void StripPanel::writePreset (const ChannelStripSettings& snapshot, const juce::File& file)
{
    juce::String error;

    if (! strippreset::save (snapshot, file, error))
    {
        showPresetWarning ("Preset not saved", error);
        return;
    }

    lastPresetName = strippreset::getDisplayName (file);
    setPresetName (lastPresetName);   // the shown strip now matches this preset
    reportStatus ("Preset \"" + lastPresetName + "\" saved");
}

void StripPanel::loadPreset (const juce::File& file)
{
    const auto name = strippreset::getDisplayName (file);
    const auto result = strippreset::load (file);

    if (! result.ok)
    {
        showPresetWarning (loadProblemTitle (result.problem),
                           "The preset \"" + name + "\" was not loaded.\n\n" + result.error
                           + "\n\nThe settings of " + trackLabel.getText() + " were not changed.");
        return;
    }

    // The Channel Strip switch is not part of a preset: it stays as it is.
    auto loaded = result.strip;
    loaded.bypassAll = current.bypassAll;

    current = loaded;
    showSettings();
    settingsEdited();

    lastPresetName = name;
    setPresetName (name);
    reportStatus ("Preset \"" + name + "\" loaded into " + trackLabel.getText());
}

void StripPanel::askDeletePreset (const juce::File& file)
{
    const auto name = strippreset::getDisplayName (file);

    auto* window = new juce::AlertWindow ("Delete preset?",
                                          "Delete the preset \"" + name + "\"?\n\nThe file is deleted for good. Tracks that already use its settings keep them.",
                                          juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Delete", 1);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<StripPanel> (this), file, name] (int result)
        {
            if (safe == nullptr || result != 1)
                return;

            if (! file.existsAsFile())
            {
                showPresetWarning ("Preset not found", "The preset \"" + name + "\" does not exist any more.");
                return;
            }

            if (! file.deleteFile())
            {
                showPresetWarning ("Preset not deleted", "The preset file \"" + file.getFileName() + "\" cannot be deleted (is it write-protected?).");
                return;
            }

            safe->reportStatus ("Preset \"" + name + "\" deleted");
        }),
        true);
}

void StripPanel::openPresetsFolder()
{
    const auto folder = apppaths::getPresetsFolder();

    if (! folder.createDirectory().wasOk())
    {
        showPresetWarning ("Presets folder", "The folder \"" + folder.getFullPathName() + "\" cannot be created.");
        return;
    }

    folder.revealToUser();
}

void StripPanel::setAllStripsOff (bool off)
{
    if (allStripsOff == off)
        return;

    allStripsOff = off;
    showSettings();
}
} // namespace ts9
