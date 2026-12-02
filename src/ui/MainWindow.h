#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace ts9
{
class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (const juce::String& name);
    void closeButtonPressed() override;

    /** Runs `proceed` when the app may quit: the open project is saved, or the user chose Don't save. */
    void requestQuit (std::function<void()> proceed);

private:
    juce::String baseTitle;
};
} // namespace ts9
