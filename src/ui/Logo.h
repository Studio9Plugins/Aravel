#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/Colours.h"

namespace ts9
{
/** The logo at the left of the header: "ARAVEL - MTR" in the accent colour, followed by a smaller "by Studio9". */
class Logo : public juce::Component
{
public:
    Logo() { setInterceptsMouseClicks (false, false); }

    void paint (juce::Graphics& g) override
    {
        juce::AttributedString text;
        text.setJustification (juce::Justification::centredLeft);
        text.setWordWrap (juce::AttributedString::none);
        text.append ("ARAVEL - MTR", juce::FontOptions (17.0f, juce::Font::bold), colours::accent);
        text.append ("  by Studio9", juce::FontOptions (11.0f), colours::mutedText);
        text.draw (g, getLocalBounds().toFloat());
    }
};
} // namespace ts9
