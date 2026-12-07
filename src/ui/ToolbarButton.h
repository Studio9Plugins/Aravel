#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ts9
{
/** A header toolbar button that shows a picture instead of text, with a tooltip.

    A plain button shows one picture. A button with a second picture (the Snap button) is a toggle: the toggle
    state decides which picture is shown, "on" or "off". A disabled button is drawn dimmed. */
class ToolbarButton : public juce::Button
{
public:
    /** A plain button. */
    ToolbarButton (const juce::String& tooltip, const void* data, int size)
        : juce::Button (tooltip),
          image (juce::ImageCache::getFromMemory (data, size))
    {
        setTooltip (tooltip);
    }

    /** A two-state button: the toggle state picks the picture (on / off). Clicking toggles it. */
    ToolbarButton (const juce::String& tooltip, const void* onData, int onSize, const void* offData, int offSize)
        : juce::Button (tooltip),
          image (juce::ImageCache::getFromMemory (offData, offSize)),
          onImage (juce::ImageCache::getFromMemory (onData, onSize))
    {
        setTooltip (tooltip);
        setClickingTogglesState (true);
    }

    /** Space between the button's edge and its picture (default 3 pixels). */
    void setIconPadding (float pixels)
    {
        iconPadding = pixels;
        repaint();
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        const auto& shown = (onImage.isValid() && getToggleState()) ? onImage : image;

        if (! shown.isValid())
            return;

        auto area = getLocalBounds().toFloat().reduced (iconPadding);

        if (isButtonDown)
            area = area.reduced (1.0f);

        float opacity = isMouseOver || isButtonDown ? 1.0f : 0.85f;

        if (! isEnabled())
            opacity = 0.3f;

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (opacity);
        g.drawImage (shown, area, juce::RectanglePlacement::centred);
    }

private:
    juce::Image image;     // the only picture, or the "off" picture of a two-state button
    float iconPadding = 3.0f;
    juce::Image onImage;   // the "on" picture of a two-state button (empty for a plain button)
};

/** A simple vertical bar between groups of toolbar buttons. */
class ToolbarSeparator : public juce::Component
{
public:
    static constexpr int width = 1;

    ToolbarSeparator() { setInterceptsMouseClicks (false, false); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff4a505a));
        g.fillRect (getLocalBounds().withSizeKeepingCentre (width, juce::jmin (getHeight(), 22)));
    }
};
} // namespace ts9
