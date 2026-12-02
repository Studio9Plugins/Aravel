#include <juce_gui_basics/juce_gui_basics.h>
#include "engine/AppPaths.h"
#include "ui/MainWindow.h"

class AravelApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override     { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override  { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override           { return false; }

    void initialise (const juce::String&) override
    {
        // The settings of the earlier names (Aravel-12, TapeStudio9) are carried over once.
        ts9::apppaths::migrateLegacyData();
        mainWindow = std::make_unique<ts9::MainWindow> (getApplicationName() + " v" + getApplicationVersion());
    }
    void shutdown() override                             { mainWindow = nullptr; }
    void systemRequestedQuit() override
    {
        // Asks "Save changes?" when needed; refuses while a recording is running.
        if (mainWindow != nullptr)
            mainWindow->requestQuit ([this] { quit(); });
        else
            quit();
    }

private:
    std::unique_ptr<ts9::MainWindow> mainWindow;
};

START_JUCE_APPLICATION (AravelApplication)
