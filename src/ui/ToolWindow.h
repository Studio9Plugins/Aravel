#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "ui/Colours.h"

namespace ts9
{
/** A small separate window (Settings, Setup check). It is owned by the main component. The close button only asks the
    owner to close it (`onCloseRequest`), and the owner deletes it a moment later. */
class ToolWindow : public juce::DocumentWindow
{
public:
    ToolWindow (const juce::String& title, juce::Component* contentToOwn, std::function<void()> onCloseRequest)
        : juce::DocumentWindow (title, colours::panel, juce::DocumentWindow::closeButton),
          onClose (std::move (onCloseRequest))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (contentToOwn, true);
        setResizable (false, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        if (onClose != nullptr)
            onClose();
    }

private:
    std::function<void()> onClose;
};
} // namespace ts9
