#include "ui/MainWindow.h"
#include "ui/MainComponent.h"
#include "ui/Colours.h"

namespace ts9
{
namespace
{
constexpr int initialWidth = 1200;
constexpr int initialHeight = 700;
}

MainWindow::MainWindow (const juce::String& name)
    : juce::DocumentWindow (name, colours::background, juce::DocumentWindow::allButtons),
      baseTitle (name)
{
    setUsingNativeTitleBar (true);

    auto* content = new MainComponent();
    content->onTitleChanged = [this] (const juce::String& projectTitle) { setName (projectTitle + " - " + baseTitle); };
    setContentOwned (content, true);
    content->refreshTitle();
    setResizable (true, true);
    setResizeLimits (1100, 600, 10000, 10000);
    centreWithSize (initialWidth, initialHeight);   // 1200 x 700: fits older PCs
    setVisible (true);
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}

void MainWindow::requestQuit (std::function<void()> proceed)
{
    if (auto* content = dynamic_cast<MainComponent*> (getContentComponent()))
        content->requestQuit (std::move (proceed));
    else
        proceed();
}
} // namespace ts9
