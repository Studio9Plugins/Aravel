#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include "dsp/ChannelStrip.h"
#include "project/Project.h"

namespace ts9
{
/** Left panel. Shows the channel strip of the selected track (placeholder UI). */
class StripPanel : public juce::Component
{
public:
    StripPanel();

    void setTrack (const TrackInfo& track, const DeviceProfile& profile);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Label heading, trackLabel;
    std::array<juce::ToggleButton, numStripModules> moduleButtons;
    juce::ToggleButton bypassAllButton { "Bypass all" };
};
} // namespace ts9
