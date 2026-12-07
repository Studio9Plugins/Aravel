#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ts9
{
/** A square transport button that shows a picture instead of text: the outline picture while idle, the filled
    picture while active. Active is set from outside (Play while playing, Record while recording, Stop while
    stopped) and also while the button is held down (the shuttle and skip buttons). */
class TransportButton : public juce::Button
{
public:
    TransportButton (const juce::String& tooltip, const void* idleData, int idleSize, const void* activeData, int activeSize)
        : juce::Button (tooltip),
          idleImage (juce::ImageCache::getFromMemory (idleData, idleSize)),
          activeImage (juce::ImageCache::getFromMemory (activeData, activeSize))
    {
        setTooltip (tooltip);
    }

    /** The state shown when the button is not held down. */
    void setActive (bool shouldBeActive)
    {
        if (active != shouldBeActive)
        {
            active = shouldBeActive;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        const auto& image = (active || isButtonDown) ? activeImage : idleImage;

        if (! image.isValid())
            return;

        auto area = getLocalBounds().toFloat().reduced (1.0f);

        if (isButtonDown)
            area = area.reduced (1.0f);

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (isMouseOver || isButtonDown || active ? 1.0f : 0.85f);
        g.drawImage (image, area, juce::RectanglePlacement::centred);
    }

private:
    juce::Image idleImage, activeImage;
    bool active = false;
};
} // namespace ts9
