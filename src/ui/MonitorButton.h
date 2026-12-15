#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/Colours.h"
#include "ui/ListenButton.h"

namespace ts9
{
/** The monitor device in the header: a headphone, the name of the device that plays, and an arrow (a click opens the
    menu of devices). Dimmed while the monitor is off, orange while the chosen device is not there. */
class MonitorButton : public juce::Button
{
public:
    enum class Look { off, on, problem };

    MonitorButton() : juce::Button ("Monitor device") {}

    void setContent (const juce::String& newText, Look newLook)
    {
        if (text != newText || look != newLook)
        {
            text = newText;
            look = newLook;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        const auto b = getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (isMouseOver || isButtonDown ? colours::headerSelected : colours::panel);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::border);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);

        auto inner = getLocalBounds().reduced (6, 2);
        const auto colour = look == Look::on ? colours::text : look == Look::problem ? colours::accent : colours::mutedText;

        drawHeadphone (g, inner.removeFromLeft (14).toFloat().withSizeKeepingCentre (14.0f, 14.0f),
                       look == Look::on ? colours::monitor.brighter (0.3f) : colour);
        inner.removeFromLeft (6);

        const auto arrow = inner.removeFromRight (8).toFloat().withSizeKeepingCentre (8.0f, 4.0f);
        juce::Path p;
        p.addTriangle (arrow.getTopLeft(), arrow.getTopRight(), { arrow.getCentreX(), arrow.getBottom() });
        g.setColour (colours::mutedText);
        g.fillPath (p);
        inner.removeFromRight (4);

        g.setColour (colour);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (text, inner, juce::Justification::centredLeft, true);
    }

private:
    juce::String text;
    Look look = Look::off;
};
} // namespace ts9
