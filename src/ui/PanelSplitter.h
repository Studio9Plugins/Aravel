#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "ui/Colours.h"

namespace ts9
{
/** Vertical drag handle between the channel strip panel and the track area.
    The owner clamps the requested position to the min/max width. */
class PanelSplitter : public juce::Component
{
public:
    PanelSplitter() { setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); }

    /** Called while dragging, with the x position (in the parent) the user is dragging to. */
    std::function<void (int)> onDragTo;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (isMouseOverOrDragging() ? colours::accent.withAlpha (0.35f) : colours::headerBg);
        g.setColour (colours::border);
        g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (onDragTo != nullptr && getParentComponent() != nullptr)
            onDragTo (e.getEventRelativeTo (getParentComponent()).getPosition().x);
    }
};
} // namespace ts9
