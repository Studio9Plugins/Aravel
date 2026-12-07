#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "project/Take.h"
#include "ui/Colours.h"

namespace ts9
{
/** The Takes button of a track header: a picture with the number of takes to its right ("3/16"). It is a toggle:
    on shows the take lanes under the track. Disabled (dimmed) while the track has no takes. */
class TakesButton : public juce::Button
{
public:
    TakesButton (const juce::String& tooltip, const void* imageData, int imageSize)
        : juce::Button (tooltip),
          image (juce::ImageCache::getFromMemory (imageData, imageSize))
    {
        setTooltip (tooltip);
        setClickingTogglesState (true);
    }

    void setTakeCount (int newCount)
    {
        if (count != newCount)
        {
            count = newCount;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        const float alpha = isEnabled() ? 1.0f : 0.35f;

        if (getToggleState())
            g.setColour (colours::accent.darker (0.4f).withMultipliedAlpha (alpha));
        else
            g.setColour ((isMouseOver || isButtonDown ? colours::headerSelected : colours::headerBg).withMultipliedAlpha (alpha));

        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::border.withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (b, 4.0f, 1.0f);

        auto inner = getLocalBounds().reduced (4, 2);
        auto pictureArea = inner.removeFromLeft (inner.getHeight()).toFloat();
        inner.removeFromLeft (4);

        if (image.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.setOpacity (alpha);
            g.drawImage (image, pictureArea, juce::RectanglePlacement::centred);
        }

        g.setColour ((getToggleState() ? colours::text : colours::mutedText).withMultipliedAlpha (alpha));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (juce::String (count) + "/" + juce::String (maxTakesPerTrack), inner,
                    juce::Justification::centredLeft, false);
    }

private:
    juce::Image image;
    int count = 0;
};
} // namespace ts9
