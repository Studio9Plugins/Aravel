#include "ui/StripPanel.h"
#include "ui/Colours.h"

namespace ts9
{
StripPanel::StripPanel()
{
    static const char* names[numStripModules] = { "Tape Saturation", "Gain", "Gate / Expander", "Compressor", "5 Band EQ" };

    heading.setText ("CHANNEL STRIP", juce::dontSendNotification);
    heading.setColour (juce::Label::textColourId, colours::mutedText);
    heading.setFont (juce::FontOptions (11.0f));
    addAndMakeVisible (heading);

    trackLabel.setColour (juce::Label::textColourId, colours::text);
    trackLabel.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (trackLabel);

    for (size_t i = 0; i < moduleButtons.size(); ++i)
    {
        moduleButtons[i].setButtonText (names[i]);
        moduleButtons[i].setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (moduleButtons[i]);
    }

    addAndMakeVisible (bypassAllButton);
}

void StripPanel::setTrack (const TrackInfo& track, const DeviceProfile& profile)
{
    const auto& layout = profile.getTrack (track.index);
    const auto id = layout.isMain ? juce::String ("Main") : "Track " + juce::String (layout.label);

    trackLabel.setText (track.name == id ? id : id + " - " + track.name, juce::dontSendNotification);
    heading.setText (track.numChannels == 2 ? "CHANNEL STRIP - STEREO" : "CHANNEL STRIP - MONO", juce::dontSendNotification);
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
    b.removeFromTop (6);

    for (auto& button : moduleButtons)
        button.setBounds (b.removeFromTop (32));

    b.removeFromTop (8);
    bypassAllButton.setBounds (b.removeFromTop (28));
}
} // namespace ts9
