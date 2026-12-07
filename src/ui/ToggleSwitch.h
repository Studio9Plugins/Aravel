#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/Colours.h"
#include "BinaryData.h"

namespace ts9
{
/** An on/off switch drawn from two pictures (ToggleOn / ToggleOff) with its text to the right of the switch.
    The pictures have empty margins, so they are cropped to the visible switch first.
    A module switch (isHeading) shows its text in bold capitals, like the title of a module. */
class ToggleSwitch : public juce::Button
{
public:
    ToggleSwitch (const juce::String& text, const void* onData, int onSize, const void* offData, int offSize,
                  bool isHeading = false)
        : juce::Button (text),
          onImage (cropped (juce::ImageCache::getFromMemory (onData, onSize))),
          offImage (cropped (juce::ImageCache::getFromMemory (offData, offSize))),
          heading (isHeading)
    {
        setClickingTogglesState (true);
        setWantsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    /** The usual one: the pictures ToggleOn.png / ToggleOff.png from Resources/assets. */
    explicit ToggleSwitch (const juce::String& text, bool isHeading = false)
        : ToggleSwitch (text, BinaryData::ToggleOn_png, BinaryData::ToggleOn_pngSize,
                        BinaryData::ToggleOff_png, BinaryData::ToggleOff_pngSize, isHeading)
    {
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        auto area = getLocalBounds();
        const auto& picture = getToggleState() ? onImage : offImage;

        if (picture.isValid())
        {
            // Size limits of the switch: module switches at most 32 px wide and 24 px high, the small ones 24 px wide.
            const float aspect = (float) picture.getWidth() / (float) picture.getHeight();
            const int maxWidth = heading ? 32 : 24;
            const int h = juce::jmin (area.getHeight() - 4, heading ? 24 : 18, juce::roundToInt ((float) maxWidth / aspect));
            const int w = juce::roundToInt ((float) h * aspect);
            const auto target = area.removeFromLeft (w).withSizeKeepingCentre (w, h).toFloat();

            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.setOpacity (isButtonDown ? 0.8f : (isMouseOver ? 1.0f : 0.95f));
            g.drawImage (picture, target, juce::RectanglePlacement::centred);
        }

        area.removeFromLeft (10);
        g.setColour (colours::text);

        if (heading)
        {
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (getButtonText().toUpperCase(), area, juce::Justification::centredLeft, true);
        }
        else
        {
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (getButtonText(), area, juce::Justification::centredLeft, true);
        }
    }

private:
    static juce::Image cropped (const juce::Image& source)
    {
        if (! source.isValid())
            return source;

        juce::Rectangle<int> content;

        for (int y = 0; y < source.getHeight(); ++y)
            for (int x = 0; x < source.getWidth(); ++x)
                if (source.getPixelAt (x, y).getAlpha() > 8)
                    content = content.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : content.getUnion ({ x, y, 1, 1 });

        return content.isEmpty() ? source : source.getClippedImage (content);
    }

    juce::Image onImage, offImage;
    bool heading;
};
} // namespace ts9
