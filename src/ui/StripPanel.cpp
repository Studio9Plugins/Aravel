#include "ui/StripPanel.h"
#include "ui/Colours.h"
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
    heading.setFont (juce::FontOptions (11.0f));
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

    detectorHighPassButton.setTooltip ("Gate detector high-pass, 120 Hz");
    eqHighPassButton.setTooltip ("High-pass (low cut), 80 Hz, 12 dB/oct");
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
    const bool limiterOn = current.enabled[(size_t) StripModule::limiter] && ! current.bypassAll;
    limiterMeter.setReduction (limiterOn ? limiterReductionDb : 0.0f);

    const bool gateOn = current.enabled[(size_t) StripModule::gateExpander] && ! current.bypassAll;
    const bool compOn = current.enabled[(size_t) StripModule::compressor] && ! current.bypassAll;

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
    showSettings();
}

void StripPanel::showSettings()
{
    for (size_t i = 0; i < moduleButtons.size(); ++i)
        moduleButtons[i]->setToggleState (current.enabled[i], juce::dontSendNotification);

    channelStripButton.setToggleState (! current.bypassAll, juce::dontSendNotification);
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
    const bool tapeOn = current.enabled[(size_t) StripModule::tapeSaturation] && ! current.bypassAll;

    driveSlider.setEnabled (tapeOn);
    toneSlider.setEnabled (tapeOn);
    driveLabel.setEnabled (tapeOn);
    toneLabel.setEnabled (tapeOn);
    driveLabel.setAlpha (tapeOn ? 1.0f : 0.5f);
    toneLabel.setAlpha (tapeOn ? 1.0f : 0.5f);

    const bool gainOn = current.enabled[(size_t) StripModule::gain] && ! current.bypassAll;

    gainSlider.setEnabled (gainOn);
    gainLabel.setEnabled (gainOn);
    phaseInvertButton.setEnabled (gainOn);
    gainLabel.setAlpha (gainOn ? 1.0f : 0.5f);
    phaseInvertButton.setAlpha (gainOn ? 1.0f : 0.5f);

    const bool gateOn = current.enabled[(size_t) StripModule::gateExpander] && ! current.bypassAll;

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

    const bool compOn = current.enabled[(size_t) StripModule::compressor] && ! current.bypassAll;

    const bool eqOn = current.enabled[(size_t) StripModule::eq] && ! current.bypassAll;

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

    const bool limiterOn = current.enabled[(size_t) StripModule::limiter] && ! current.bypassAll;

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
        button->setAlpha (current.bypassAll ? 0.5f : 1.0f);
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
    heading.setBounds (b.removeFromTop (20));
    trackLabel.setBounds (b.removeFromTop (28));
    channelStripButton.setBounds (b.removeFromTop (30));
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
} // namespace ts9
