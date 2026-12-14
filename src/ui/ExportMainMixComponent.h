#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include "engine/AppSettings.h"
#include "engine/MixdownExport.h"

namespace ts9
{
/** The content of the File > Export Main Mix window.

    Three pages in one window: the options (what is exported, whether Main's Channel Strip is on, warnings about the
    song flags, folder and file name, offline or real-time render, sample rate and bit depth), the progress of the
    render, and the result. The render itself is a mixdown::Job on its own thread; this component only polls it. */
class ExportMainMixComponent : public juce::Component, private juce::Timer
{
public:
    struct Setup
    {
        mixdown::Source source;                 // the Main comp lane, its strip settings and the song's sample rate
        mixdown::MainCheck check;               // what checkMainTrack found (ok)
        mixdown::ExportRange range;             // from the song flags (valid)
        juce::String songName;
        juce::String trackLabel;                // for example "Main (USB 11/12)"
        bool canPlayAudio = false;              // Main has a USB output: a real-time render is heard
        std::function<void()> onPlaybackPrepare;   // mute the other tracks, playhead to the start (real time only)
        std::function<void()> onPlaybackPlay;      // start playing, together with the render
        std::function<void()> onPlaybackStop;      // stop playing, give the tracks their mute states back
        std::function<void()> onClose;          // the user is done: the owner closes the window
        std::function<void (const juce::String&)> onStatus;   // a line for the status line of the main window
    };

    ExportMainMixComponent (Setup setupToUse, AppSettings& appSettings);
    ~ExportMainMixComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum class Page { options, running, done };

    void timerCallback() override;
    void showPage (Page);
    void chooseFolder();
    void optionsChanged();
    void startExport();
    void confirmReplace (const juce::File& target);
    void beginRender (const juce::File& target);
    void launchJob();
    void endPlayback();
    void finishRender();
    void showProblem (const juce::String& message);
    void updateSummary();

    int selectedSampleRate() const;
    int selectedBitDepth() const;
    bool realtimeSelected() const;
    juce::int64 estimatedBytes() const;

    Setup setup;
    AppSettings& settings;
    Page page = Page::options;

    // What the song holds (always visible)
    juce::Label infoTrack, infoRange, infoStrip, infoWarnings;

    // Options page
    juce::Label folderLabel, nameLabel, formatLabel, formatValue, rateLabel, bitsLabel, modeLabel, extensionLabel;
    juce::TextEditor folderEditor, nameEditor;
    juce::TextButton chooseButton { "Choose..." };
    juce::ComboBox rateBox, bitsBox, modeBox;
    juce::ToggleButton ditherToggle { "Dither (16-bit)" };
    juce::Label modeNote, summaryLabel, problemLabel;
    juce::TextButton exportButton { "Export" }, cancelButton { "Cancel" };

    // Running page
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label runningLabel;

    // Done page
    juce::Label resultLabel;
    juce::TextButton showButton { "Show in folder" }, closeButton { "Close" };

    std::unique_ptr<mixdown::Job> job;
    juce::uint32 startedMs = 0;
    juce::File lastFile;
    bool cancelling = false;
    bool launchPending = false;       // beginRender() was called, the job starts in a moment
    bool playbackPrepared = false;    // the owner muted the other tracks and must be told to restore them
    mixdown::Options pendingOptions;
    int warningLines = 0;

    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ExportMainMixComponent)
};
} // namespace ts9
