#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include "engine/AppPaths.h"
#include "engine/AppSettings.h"
#include "engine/AudioEngine.h"
#include "project/EditHistory.h"
#include "project/Project.h"
#include "project/ProjectFile.h"
#include "transport/InternalTransport.h"
#include "ui/PanelSplitter.h"
#include "ui/SongTemplateMenu.h"
#include "ui/ExportMainMixComponent.h"
#include "ui/StripPanel.h"
#include "ui/TrackArea.h"
#include "ui/ToolWindow.h"
#include "ui/Logo.h"
#include "ui/ToolbarButton.h"
#include "ui/TransportButton.h"
#include "BinaryData.h"

namespace ts9
{
/** Skeleton main window: header, channel strip panel, splitter, track area and footer.
    Runs in "No sync" mode with the internal transport. */
class MainComponent : public juce::Component, private juce::Timer, private juce::ChangeListener, private juce::MenuBarModel
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;   // the tempo in the footer opens the tempo editor

    /** Called with the text for the window title ("<project name>" plus " *" when there are unsaved changes). */
    std::function<void (const juce::String&)> onTitleChanged;
    void refreshTitle();

    /** The app wants to quit: stops if the project is saved or the user chose Save / Don't save. Quitting is refused
        while recording. */
    void requestQuit (std::function<void()> proceed);

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;   // the audio device changed

    // Menu bar (File, Edit): the native menu on macOS, a bar at the top of the window elsewhere.
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

    // Song (project) folder (<Name>/<Name>.aravel + audio/)
    void openStartupProject();
    void cleanUnusedFiles();
    void exportMainMix();   // File > Export Main Mix
    bool exportIsolatesMain = false;   // a real-time export is running: only Main is heard (the tracks' own mute / solo stay as they are)
    void performCleanUnusedFiles();
    juce::String renameProject (const juce::String& newName);   // an error text, or empty when it worked
    bool loadProject (const juce::File& folder);           // false: nothing changed
    void applyLoadedProject();
    bool saveProject();
    void saveProjectAs();
    void performSaveAs (const juce::File& target);
    void newProject();
    void openProject();
    void createAndOpenProject (const juce::File& folder, Model model);
    void askModel (const juce::String& heading, const juce::String& message, bool withOpenExisting, bool withCancel,
                   std::function<void (int)> onChosen);   // gets the model as int, or -1 for "open existing"
    void askFirstLaunchModel();
    void createScratchProject (Model model);
    bool prepareNewFolder (const juce::File& folder, juce::String& error) const;
    void launchProjectChooser (const juce::String& dialogTitle, const juce::String& suggestedName, bool openExisting,
                               std::function<void (const juce::File&)> onChosen);
    void confirmDiscardChanges (std::function<void()> proceed);
    bool isRecordingNow();
    double getRateToSave() const;
    juce::File getDiskCheckFolder() const;
    void updateDirtyState();
    void runAutosave();
    void offerAutosaveRecovery();
    void recoverAutosave();
    void updateTitle();
    void setStripWidth (int requestedWidth);

    void startRecording();
    void applySnap();   // pushes the Snap button state + grid value to the timeline
    void stopRecording();
    void updateRecordingInfo();
    void syncPlaybackState();
    void updateShuttle();
    void splitSelectedClip();
    void mergeClips();
    void setPunchMarker (bool isIn, juce::int64 samples);
    void clearPunchMarkers();
    void setPunchEnabled (bool shouldBeOn);
    void setLoopEnabled (bool shouldBeOn);
    void refreshPunchView();   // the ruler, the Punch and Loop buttons: after any change of the marks or of Punch / Loop
    void finishPunch();
    juce::int64 getPreRollSamples() const;
    void setSongMarker (bool isStart, juce::int64 samples);
    void deleteSelectedClip();
    void copySelectedClip();
    void pasteClip();

    /** A clip was dragged onto another track: moves it (Ctrl: copies it as a new take). Asks first when a mono clip
        goes to a stereo track or a stereo clip to a mono track. */
    void dropClipOnTrack (int fromTrack, int toTrack, int clipIndex, juce::int64 newStart, bool copy);
    void transferClip (int fromTrack, int toTrack, int clipIndex, juce::int64 newStart, bool copy);
    void duplicateSelectedClip();
    void applyMainOutput();
    void refreshDeviceChannels();
    void performUndo();
    void performRedo();
    void applyHistoryResult (const std::vector<int>& changedTracks, const juce::String& message);
    void togglePlayPause();
    bool setMainTrackShown (bool shouldBeShown);   // returns whether Main is shown afterwards
    void setMainOutputChoice (int choice);         // 0 = none, n = the n-th stereo pair of the model
    void openSettings();
    void openTempoEditor();
    void applyTempo (double bpm, int numerator, int denominator);
    void fitView();
    void updateDiskInfo();
    void openSetupCheck();
    int getLatencySamples() const;
    void updateDeviceLabel();

