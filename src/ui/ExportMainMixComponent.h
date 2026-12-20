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
    song flags, folder and file name, offline or real-time render, and one tab per file format: WAV, MP3, FLAC and
    Ogg Vorbis, each with its own sample rate and settings), the progress of the render, and the result. The render itself is a mixdown::Job on its own thread; this component only polls it. */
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

    // The format tabs
    void formatChosen (mixdown::Format);
    void storeFormatValues (mixdown::Format);      // the widgets into the settings (not yet on disk)
    void loadFormatValues (mixdown::Format);       // the settings into the widgets
    void fillMp3ValueBox (bool vbr, int selectedValue);
    void updateFormatWidgets();                    // shows the widgets of the current tab only
    int defaultSampleRate() const;

    int selectedSampleRate() const;
    int selectedBitDepth() const;
    bool realtimeSelected() const;
    mixdown::Mp3Options selectedMp3() const;
    mixdown::Options currentOptions() const;       // format, rate and the tab's settings (no file, no range)
    juce::int64 estimatedBytes() const;

    Setup setup;
    AppSettings& settings;
    Page page = Page::options;

    // What the song holds (always visible)
    juce::Label infoTrack, infoRange, infoStrip, infoWarnings;

    // Options page
    juce::Label folderLabel, nameLabel, formatLabel, rateLabel, bitsLabel, modeLabel, extensionLabel;
    juce::TextEditor folderEditor, nameEditor;
    juce::TextButton chooseButton { "Choose..." };
    juce::ComboBox rateBox, bitsBox, modeBox;
    juce::ToggleButton ditherToggle { "Dither (16-bit)" };

    // The format tabs (a row of connected buttons; one is on) and the settings that only the MP3 tab has
    mixdown::Format currentFormat = mixdown::Format::wav;
    juce::TextButton formatButtons[mixdown::numFormats];
    juce::Label mp3ModeLabel, mp3ValueLabel, mp3StereoLabel;
    juce::ComboBox mp3ModeBox, mp3ValueBox, mp3StereoBox;
    juce::Label flacLevelLabel, oggQualityLabel;   // FLAC tab: compression level; Ogg Vorbis tab: quality
    juce::ComboBox flacLevelBox, oggQualityBox;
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
