#pragma once
#include <juce_audio_utils/juce_audio_utils.h>   // AudioDeviceSelectorComponent
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "engine/AppSettings.h"
#include "engine/AudioEngine.h"
#include "project/ProjectFile.h"
#include "project/Tempo.h"

namespace ts9
{
/** The Settings window: Device & audio (device, driver, sample rate, buffer size and channels through JUCE's
    device selector, where Main plays to, latency compensation, the setup check), Project (name, location, tempo,
    what is in it), Recording (pre-roll) and Interface (Main track shown, meters). */
class SettingsComponent : public juce::Component,
                          private juce::ChangeListener
{
public:
    /** What the Project page shows. */
    struct ProjectInfo
    {
        juce::File folder;
        Tempo tempo;
        double sampleRate = 0.0;          // the rate of the recordings, 0 when there are none yet
        projectfile::Summary summary;
        Model model = Model::model12;     // fixed when the project was created
    };

    struct Callbacks
    {
        /** Shows or hides the Main track. Returns whether Main is shown afterwards (it refuses while recording). */
        std::function<bool (bool)> setShowMainTrack;
        /** 0 = none, n = the n-th stereo pair of the project's model. */
        std::function<void (int)> setMainOutput;
        /** Where the monitor plays: on a separate device (its name), or (device "") on the n-th stereo pair after the
            mixer's outputs, 0 = off. */
        std::function<void (const juce::String& device, int pair)> setMonitor;
        std::function<void (double levelDb)> setMonitorLevel;
        /** Input monitoring on or off (the audio engine and the saved setting). */
        std::function<void (bool)> setInputMonitoring;
        /** Level meters in the track headers, and the clip indicators on them. */
        std::function<void (bool showMeters, bool showClipIndicators)> setMeterOptions;
        std::function<ProjectInfo()> getProjectInfo;
        /** Renames the project (saves it first and reopens it). Returns an error text, or an empty string when it worked. */
        std::function<juce::String (const juce::String& newName)> renameProject;
        std::function<void()> showProjectFolder;
        std::function<void (double bpm, int numerator, int denominator)> setTempo;
        std::function<void()> runSetupCheck;
        std::function<void()> latencyChanged;
    };

    SettingsComponent (AudioEngine&, AppSettings&, Model, bool mainTrackShown, Callbacks);
    ~SettingsComponent() override;

    /** Updates the device status and the measured latency (after a device change or a setup check). */
    void refresh();

    /** Reads the project again (after it was renamed or reopened). */
    void refreshProject();

    void resized() override;

private:
    class DevicePage;
    class ProjectPage;
    class InterfacePage;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    AudioEngine& engine;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    DevicePage* devicePage = nullptr;       // owned by `tabs`
    ProjectPage* projectPage = nullptr;     // owned by `tabs`
};
} // namespace ts9