    static constexpr int minStripWidth = 220;   // limits are fixed in code
    static constexpr int maxStripWidth = 420;
    static constexpr int headerHeight  = 48;
    static constexpr int footerHeight  = 72;
    static constexpr int splitterWidth = 6;
    static constexpr int menuBarHeight = 24;

    AppSettings settings { AppSettings::getDefaultFile() };   // kept between runs
    Project project;
    SongTemplateMenu songTemplateMenu { project };   // File > Song Templates
    juce::File projectFolder { apppaths::getScratchProjectFolder() };   // the open song: <Name>.aravel + audio/
    juce::int64 savedFingerprint = 0;      // projectfile::fingerprint at the last save or load
    bool projectDirty = false;             // changes since then
    juce::int64 currentFingerprint = 0;    // projectfile::fingerprint at the last dirty check
    bool autosaveArmed = false;            // the autosave timer is running (there are unsaved changes)
    juce::uint32 autosaveDueMs = 0;        // juce::Time::getMillisecondCounter() when the autosave is due
    bool autosaveOnDisk = false;           // project.autosave.aravel holds the state with autosavedFingerprint
    juce::int64 autosavedFingerprint = 0;
    double projectSampleRate = 0.0;        // the rate of the clip positions in the open project (0 = not known yet)
    int dirtyTick = 0;
    bool promptOpen = false;               // the "Save changes?" question is on screen
    juce::String lastTitle;
    InternalTransport transport;
    AudioEngine engine { transport };

    Logo logo;
    juce::Label deviceLabel;
    // Header toolbar, left to right: Undo | Redo | | Snap on/off | Grid size | | Copy | Paste | Duplicate | Delete | Split | Merge | |
    // Zoom in | Zoom out | Zoom fit. The buttons show pictures (Resources/assets) and have tooltips; the Snap
    // button's state picks its picture.
    ToolbarButton undoButton { "Undo (Ctrl+Z)", BinaryData::Undo_png, BinaryData::Undo_pngSize },
                  redoButton { "Redo (Ctrl+Shift+Z)", BinaryData::Redo_png, BinaryData::Redo_pngSize };
    ToolbarSeparator separatorHistory, separatorPunch, separatorSnap, separatorClips;
    // Punch recording on/off, and Loop (the punch region is recorded again and again; needs Punch).
    ToolbarButton punchToggle { "Punch in/out recording on/off (Options > Punch)", BinaryData::PunchOn_png, BinaryData::PunchOn_pngSize,
                                BinaryData::PunchOff_png, BinaryData::PunchOff_pngSize };
    ToolbarButton loopToggle  { "Loop the punch region on/off: records one take after the other (Options > Loop)",
                                BinaryData::LoopOn_png, BinaryData::LoopOn_pngSize,
                                BinaryData::LoopOff_png, BinaryData::LoopOff_pngSize };
    ToolbarButton snapToggle { "Snap on/off (N)", BinaryData::SnapOn_png, BinaryData::SnapOn_pngSize,
                               BinaryData::SnapOff_png, BinaryData::SnapOff_pngSize };
    juce::ComboBox snapBox;   // the grid size: no tooltip
    ToolbarButton copyButton   { "Copy clip (Ctrl+C)", BinaryData::Copy_png, BinaryData::Copy_pngSize },
                  pasteButton  { "Paste clip at the playhead (Ctrl+V)", BinaryData::Paste_png, BinaryData::Paste_pngSize },
                  duplicateButton { "Duplicate clip (Ctrl+D)", BinaryData::Duplicate_png, BinaryData::Duplicate_pngSize },
                  deleteButton { "Delete clip (Del)", BinaryData::Delete_png, BinaryData::Delete_pngSize },
                  splitButton  { "Split clip at playhead (S)", BinaryData::Split_png, BinaryData::Split_pngSize },
                  mergeButton  { "Merge clips of the selected track", BinaryData::Merge_png, BinaryData::Merge_pngSize };
    ToolbarSeparator separatorZoom;
    ToolbarButton zoomInButton  { "Zoom in (+)", BinaryData::ZoomIn_png, BinaryData::ZoomIn_pngSize },
                  zoomOutButton { "Zoom out (-)", BinaryData::ZoomOut_png, BinaryData::ZoomOut_pngSize },
                  zoomFitButton { "Zoom to fit the song", BinaryData::ZoomFit_png, BinaryData::ZoomFit_pngSize };
    StripPanel stripPanel;
    PanelSplitter splitter;
    TrackArea trackArea { project };

