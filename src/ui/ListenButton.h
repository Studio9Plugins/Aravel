#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ts9
{
/** A headphone that fills the square `area`. */
inline void drawHeadphone (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
{
    const float size = area.getWidth();
    const float radius = size * 0.40f;
    const float cupWidth = size * 0.24f, cupHeight = size * 0.40f;
    const auto centre = juce::Point<float> (area.getCentreX(), area.getY() + size * 0.55f);

    g.setColour (colour);

    // The headband: the upper half of a circle (angles are clockwise from the top), then an ear cup at each end.
    juce::Path band;
    band.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                        -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.strokePath (band, juce::PathStrokeType (1.6f));

    for (const float side : { -1.0f, 1.0f })
        g.fillRoundedRectangle (centre.x + side * radius - cupWidth * 0.5f, centre.y, cupWidth, cupHeight, 1.2f);
}

/** The listen button of a track header: looks like the R / M / S buttons, with a headphone instead of a letter
    (an "L" reads as the mixer's LIVE mode). On = the track plays on the monitor output. */
class ListenButton : public juce::TextButton
{
public:
    ListenButton() : juce::TextButton ("Listen") {}

    void paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown) override
    {
        const bool on = getToggleState();

        getLookAndFeel().drawButtonBackground (g, *this, findColour (on ? buttonOnColourId : buttonColourId), isMouseOver, isButtonDown);

        const auto bounds = getLocalBounds().toFloat();
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 7.0f;

        drawHeadphone (g, bounds.withSizeKeepingCentre (size, size),
                       findColour (on ? textColourOnId : textColourOffId).withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f));
    }
};
} // namespace ts9