    TransportButton rewindButton { "Skip back", BinaryData::SkipBack_Idle_png, BinaryData::SkipBack_Idle_pngSize,
                                   BinaryData::SkipBack_Active_png, BinaryData::SkipBack_Active_pngSize },
                    rwButton     { "Rewind", BinaryData::PlayBack_Idle_png, BinaryData::PlayBack_Idle_pngSize,
                                   BinaryData::PlayBack_Active_png, BinaryData::PlayBack_Active_pngSize },
                    ffButton     { "Fast forward", BinaryData::PlayForward_Idle_png, BinaryData::PlayForward_Idle_pngSize,
                                   BinaryData::PlayForward_Active_png, BinaryData::PlayForward_Active_pngSize },
                    stopButton   { "Stop", BinaryData::Stop_Idle_png, BinaryData::Stop_Idle_pngSize,
                                   BinaryData::Stop_Active_png, BinaryData::Stop_Active_pngSize },
                    playButton   { "Play (Space)", BinaryData::Play_Idle_png, BinaryData::Play_Idle_pngSize,
                                   BinaryData::Play_Active_png, BinaryData::Play_Active_pngSize },
                    recordButton { "Record (R)", BinaryData::Record_Idle_png, BinaryData::Record_Idle_pngSize,
                                   BinaryData::Record_Active_png, BinaryData::Record_Active_pngSize };
    // Footer button, left of All Channel Strips: shows / hides the Channel Strip panel (the track panel and the timeline
    // take its place). On = panel shown (PanelOn picture), off = hidden (PanelOff picture). Remembered in the app settings.
    ToolbarButton stripPanelToggle { "Show / Hide Channel Strip", BinaryData::PanelOn_png, BinaryData::PanelOn_pngSize,
                                     BinaryData::PanelOff_png, BinaryData::PanelOff_pngSize };
    bool stripPanelVisible = true;
    ToggleSwitch allStripsButton { "All Channel Strips" };   // on (default): every track's strip works as set; off: all strips bypassed
    bool allStripsOn = true;                                 // not saved with the song: always on at start
    juce::TooltipWindow tooltipWindow { nullptr, 700 };   // the buttons have no text, so they have tooltips
    juce::Label timeLabel, barsLabel, tempoLabel, infoLabel, diskLabel;

    EditHistory history;
    Clip clipboard;                   // the copied clip (its position is ignored when pasting)
    bool hasClipboard = false;
    int selectedTrackIndex = 0;       // the track last clicked: where Paste puts the clip
    juce::File lastTakeFolder;
    std::vector<CaptureEngine::Request> lastRequests;
    std::vector<int> lastRequestTracks;   // the project track of each request
    // Fast-forward / fast-rewind: hold the button, the playhead moves at 2x speed (silently).
    static constexpr double shuttleSpeed = 2.0;
    int shuttleDirection = 0;             // -1, 0 or +1
    bool resumeAfterShuttle = false;
    juce::uint32 lastTickMs = 0;

    int stripWidth = 264;
    void setStripPanelVisible (bool shouldBeVisible);
    // A punch in/out recording in progress: the marks, and where the playhead returns to afterwards (the pre-roll position).
    struct PunchSession { bool active = false; juce::int64 in = 0, out = 0, returnPosition = 0; };
    PunchSession punchSession;
    bool loopEnabled = false;   // loop recording of the punch region (only while Punch is on; not saved in the song)

    // What the transport labels show now: the strings are only rebuilt when the position or the tempo changed.
    int shownMs = -1, shownNumerator = 0, shownDenominator = 0;
    double shownBpm = -1.0;
    double clipsEndSeconds = 0.0;        // the end of the last clip, refreshed a few times a second
    int timelineTick = 0;
    int diskTick = 0;                    // the disk space is checked about once a second

    std::unique_ptr<juce::MenuBarComponent> menuBar;   // not on macOS (native menu)
    std::unique_ptr<juce::FileChooser> fileChooser;

    // Declared last, so they are deleted first (their contents use the engine and the settings).
    std::unique_ptr<ToolWindow> settingsWindow, setupCheckWindow, exportWindow;
};
} // namespace ts9
