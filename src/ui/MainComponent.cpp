#include "ui/MainComponent.h"
#include "engine/MixdownExport.h"
#include "engine/AppPaths.h"
#include "engine/ClipRender.h"
#include "engine/RecordSafety.h"
#include "project/ClipEdit.h"
#include "ui/Colours.h"
#include "ui/SettingsComponent.h"
#include "ui/SetupCheckComponent.h"
#include "ui/TempoEditor.h"
#include <cmath>
#include <iterator>

namespace ts9
{
/** Buttons and drop-downs must not keep the keyboard focus, or Space and Delete would go to them. */
static void disableButtonFocus (juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (dynamic_cast<juce::Button*> (child) != nullptr || dynamic_cast<juce::ComboBox*> (child) != nullptr)
            child->setWantsKeyboardFocus (false);

        disableButtonFocus (*child);
    }
}

static void styleLabel (juce::Label& l, float size, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    l.setFont (juce::FontOptions (size));
    l.setColour (juce::Label::textColourId, c);
    l.setJustificationType (j);
}

MainComponent::MainComponent()
{
    addAndMakeVisible (logo);   // ARAVEL - MTR by Studio9

    styleLabel (deviceLabel, 12.0f, colours::mutedText, juce::Justification::centredRight);
    addAndMakeVisible (deviceLabel);

    punchToggle.setWantsKeyboardFocus (false);
    punchToggle.onClick = [this] { setPunchEnabled (punchToggle.getToggleState()); };
    addAndMakeVisible (punchToggle);

    loopToggle.setWantsKeyboardFocus (false);
    loopToggle.setEnabled (false);              // needs Punch
    loopToggle.onClick = [this] { setLoopEnabled (loopToggle.getToggleState()); };
    addAndMakeVisible (loopToggle);

    snapToggle.setToggleState (true, juce::dontSendNotification);
    snapToggle.setWantsKeyboardFocus (false);   // keys go to the main component
    snapToggle.onClick = [this] { applySnap(); };
    addAndMakeVisible (snapToggle);

    snapBox.addItem ("Bar", 1);
    snapBox.addItem ("Beat", 2);
    snapBox.addItem ("1/2 beat", 3);
    snapBox.addItem ("1/4 beat", 4);
    snapBox.setSelectedId (2, juce::dontSendNotification);
    snapBox.onChange = [this] { applySnap(); };
    addAndMakeVisible (snapBox);
    applySnap();   // the snap value is active from the start, not only after it was changed

    // Clip editing: S splits the selected clip at the playhead, Delete removes it from the project
    // (the audio file stays on disk).
    splitButton.onClick = [this] { splitSelectedClip(); };
    mergeButton.onClick = [this] { mergeClips(); };
    deleteButton.onClick = [this] { deleteSelectedClip(); };
    splitButton.setWantsKeyboardFocus (false);
    mergeButton.setWantsKeyboardFocus (false);
    deleteButton.setWantsKeyboardFocus (false);
    addAndMakeVisible (splitButton);
    addAndMakeVisible (mergeButton);
    addAndMakeVisible (deleteButton);

    undoButton.onClick = [this] { performUndo(); };
    redoButton.onClick = [this] { performRedo(); };
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);

    // Copy / Paste work on clips (Ctrl+C, Ctrl+V). Paste is dimmed until a clip was copied.
    copyButton.onClick = [this] { copySelectedClip(); };
    pasteButton.onClick = [this] { pasteClip(); };
    pasteButton.setEnabled (false);
    duplicateButton.onClick = [this] { duplicateSelectedClip(); };
    addAndMakeVisible (copyButton);
    addAndMakeVisible (pasteButton);
    addAndMakeVisible (duplicateButton);

    // Zoom: the same actions as the + / - keys and Ctrl+wheel; Fit zooms to the song.
    zoomInButton.onClick = [this] { trackArea.zoomBy (1.5); };
    zoomOutButton.onClick = [this] { trackArea.zoomBy (1.0 / 1.5); };
    zoomFitButton.onClick = [this] { fitView(); };
    addAndMakeVisible (zoomInButton);
    addAndMakeVisible (zoomOutButton);
    addAndMakeVisible (zoomFitButton);

    monitorButton.setTooltip ("Monitor: where you listen besides the mixer (speakers, headset ...). The headphone buttons of the tracks choose what plays there");
    monitorButton.setWantsKeyboardFocus (false);
    monitorButton.onClick = [this] { showMonitorMenu(); };
    addAndMakeVisible (monitorButton);

    for (auto* separator : { &separatorHistory, &separatorPunch, &separatorSnap, &separatorClips, &separatorZoom })
        addAndMakeVisible (*separator);

    for (auto* button : { &copyButton, &pasteButton, &duplicateButton, &zoomInButton, &zoomOutButton, &zoomFitButton })
        button->setWantsKeyboardFocus (false);

    setWantsKeyboardFocus (true);

    addAndMakeVisible (stripPanel);

    splitter.onDragTo = [this] (int x) { setStripWidth (x); };
    addAndMakeVisible (splitter);

    trackArea.onTrackSelected = [this] (int index)
    {
        selectedTrackIndex = index;
        stripPanel.setTrack (project.getTrack (index), project.profile());
    };

    // Strip changes go into the selected track; the 30 Hz timer hands them to the audio thread, and the unsaved
    // changes check sees them through the project fingerprint.
    stripPanel.onSettingsChanged = [this] (const ChannelStripSettings& s)
    {
        project.getTrack (juce::jlimit (0, project.getNumTracks() - 1, selectedTrackIndex)).strip = s;
    };

    stripPanel.onStatusMessage = [this] (const juce::String& message)
    {
        infoLabel.setText (message, juce::dontSendNotification);
    };

    // Song templates: the names and strips of all tracks were replaced. The rows are made again (their names), the
    // strip panel shows the selected track again, and syncPlaybackState hands the strips to the audio thread.
    songTemplateMenu.onStatusMessage = [this] (const juce::String& message)
    {
        infoLabel.setText (message, juce::dontSendNotification);
    };

    songTemplateMenu.isRecording = [this] { return isRecordingNow(); };

    songTemplateMenu.onApplied = [this]
    {
        selectedTrackIndex = juce::jlimit (0, project.activeTrackCount() - 1, selectedTrackIndex);
        trackArea.rebuild();             // the rows are made again, so their buttons need the focus rule again
        disableButtonFocus (trackArea);
        stripPanel.clearPresetNames();   // the strips are the template's now, not those of a preset
        stripPanel.setTrack (project.getTrack (selectedTrackIndex), project.profile());
        syncPlaybackState();
    };

    // Click or drag on the ruler: move the playhead (not while recording, not while the unit owns it).
    trackArea.onLocateRequested = [this] (double seconds)
    {
        if (transport.isPlayheadLocked() || transport.getState() == TransportState::recording)
            return;

        transport.locate ((juce::int64) std::llround (seconds * engine.getSampleRate()));
    };

    // A clip was dragged: the playback engine reloads that track.
    trackArea.onClipsChanged = [this] (int track, const std::vector<Clip>& before, const juce::String& name)
    {
        auto& clips = project.getTrack (track).clips;
        history.record (track, before, clips, name);
        engine.getPlayback().setClips (track, clips);
    };

    trackArea.onStatusMessage = [this] (const juce::String& message)
    {
        infoLabel.setText (message, juce::dontSendNotification);
    };

    // A clip was dragged onto another track (Ctrl: copy).
    trackArea.onClipDroppedOnTrack = [this] (int from, int to, int clip, juce::int64 start, bool copy)
    {
        dropClipOnTrack (from, to, clip, start, copy);
    };

    tempoLabel.addMouseListener (this, false);   // double-click to edit the BPM and time signature

    // Song markers: dragged on the ruler, or put at the playhead with the Set Start / Set End buttons.
    trackArea.onSongMarkerMoved = [this] (bool isStart, juce::int64 samples) { setSongMarker (isStart, samples); };
    trackArea.onSetSongStart = [this] { setSongMarker (true, transport.getPositionSamples()); };
    trackArea.onSetSongEnd = [this] { setSongMarker (false, transport.getPositionSamples()); };

    // A take was deleted from a take lane.
    trackArea.onTakesChanged = [this] (int track, const std::vector<Clip>& clipsBefore, const std::vector<Take>& takesBefore,
                                       const juce::String& name)
    {
        auto& t = project.getTrack (track);
        history.record (track, clipsBefore, t.clips, takesBefore, t.takes, name);
        engine.getPlayback().setClips (track, t.clips);
        trackArea.clearSelection();   // the selected clip may have gone with the take
        trackArea.refreshClips();
        infoLabel.setText (name + " (Undo brings it back)", juce::dontSendNotification);
    };

    // Punch in/out marks: dragged on the ruler, or put at the playhead with the IN / OUT buttons; CLR clears both.
    trackArea.onPunchMarkerMoved = [this] (bool isIn, juce::int64 samples) { setPunchMarker (isIn, samples); };
    trackArea.onSetPunchIn = [this] { setPunchMarker (true, transport.getPositionSamples()); };
    trackArea.onSetPunchOut = [this] { setPunchMarker (false, transport.getPositionSamples()); };
    trackArea.onClearPunch = [this] { clearPunchMarkers(); };

    trackArea.setCapture (&engine.getCapture());
    trackArea.setPlayback (&engine.getPlayback());
    addAndMakeVisible (trackArea);
    stripPanel.setTrack (project.getTrack (0), project.profile());

    rewindButton.onClick = [this] { stopRecording(); transport.locate (project.songStart); };   // to the song start marker
    stopButton.onClick   = [this] { stopRecording(); transport.stop(); };
    playButton.onClick   = [this] { stopRecording(); transport.play(); };
    recordButton.onClick = [this] { startRecording(); };
    rwButton.onStateChange = [this] { updateShuttle(); };
    ffButton.onStateChange = [this] { updateShuttle(); };

    allStripsButton.setToggleState (true, juce::dontSendNotification);
    allStripsButton.setTooltip ("All Channel Strips: off switches the Channel Strip of every track off; on gives each track its own Channel Strip setting back");
    allStripsButton.onClick = [this]
    {
        allStripsOn = allStripsButton.getToggleState();
        stripPanel.setAllStripsOff (! allStripsOn);
        syncPlaybackState();   // the tracks' own Channel Strip switches are never changed, so they come back as they were
    };
    addAndMakeVisible (allStripsButton);

    for (auto* b : { &rewindButton, &rwButton, &ffButton, &stopButton, &playButton, &recordButton })
    {
        b->setWantsKeyboardFocus (false);   // keys go to the main component
        addAndMakeVisible (*b);
    }

    styleLabel (timeLabel,  22.0f, colours::text);
    styleLabel (barsLabel,  22.0f, colours::text);
    styleLabel (tempoLabel, 14.0f, colours::mutedText);
    styleLabel (infoLabel,  12.0f, colours::mutedText, juce::Justification::centredRight);
    styleLabel (diskLabel,  12.0f, colours::mutedText, juce::Justification::centredRight);
    for (auto* l : { &timeLabel, &barsLabel, &tempoLabel, &infoLabel, &diskLabel })
        addAndMakeVisible (*l);

    // What was saved last time: whether Main is shown, where it plays to, and the audio device.
    project.setMainShown (settings.getShowMainTrack());
    project.mainOutput = settings.getMainOutput (project.getModel());
    engine.setInputMonitoring (settings.getInputMonitoring());
    trackArea.setMeterOptions (settings.getShowMeters(), settings.getShowClipIndicators());
    trackArea.setSongMarkers (project.songStart, project.songEnd);
    refreshPunchView();
    trackArea.rebuild();

    const auto savedDevice = settings.getAudioDeviceState();
    const auto error = engine.initialise (DeviceProfile::maxUsbInputs, DeviceProfile::maxDeviceOutputs,
                                          project.profile(), savedDevice.get());
    engine.getDeviceManager().addChangeListener (this);
    engine.getMonitorOutput().addChangeListener (this);

    applyMainOutput();
    applyMonitor();
    updateDeviceLabel();
    updateDiskInfo();
    stripPanel.setTrack (project.getTrack (0), project.profile());
    infoLabel.setText (error.isEmpty() ? "No sync - app transport" : "Audio device: " + error,
                       juce::dontSendNotification);

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);
   #else
    menuBar = std::make_unique<juce::MenuBarComponent> (static_cast<juce::MenuBarModel*> (this));
    addAndMakeVisible (*menuBar);
   #endif

    openStartupProject();   // the project of the last run, or an empty "Untitled" one
    disableButtonFocus (*this);

    lastTickMs = juce::Time::getMillisecondCounter();
    setSize (1440, 900);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    stopTimer();
    exportWindow.reset();
    setupCheckWindow.reset();
    settingsWindow.reset();
    engine.getDeviceManager().removeChangeListener (this);
    engine.getMonitorOutput().removeChangeListener (this);
    stopRecording();
    settings.save();
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &engine.getMonitorOutput())
    {
        refreshMonitorButton();   // a device was plugged in or out
        return;
    }

    // The device, sample rate or buffer size changed in Settings: remember the choice.
    const auto state = engine.getDeviceManager().createStateXml();
    settings.setAudioDeviceState (state.get());
    settings.save();
    updateDeviceLabel();
    applyMonitor();   // the new device may or may not have the monitor pair
}

int MainComponent::getLatencySamples() const
{
    return (int) std::llround (settings.getLatencyMs() * 0.001 * engine.getSampleRate());
}

void MainComponent::setMainOutputChoice (int choice)
{
    choice = project.profile().clampMainOutputChoice (choice);

    project.mainOutput = choice;
    settings.setMainOutput (project.getModel(), choice);
    settings.save();
    applyMainOutput();
}

void MainComponent::applyMonitor()
{
    const double db = settings.getMonitorLevelDb();
    const float gain = db <= AppSettings::minMonitorLevelDb ? 0.0f : juce::Decibels::decibelsToGain ((float) db);
    // A separate device (speakers, a headset), or a pair that the mixer's own device has after the mixer's outputs.
    const auto device = settings.getMonitorDevice();
    const int channel = device.isNotEmpty() ? PlaybackEngine::separateDevice
                                            : project.profile().getMonitorChannel (settings.getMonitorOutput());

    auto& monitor = engine.getMonitorOutput();
    monitor.update (engine.getDeviceManager().getAudioDeviceSetup().outputDeviceName);
    engine.getPlayback().setMonitor (channel, gain);
    monitor.setDevice (device);

    // The headphone buttons are shown while there is a monitor: a chosen device (also while it is unplugged), or a pair
    // that the open device really has.
    const auto info = engine.getDeviceInfo();
    trackArea.setMonitorOn (device.isNotEmpty() || (channel >= 0 && info.open && channel + 2 <= info.activeOutputs));
    refreshMonitorButton();
}

void MainComponent::chooseMonitor (const juce::String& device, int pair)
{
    settings.setMonitorDevice (device);
    settings.setMonitorOutput (device.isNotEmpty() ? 0 : pair);
    settings.save();
    applyMonitor();

    if (settingsWindow != nullptr)
        if (auto* content = dynamic_cast<SettingsComponent*> (settingsWindow->getContentComponent()))
            content->refresh();
}

void MainComponent::refreshMonitorButton()
{
    const auto& monitor = engine.getMonitorOutput();
    const auto state = monitor.getState();
    const auto device = monitor.getDevice();

    if (device.isNotEmpty())
    {
        const bool ok = state == MonitorOutput::State::playing;
        monitorButton.setContent (ok ? device : device + (state == MonitorOutput::State::failed ? " (cannot be opened)" : " (not available)"),
                                  ok ? MonitorButton::Look::on : MonitorButton::Look::problem);
    }
    else
    {
        const int pair = settings.getMonitorOutput();
        const auto info = engine.getDeviceInfo();
        const int channel = project.profile().getMonitorChannel (pair);
        const bool there = channel >= 0 && info.open && channel + 2 <= info.activeOutputs;

        monitorButton.setContent (pair == 0 ? juce::String ("Monitor off")
                                            : project.profile().getMonitorLabel (pair) + (there ? "" : " (not on this device)"),
                                  pair == 0 ? MonitorButton::Look::off : there ? MonitorButton::Look::on : MonitorButton::Look::problem);
    }

    if (state != lastMonitorState)
    {
        if (state == MonitorOutput::State::notConnected)
            infoLabel.setText (device + " is not available: the monitor is silent until it is back", juce::dontSendNotification);
        else if (state == MonitorOutput::State::failed)
            infoLabel.setText ("Monitor: " + device + ": " + monitor.getError(), juce::dontSendNotification);
        else if (state == MonitorOutput::State::playing)
            infoLabel.setText ("Monitor: " + device, juce::dontSendNotification);

        lastMonitorState = state;
    }
}

void MainComponent::showMonitorMenu()
{
    auto& monitor = engine.getMonitorOutput();
    monitor.rescan();

    const auto names = monitor.getDeviceNames();
    const auto device = settings.getMonitorDevice();
    const int pair = settings.getMonitorOutput();
    const auto info = engine.getDeviceInfo();

    juce::PopupMenu menu;
    menu.addItem ("Off", true, device.isEmpty() && pair == 0, [this] { chooseMonitor ({}, 0); });
    menu.addSectionHeader ("Listen on");

    for (const auto& name : names)
        menu.addItem (name, true, name == device, [this, name] { chooseMonitor (name, 0); });

    if (device.isNotEmpty() && ! names.contains (device))
        menu.addItem (device + " (not available)", false, true, nullptr);
    else if (names.isEmpty())
        menu.addItem ("No other audio device found", false, false, nullptr);

    const int pairs = info.open ? project.profile().getNumMonitorChoices (info.activeOutputs) : 1;

    if (pairs > 1)
    {
        menu.addSectionHeader ("More outputs of " + info.name);

        for (int choice = 1; choice < pairs; ++choice)
            menu.addItem (project.profile().getMonitorLabel (choice), true, device.isEmpty() && choice == pair,
                          [this, choice] { chooseMonitor ({}, choice); });
    }

    menu.addSeparator();
    menu.addItem ("Monitor level ...", [this] { openSettings(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (monitorButton).withDeletionCheck (*this));
}

void MainComponent::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.eventComponent == &tempoLabel)
        openTempoEditor();
}

void MainComponent::openTempoEditor()
{
    if (transport.getState() == TransportState::recording)
    {
        infoLabel.setText ("Stop recording before changing the tempo", juce::dontSendNotification);
        return;
    }

    auto editor = std::make_unique<TempoEditor> (project.tempo,
        [safe = juce::Component::SafePointer<MainComponent> (this)] (double bpm, int numerator, int denominator)
        {
            if (safe != nullptr)
                safe->applyTempo (bpm, numerator, denominator);
        });

    juce::CallOutBox::launchAsynchronously (std::move (editor), tempoLabel.getScreenBounds(), nullptr);
}

/** The clips, markers and the pre-roll are in samples and stay where they are; the bar ruler, the grid lines, the snap
    grid and the pre-roll (which is counted in bars) follow the new tempo. */
void MainComponent::applyTempo (double bpm, int numerator, int denominator)
{
    if (transport.getState() == TransportState::recording
        || ! Tempo::isValidBpm (bpm) || ! Tempo::isValidSignature (numerator, denominator))
        return;

    project.tempo.bpm = bpm;
    project.tempo.signature = { numerator, denominator };
    trackArea.repaintGrid();
}

/** The Fit button: the song (start to end marker) when an end marker is set, otherwise everything recorded so far. */
void MainComponent::fitView()
{
    const double rate = engine.getSampleRate();

    if (rate <= 0.0)
        return;

    double start = 0.0, end = 0.0;

    if (project.songEnd >= 0)
    {
        start = (double) project.songStart / rate;
        end = (double) project.songEnd / rate;
    }
    else
    {
        for (int i = 0; i < project.activeTrackCount(); ++i)
            for (const auto& clip : project.getTrack (i).clips)
                end = juce::jmax (end, (double) clip.timelineEnd() / rate);

        end = juce::jmax (end, (double) transport.getPositionSamples() / rate, 10.0);
    }

    trackArea.zoomToSeconds (start, end);
}

void MainComponent::openSettings()
{
    if (settingsWindow != nullptr)
    {
        settingsWindow->toFront (true);
        return;
    }

    SettingsComponent::Callbacks callbacks;
    callbacks.setShowMainTrack = [this] (bool shouldBeShown) { return setMainTrackShown (shouldBeShown); };
    callbacks.setMainOutput = [this] (int choice) { setMainOutputChoice (choice); };
    callbacks.setMonitor = [this] (const juce::String& device, int pair) { chooseMonitor (device, pair); };
    callbacks.setMonitorLevel = [this] (double levelDb)
    {
        settings.setMonitorLevelDb (levelDb);
        settings.save();
        applyMonitor();
    };
    callbacks.setInputMonitoring = [this] (bool on)
    {
        engine.setInputMonitoring (on);
        settings.setInputMonitoring (on);
        settings.save();
        infoLabel.setText (on ? "Input monitoring is on" : "Input monitoring is off", juce::dontSendNotification);
    };
    callbacks.runSetupCheck = [this] { openSetupCheck(); };
    callbacks.getProjectInfo = [this]
    {
        SettingsComponent::ProjectInfo info;
        info.folder = projectFolder;
        info.tempo = project.tempo;
        info.summary = projectfile::summarize (project, projectFolder);
        info.model = project.getModel();

        const double rate = getRateToSave();
        info.sampleRate = (info.summary.takes > 0 || info.summary.clips > 0) ? rate : 0.0;
        return info;
    };
    callbacks.renameProject = [this] (const juce::String& newName) { return renameProject (newName); };
    callbacks.showProjectFolder = [this] { projectFolder.revealToUser(); };
    callbacks.setTempo = [this] (double bpm, int numerator, int denominator)
    {
        if (transport.getState() == TransportState::recording)
        {
            infoLabel.setText ("Stop recording before changing the tempo", juce::dontSendNotification);
            return;
        }

        applyTempo (bpm, numerator, denominator);
    };
    callbacks.latencyChanged = [this] { updateDeviceLabel(); };
    callbacks.setMeterOptions = [this] (bool showMeters, bool showClipIndicators)
    {
        settings.setShowMeters (showMeters);
        settings.setShowClipIndicators (showClipIndicators);
        settings.save();
        trackArea.setMeterOptions (showMeters, showClipIndicators);
    };

    settingsWindow = std::make_unique<ToolWindow> ("Settings",
        new SettingsComponent (engine, settings, project.getModel(), project.isMainShown(), callbacks),
        [safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->settingsWindow.reset(); });
        });
}

void MainComponent::openSetupCheck()
{
    if (transport.getState() != TransportState::stopped)
    {
        infoLabel.setText ("Stop the transport before running the setup check", juce::dontSendNotification);
        return;
    }

    if (setupCheckWindow != nullptr)
    {
        setupCheckWindow->toFront (true);
        return;
    }

    auto onLatency = [this] (double ms)
    {
        settings.setMeasuredLatencyMs (ms);
        settings.save();
        updateDeviceLabel();

        if (settingsWindow != nullptr)
            if (auto* content = dynamic_cast<SettingsComponent*> (settingsWindow->getContentComponent()))
                content->refresh();
    };

    setupCheckWindow = std::make_unique<ToolWindow> ("Setup check",
        new SetupCheckComponent (engine, onLatency),
        [safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->setupCheckWindow.reset(); });
        });
}

void MainComponent::applyMainOutput()
{
    const auto& profile = project.profile();
    const int wanted = profile.getMainOutputChannel (project.mainOutput);

    // An audio interface with fewer outputs than the mixer may not have the pair that Main plays to.
    const auto info = engine.getDeviceInfo();
    const bool outputMissing = wanted >= 0 && info.open && wanted + 2 > info.activeOutputs;
    const int channel = outputMissing ? -1 : wanted;

    engine.getPlayback().setMainOutput (channel);
    trackArea.setMainOutputChannel (channel);

    infoLabel.setText (outputMissing ? "The audio device has no USB " + profile.getMainOutputLabel (project.mainOutput).fromFirstOccurrenceOf ("USB ", false, false)
                                           + " output: Main has no USB output"
                       : channel < 0 ? "Main has no USB output"
                                     : "Main plays to " + profile.getMainOutputLabel (project.mainOutput)
                                         + " (after its channel strip); the tracks on that pair are off",
                       juce::dontSendNotification);
}

/** An audio interface may have fewer USB inputs/outputs than the mixer: the first tracks work, the rest are switched
    off (8 in / 8 out on a Model 12 gives tracks 1 to 6 and 7/8). Called whenever the device or the project changes. */
void MainComponent::refreshDeviceChannels()
{
    const auto info = engine.getDeviceInfo();
    const bool changed = project.applyDeviceChannels (info.open ? info.activeInputs : 1000, info.open ? info.activeOutputs : 1000);

    if (! changed)
        return;

    applyMainOutput();
    trackArea.updateButtonStates();
    trackArea.repaint();

    juce::StringArray off;

    for (int i = 0; i < project.getNumTracks(); ++i)
        if (! project.getTrack (i).available)
            off.add (project.profile().getTrack (i).label);

    if (! off.isEmpty())
        infoLabel.setText ("The audio device has " + juce::String (info.activeInputs) + " in / " + juce::String (info.activeOutputs)
                               + " out, the " + project.profile().name + " has " + juce::String (project.profile().usbInputs) + " / "
                               + juce::String (project.profile().usbOutputs) + ": tracks off: " + off.joinIntoString (", ")
                               + (info.typeName.containsIgnoreCase ("CoreAudio")
                                  && info.deviceInputs >= 0 && info.deviceInputs < project.profile().usbInputs
                                      ? juce::String (" (set its format in Audio MIDI Setup, see Settings)") : juce::String()),
                           juce::dontSendNotification);
}

/** Free disk space, and how long it lasts for the tracks that are armed (or being recorded). While recording,
    the take is stopped when less than 15 seconds are left, so the files are closed properly. */
void MainComponent::updateDiskInfo()
{
    auto& capture = engine.getCapture();
    const bool recording = capture.isRecording();

    int channels = 0;
    for (int i = 0; i < project.activeTrackCount(); ++i)
    {
        const auto& t = project.getTrack (i);

        if (recording ? capture.isChannelActive (t.firstUsbIn) : t.recordArmed)
            channels += t.numChannels;
    }

    const auto freeBytes = getDiskCheckFolder().getBytesFreeOnVolume();
    const auto left = recordsafety::secondsLeft (freeBytes, channels, engine.getSampleRate());

    juce::String text = left < 0.0 ? "Disk: " + recordsafety::formatBytes (freeBytes) + " free"
                                   : "Disk: " + recordsafety::formatDuration (left) + " left ("
                                       + juce::String (channels) + (channels == 1 ? " channel)" : " channels)");

    diskLabel.setText (text, juce::dontSendNotification);

    switch (recordsafety::classify (left))
    {
        case recordsafety::DiskLevel::ok:        diskLabel.setColour (juce::Label::textColourId, colours::mutedText); break;
        case recordsafety::DiskLevel::low:       diskLabel.setColour (juce::Label::textColourId, colours::accent);    break;
        case recordsafety::DiskLevel::critical:  diskLabel.setColour (juce::Label::textColourId, colours::record);    break;
    }

    if (recording && left >= 0.0 && left < recordsafety::stopBelowSeconds)
    {
        stopRecording();
        infoLabel.setText ("Recording stopped: the disk is almost full (the take was saved)", juce::dontSendNotification);
    }
}

void MainComponent::updateDeviceLabel()
{
    refreshDeviceChannels();

    const auto info = engine.getDeviceInfo();

    juce::String text = info.open ? info.name : juce::String ("No audio device");
    text << " - " << project.profile().name << " - " << project.activeTrackCount() << " tracks";

    if (project.getNumUnavailableTracks() > 0)
        text << " (" << project.getNumUnavailableTracks() << " off)";

    if (info.open)
        text << " - " << juce::String (info.sampleRate / 1000.0, 1) << " kHz";

    text << " - latency comp " << juce::String (settings.getLatencyMs(), 1) << " ms"
         << (settings.getLatencyAuto() ? " (auto)" : " (manual)");

    deviceLabel.setText (text, juce::dontSendNotification);
}

bool MainComponent::setMainTrackShown (bool shouldBeShown)
{
    if (shouldBeShown == project.isMainShown())
        return shouldBeShown;

    if (transport.getState() == TransportState::recording)
    {
        infoLabel.setText ("Stop recording before showing or hiding the Main track", juce::dontSendNotification);
        return project.isMainShown();
    }

    project.setMainShown (shouldBeShown);
    settings.setShowMainTrack (shouldBeShown);
    settings.save();
    selectedTrackIndex = juce::jlimit (0, project.activeTrackCount() - 1, selectedTrackIndex);

    trackArea.rebuild();                 // the rows are made again, so their buttons need the focus rule again
    disableButtonFocus (trackArea);
    stripPanel.setTrack (project.getTrack (selectedTrackIndex), project.profile());
    updateDeviceLabel();
    infoLabel.setText (shouldBeShown ? "Main track shown" : "Main track hidden (it is not recorded while hidden)",
                       juce::dontSendNotification);
    return shouldBeShown;
}

void MainComponent::setStripWidth (int requestedWidth)
{
    stripWidth = juce::jlimit (minStripWidth, maxStripWidth, requestedWidth);
    resized();
}

void MainComponent::startRecording()
{
    auto& capture = engine.getCapture();

    if (capture.isRecording())
        return;

    // One folder per take, inside the project's audio folder.
    // (Loop recording starts takes quickly one after the other: a folder that already exists gets a number.)
    const auto takeFolderBase = projectfile::getAudioFolder (projectFolder);
    const auto takeFolderName = "take-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
    auto folder = takeFolderBase.getChildFile (takeFolderName);

    for (int n = 2; folder.exists() && n < 1000; ++n)
        folder = takeFolderBase.getChildFile (takeFolderName + "-" + juce::String (n));

    std::vector<CaptureEngine::Request> requests;
    std::vector<int> requestTracks;

    // Only the visible tracks are recorded, so a hidden Main track never is. A track whose USB inputs the audio
    // device does not have (a Model 24 project on a device with fewer inputs) cannot be recorded.
    const auto deviceInfo = engine.getDeviceInfo();
    juce::StringArray missingInputs;

    for (int i = 0; i < project.activeTrackCount(); ++i)
    {
        const auto& t = project.getTrack (i);

        if (t.recordArmed && ! t.available)
        {
            missingInputs.add (project.profile().getTrack (i).label);
            continue;
        }

        if (t.recordArmed)
        {
            // A stereo track is one stereo file made from two neighbouring USB inputs.
            requests.push_back ({ t.firstUsbIn,
                                  folder.getChildFile (juce::String (project.profile().getTrack (i).fileStem) + ".wav"),
                                  t.numChannels });
            requestTracks.push_back (i);
        }
    }

    if (requests.empty())
    {
        infoLabel.setText (missingInputs.isEmpty() ? juce::String ("Arm a track (R) to record")
                                                   : "The audio device has only " + juce::String (deviceInfo.activeInputs)
                                                       + " active inputs or " + juce::String (deviceInfo.activeOutputs) + " outputs: cannot record track " + missingInputs.joinIntoString (", "),
                           juce::dontSendNotification);
        return;
    }

    // A track keeps a limited number of takes: delete one before recording another.
    for (int track : requestTracks)
    {
        if ((int) project.getTrack (track).takes.size() >= maxTakesPerTrack)
        {
            infoLabel.setText ("Track " + juce::String (project.profile().getTrack (track).label) + " already has "
                                 + juce::String (maxTakesPerTrack) + " takes: delete one first (right-click a take)",
                               juce::dontSendNotification);
            return;
        }
    }

    // Record safety: do not start with (almost) no disk space left.
    {
        int channels = 0;
        for (const auto& r : requests)
            channels += r.numChannels;

        const auto freeBytes = getDiskCheckFolder().getBytesFreeOnVolume();
        const auto left = recordsafety::secondsLeft (freeBytes, channels, engine.getSampleRate());

        if (left >= 0.0 && left < recordsafety::refuseBelowSeconds)
        {
            infoLabel.setText ("Not enough disk space to record (" + recordsafety::formatBytes (freeBytes) + " free)",
                               juce::dontSendNotification);
            return;
        }
    }

    // Punch in/out: play in from the pre-roll and record only between the marks. Where the playhead is, if it is
    // before the punch-in, decides how long the lead-in is; otherwise it starts at the pre-roll position.
    const bool punch = project.punchEnabled && project.punchIn >= 0 && project.punchOut > project.punchIn;
    juce::int64 startSample = transport.getPositionSamples();
    juce::int64 windowStart = -1, windowEnd = -1;

    if (punch)
    {
        const auto preRoll = getPreRollSamples();
        const auto latency = (juce::int64) getLatencySamples();

        // The performance arrives late by the round-trip latency, so what is captured is the punch range shifted
        // by it; the clip is then placed exactly at the punch-in.
        windowStart = project.punchIn + latency;
        windowEnd = project.punchOut + latency;
        startSample = project.punchIn;

        transport.locate (punchPlayStart (transport.getPositionSamples(), project.punchIn, preRoll));
        punchSession = { true, project.punchIn, project.punchOut, punchPreRollPosition (project.punchIn, preRoll) };
    }

    if (! capture.start (requests, startSample, windowStart, windowEnd))
    {
        punchSession.active = false;
        infoLabel.setText ("Cannot record: " + capture.getLastError(), juce::dontSendNotification);
        return;
    }

    lastTakeFolder = folder;
    trackArea.updateButtonStates();   // the tracks being recorded lock their Rec, Mute and Solo buttons
    lastRequests = requests;
    lastRequestTracks = requestTracks;
    transport.record();
}

void MainComponent::stopRecording()
{
    auto& capture = engine.getCapture();

    if (! capture.isRecording())
        return;

    const bool wasPunch = punchSession.active;
    const auto punchIn = punchSession.in;
    punchSession.active = false;

    capture.stop();
    transport.stop();
    trackArea.updateButtonStates();   // unlock the buttons again

    // Each recorded file becomes a clip at the position where the take started,
    // so it plays back straight away (Rewind, then Play).
    history.beginGroup();   // the clips of one take are undone together

    for (size_t ri = 0; ri < lastRequests.size(); ++ri)
    {
        const auto& r = lastRequests[ri];
        const int trackIndex = lastRequestTracks[ri];
        const auto written = capture.pollStatus (r.inputChannel).samplesWritten;

        if (written <= 0)
        {
            r.file.deleteFile();   // nothing was recorded (stopped before the punch-in): no empty file
            continue;
        }

        // The live waveform is exactly what is in the file, so the lanes need not read it again.
        if (auto peaks = capture.getLivePeaksSnapshot (r.inputChannel))
            trackArea.setWaveformPeaks (r.file, peaks);

        Clip clip;
        clip.file = r.file;
        clip.timelineStart = wasPunch ? punchIn : capture.getStartSample();   // a punch is placed exactly at the punch-in
        clip.sourceOffset = 0;
        clip.length = written;
        clip.sourceLength = written;
        clip.numChannels = r.numChannels;

        // The recording arrives late by the round-trip latency (output + input), so the first part of the file is
        // skipped: what was played in time with the playback now lines up with it.
        const auto latency = (juce::int64) getLatencySamples();

        if (! wasPunch && latency > 0 && written > latency + minClipSamples)   // (a punch already captured the shifted range)
        {
            clip.sourceOffset = latency;
            clip.length = written - latency;
        }

        auto& track = project.getTrack (trackIndex);
        const auto before = track.clips;
        const auto takesBefore = track.takes;

        // The recording is a new take, and it is also on the comp lane (on top of what was there, with a crossfade).
        Take take;
        take.number = track.nextTakeNumber++;
        take.name = "Take " + juce::String (take.number);
        take.clip = clip;
        track.takes.push_back (take);

        track.clips.push_back (clip);
        history.record (trackIndex, before, track.clips, takesBefore, track.takes, "Record take");
        engine.getPlayback().setClips (trackIndex, track.clips);
    }

    history.endGroup();
    trackArea.refreshClips();

    if (lastTakeFolder.isDirectory() && lastTakeFolder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
        lastTakeFolder.deleteFile();   // nothing was recorded

    infoLabel.setText ("Saved to " + lastTakeFolder.getFullPathName(), juce::dontSendNotification);
}

void MainComponent::syncPlaybackState()
{
    auto& playback = engine.getPlayback();
    juce::uint32 listenMask = 0;

    for (int i = 0; i < playback.getNumTracks(); ++i)
    {
        const auto& t = project.getTrack (i);
        const bool visible = i < project.activeTrackCount();   // a hidden Main is not played

        if (exportIsolatesMain)   // real-time export: only Main plays, whatever its mute / solo / visibility
        {
            playback.setMuted (i, i != project.profile().mainTrackIndex());
            playback.setSoloed (i, false);
        }
        else
        {
            playback.setMuted (i, t.muted || ! visible);
            playback.setSoloed (i, t.soloed && visible);
        }

        // The monitor plays the tracks whose headphone is on; during the export only Main's recording, if it is one of them.
        if (t.monitored && visible && (! exportIsolatesMain || t.isMain))
            listenMask |= juce::uint32 (1) << i;

        auto strip = t.strip;

        if (! allStripsOn)
            strip.bypassAll = true;   // All Channel Strips is off

        playback.setStripSettings (i, strip);
    }

    engine.setLiveMain (! exportIsolatesMain);
    playback.setMonitorTracks (listenMask);
}

void MainComponent::updateRecordingInfo()
{
    auto& capture = engine.getCapture();

    if (! capture.isRecording())
        return;

    int tracks = 0;
    juce::String clipped;
    bool problem = false;

    for (int i = 0; i < project.activeTrackCount(); ++i)
    {
        const auto& t = project.getTrack (i);

        if (! capture.isChannelActive (t.firstUsbIn))
            continue;

        ++tracks;
        bool trackClipped = false;

        for (int k = 0; k < t.numChannels; ++k)   // a stereo track has two inputs
        {
            const auto s = capture.pollStatus (t.firstUsbIn + k);
            trackClipped = trackClipped || s.clipped;

            if (s.overrun || s.writeFailed)
                problem = true;
        }

        if (trackClipped)
            clipped << (clipped.isEmpty() ? "" : ",") << project.profile().getTrack (i).label;
    }

    juce::String text = (punchSession.active && ! capture.isCapturing() ? juce::String ("Waiting for the punch-in: ") : juce::String ("Recording "))
                          + juce::String (tracks) + (tracks == 1 ? " track" : " tracks");

    if (clipped.isNotEmpty())
        text << " - CLIP on " << clipped;

    if (problem)
        text << " - AUDIO DROPPED (disk too slow or full)";

    infoLabel.setText (text, juce::dontSendNotification);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    const int top = menuBar != nullptr ? menuBarHeight : 0;

    g.setColour (colours::panel);
    g.fillRect (0, top, getWidth(), headerHeight);
    g.fillRect (0, getHeight() - footerHeight, getWidth(), footerHeight);

    g.setColour (colours::border);
    g.drawHorizontalLine (top + headerHeight - 1, 0.0f, (float) getWidth());
    g.drawHorizontalLine (getHeight() - footerHeight, 0.0f, (float) getWidth());
}

void MainComponent::resized()
{
    auto b = getLocalBounds();

    if (menuBar != nullptr)
        menuBar->setBounds (b.removeFromTop (menuBarHeight));

    auto header = b.removeFromTop (headerHeight).reduced (16, 0);
    logo.setBounds (header.removeFromLeft (230));
    // Undo | Redo | | Snap on/off | Grid size | | Copy | Paste | Duplicate | Delete | Split | Merge | | Zoom in | Zoom out | Zoom fit
    constexpr int iconSize = 32;
    auto placeIcon = [&] (juce::Component& c, int gapAfter)
    {
        c.setBounds (header.removeFromLeft (iconSize).withSizeKeepingCentre (iconSize, iconSize));
        header.removeFromLeft (gapAfter);
    };
    auto placeSeparator = [&] (juce::Component& c)
    {
        header.removeFromLeft (6);
        c.setBounds (header.removeFromLeft (ToolbarSeparator::width).withSizeKeepingCentre (ToolbarSeparator::width, headerHeight));
        header.removeFromLeft (12);
    };

    placeIcon (undoButton, 6);
    placeIcon (redoButton, 0);
    placeSeparator (separatorHistory);
    placeIcon (punchToggle, 6);
    placeIcon (loopToggle, 6);
    placeSeparator (separatorPunch);
    placeIcon (snapToggle, 6);
    snapBox.setBounds (header.removeFromLeft (110).withSizeKeepingCentre (110, 26));
    placeSeparator (separatorSnap);
    placeIcon (copyButton, 6);
    placeIcon (pasteButton, 6);
    placeIcon (duplicateButton, 6);
    placeIcon (deleteButton, 6);
    placeIcon (splitButton, 6);
    placeIcon (mergeButton, 0);
    placeSeparator (separatorClips);
    placeIcon (zoomInButton, 6);
    placeIcon (zoomOutButton, 6);
    placeIcon (zoomFitButton, 16);

    // What is left: the audio device above, the monitor device (as wide as it needs to be read) under it.
    monitorButton.setBounds (header.removeFromBottom (headerHeight / 2 + 1).withTrimmedBottom (3)
                                   .removeFromRight (juce::jmin (header.getWidth(), 230)));
    deviceLabel.setBounds (header);

    auto footer = b.removeFromBottom (footerHeight).reduced (16, 0);
    allStripsButton.setBounds (footer.removeFromLeft (minStripWidth).withSizeKeepingCentre (minStripWidth, 28));   // the transport starts after it
    for (auto* button : { &rewindButton, &rwButton, &ffButton, &stopButton, &playButton, &recordButton })
    {
        button->setBounds (footer.removeFromLeft (36).withSizeKeepingCentre (36, 36));   // square
        footer.removeFromLeft (6);
    }
    footer.removeFromLeft (24);
    timeLabel.setBounds (footer.removeFromLeft (180));
    barsLabel.setBounds (footer.removeFromLeft (150));
    tempoLabel.setBounds (footer.removeFromLeft (140));
    auto lower = footer.removeFromBottom (footer.getHeight() / 2);
    infoLabel.setBounds (footer);
    diskLabel.setBounds (lower);

    stripPanel.setBounds (b.removeFromLeft (stripWidth));
    splitter.setBounds (b.removeFromLeft (splitterWidth));
    trackArea.setBounds (b);
}

void MainComponent::applySnap()
{
    static const SnapValue values[] = { SnapValue::bar, SnapValue::beat, SnapValue::halfBeat, SnapValue::quarterBeat };

    const auto grid = values[juce::jlimit (0, 3, snapBox.getSelectedId() - 1)];
    trackArea.setSnap (snapToggle.getToggleState() ? grid : SnapValue::off);
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;   // Ctrl on Windows and Linux, Cmd on macOS

    if (key == juce::KeyPress ('s', command, 0))
    {
        saveProject();
        return true;
    }

    if (key == juce::KeyPress ('s', command | juce::ModifierKeys::shiftModifier, 0))
    {
        saveProjectAs();
        return true;
    }

    if (key == juce::KeyPress (',', command, 0))
    {
        openSettings();
        return true;
    }

    if (key == juce::KeyPress ('n', command, 0))
    {
        newProject();
        return true;
    }

    if (key == juce::KeyPress ('o', command, 0))
    {
        openProject();
        return true;
    }

    if (key == juce::KeyPress ('z', command, 0))
    {
        performUndo();
        return true;
    }

    if (key == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0) || key == juce::KeyPress ('y', command, 0))
    {
        performRedo();
        return true;
    }

    if (! key.getModifiers().isCommandDown() && (key.getTextCharacter() == '+' || key.getTextCharacter() == '='))
    {
        trackArea.zoomBy (1.5);
        return true;
    }

    if (! key.getModifiers().isCommandDown() && key.getTextCharacter() == '-')
    {
        trackArea.zoomBy (1.0 / 1.5);
        return true;
    }

    if (key == juce::KeyPress ('c', command, 0))
    {
        copySelectedClip();
        return true;
    }

    if (key == juce::KeyPress ('v', command, 0))
    {
        pasteClip();
        return true;
    }

    if (key == juce::KeyPress ('d', command, 0))
    {
        duplicateSelectedClip();
        return true;
    }

    if (key == juce::KeyPress::spaceKey)
    {
        togglePlayPause();
        return true;
    }

    if (key == juce::KeyPress ('s'))
    {
        splitSelectedClip();
        return true;
    }

    if (key == juce::KeyPress ('n'))   // Snap on / off (Ctrl+N stays New project)
    {
        snapToggle.setToggleState (! snapToggle.getToggleState(), juce::dontSendNotification);
        applySnap();
        return true;
    }

    if (key == juce::KeyPress ('r'))   // Record, the same as the Rec button
    {
        startRecording();
        return true;
    }

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        deleteSelectedClip();
        return true;
    }

    return false;
}

void MainComponent::splitSelectedClip()
{
    if (transport.getState() == TransportState::recording)
        return;

    const auto selection = trackArea.getSelection();

    if (selection.track < 0 || selection.clip < 0)
    {
        infoLabel.setText ("Select a clip to split", juce::dontSendNotification);
        return;
    }

    auto& clips = project.getTrack (selection.track).clips;

    if ((size_t) selection.clip >= clips.size())
    {
        trackArea.clearSelection();
        return;
    }

    if (clips[(size_t) selection.clip].locked)
    {
        infoLabel.setText ("The clip is locked (right-click it, then Unlock clip)", juce::dontSendNotification);
        return;
    }

    Clip first, second;

    if (! splitClip (clips[(size_t) selection.clip], transport.getPositionSamples(), first, second))
    {
        infoLabel.setText ("Move the playhead inside the selected clip to split it", juce::dontSendNotification);
        return;
    }

    const auto before = clips;

    clips[(size_t) selection.clip] = first;
    clips.insert (clips.begin() + selection.clip + 1, second);

    history.record (selection.track, before, clips, "Split clip");
    engine.getPlayback().setClips (selection.track, clips);
    trackArea.selectClip (selection.track, selection.clip + 1);   // the right half
    trackArea.refreshClips();
    infoLabel.setText ("Split the clip at the playhead", juce::dontSendNotification);
}

juce::int64 MainComponent::getPreRollSamples() const
{
    return project.tempo.barsToSamples ((double) settings.getPreRollBars(), engine.getSampleRate());
}

void MainComponent::setPunchMarker (bool isIn, juce::int64 samples)
{
    if (transport.getState() == TransportState::recording)
        return;

    if (samples >= 0)
    {
        if (isIn && project.punchOut >= 0 && samples >= project.punchOut)
        {
            infoLabel.setText ("The punch-in must be before the punch-out", juce::dontSendNotification);
            return;
        }

        if (! isIn && project.punchIn >= 0 && samples <= project.punchIn)
        {
            infoLabel.setText ("The punch-out must be after the punch-in", juce::dontSendNotification);
            return;
        }
    }

    const bool wasComplete = project.punchIn >= 0 && project.punchOut > project.punchIn;

    (isIn ? project.punchIn : project.punchOut) = samples < 0 ? (juce::int64) -1 : samples;

    const bool complete = project.punchIn >= 0 && project.punchOut > project.punchIn;

    if (! complete)
        project.punchEnabled = false;
    else if (! wasComplete)
        project.punchEnabled = true;   // both marks are set now: punch recording is on

    refreshPunchView();
    infoLabel.setText (complete ? "Punch recording is on: Record plays in from the pre-roll and records between the marks"
                                : (isIn ? "Punch-in set (now set the punch-out)" : "Punch-out set (now set the punch-in)"),
                       juce::dontSendNotification);
}

void MainComponent::clearPunchMarkers()
{
    if (transport.getState() == TransportState::recording)
        return;

    if (project.punchIn < 0 && project.punchOut < 0)
    {
        infoLabel.setText ("There are no punch markers to clear", juce::dontSendNotification);
        return;
    }

    project.punchIn = -1;
    project.punchOut = -1;
    project.punchEnabled = false;
    refreshPunchView();
    infoLabel.setText ("Punch markers cleared", juce::dontSendNotification);
}

void MainComponent::setPunchEnabled (bool shouldBeOn)
{
    const bool complete = project.punchIn >= 0 && project.punchOut > project.punchIn;

    if (transport.getState() == TransportState::recording)
        shouldBeOn = project.punchEnabled;   // not while recording
    else if (shouldBeOn && ! complete)
        infoLabel.setText ("Set the punch-in and the punch-out first", juce::dontSendNotification);

    project.punchEnabled = shouldBeOn && complete;
    refreshPunchView();   // (also switches Loop off when Punch is off)
}

/** Loop: the punch region, with its pre-roll, is recorded again and again; every pass is a new take. It stops
    when a track has the maximum number of takes, or when the user presses Stop. It needs Punch. */
void MainComponent::setLoopEnabled (bool shouldBeOn)
{
    if (shouldBeOn && ! project.punchEnabled)
    {
        shouldBeOn = false;
        infoLabel.setText ("Turn Punch on first (set the punch-in and the punch-out)", juce::dontSendNotification);
    }
    else
    {
        infoLabel.setText (shouldBeOn ? "Loop is on: the punch region is recorded again and again, one take each time, until a track has "
                                          + juce::String (maxTakesPerTrack) + " takes or you press Stop"
                                      : juce::String ("Loop is off"),
                           juce::dontSendNotification);
    }

    loopEnabled = shouldBeOn;
    refreshPunchView();
}

void MainComponent::refreshPunchView()
{
    if (! project.punchEnabled)
        loopEnabled = false;   // Loop needs Punch

    trackArea.setPunchMarkers (project.punchIn, project.punchOut, project.punchEnabled);
    punchToggle.setToggleState (project.punchEnabled, juce::dontSendNotification);
    loopToggle.setToggleState (loopEnabled, juce::dontSendNotification);
    loopToggle.setEnabled (project.punchEnabled);
    menuItemsChanged();
}

/** The punch-out was reached: close the take, and put the playhead back at the pre-roll position, ready for another go.
    With Loop on, the next take starts at once (from the pre-roll position) until a track is full of takes. */
void MainComponent::finishPunch()
{
    const auto returnPosition = punchSession.returnPosition;

    stopRecording();
    transport.locate (returnPosition);

    if (loopEnabled && project.punchEnabled)
    {
        startRecording();   // refuses (with the reason in the info line) when a track has the maximum number of takes

        if (engine.getCapture().isRecording())
        {
            infoLabel.setText ("Loop: take recorded, recording the next take (Stop ends the loop)", juce::dontSendNotification);
            return;
        }

        infoLabel.setText ("Loop stopped. " + infoLabel.getText(), juce::dontSendNotification);
        return;
    }

    infoLabel.setText ("Punch recorded. The playhead is back at the pre-roll position", juce::dontSendNotification);
}

void MainComponent::setSongMarker (bool isStart, juce::int64 samples)
{
    if (isStart)
    {
        samples = juce::jmax ((juce::int64) 0, samples);

        if (project.songEnd >= 0 && samples >= project.songEnd)
        {
            infoLabel.setText ("The song start must be before the song end", juce::dontSendNotification);
            return;
        }

        project.songStart = samples;
    }
    else
    {
        if (samples >= 0 && samples <= project.songStart)
        {
            infoLabel.setText ("The song end must be after the song start", juce::dontSendNotification);
            return;
        }

        project.songEnd = samples < 0 ? -1 : samples;
        transport.setSongEnd (project.songEnd);   // the transport stops there
    }

    trackArea.setSongMarkers (project.songStart, project.songEnd);
    infoLabel.setText (isStart ? "Song start set" : (project.songEnd < 0 ? "Song end cleared" : "Song end set: playback stops there"),
                       juce::dontSendNotification);
}

/** Joins all the clips of the selected track into one new WAV file, rendered as they play (fades, crossfades,
    later clips on top). The track then holds that one clip, and it is also kept as a new take. */
void MainComponent::mergeClips()
{
    if (transport.getState() == TransportState::recording)
        return;

    const int trackIndex = juce::jlimit (0, project.activeTrackCount() - 1, selectedTrackIndex);
    auto& track = project.getTrack (trackIndex);
    const auto trackName = juce::String (project.profile().getTrack (trackIndex).label);

    if (track.clips.size() < 2)
    {
        infoLabel.setText ("Merge Clips needs at least two clips on the selected track (track " + trackName + ")",
                           juce::dontSendNotification);
        return;
    }

    if ((int) track.takes.size() >= maxTakesPerTrack)
    {
        infoLabel.setText ("Track " + trackName + " already has " + juce::String (maxTakesPerTrack)
                             + " takes: delete one first", juce::dontSendNotification);
        return;
    }

    for (const auto& c : track.clips)   // merging replaces all the clips of the track by one
    {
        if (c.locked)
        {
            infoLabel.setText ("Track " + trackName + " has a locked clip: unlock it before merging (right-click the clip, then Unlock clip)",
                               juce::dontSendNotification);
            return;
        }
    }

    // Is there room for the new file?
    juce::int64 first = track.clips.front().timelineStart, last = track.clips.front().timelineEnd();
    for (const auto& c : track.clips)
    {
        first = juce::jmin (first, c.timelineStart);
        last = juce::jmax (last, c.timelineEnd());
    }

    const auto neededBytes = (last - first) * 3 * (juce::int64) track.numChannels + 16 * 1024 * 1024;
    const auto freeBytes = getDiskCheckFolder().getBytesFreeOnVolume();

    if (freeBytes < neededBytes)
    {
        infoLabel.setText ("Not enough disk space to merge (needs " + recordsafety::formatBytes (neededBytes) + ")",
                           juce::dontSendNotification);
        return;
    }

    const auto file = projectfile::getAudioFolder (projectFolder)
                          .getChildFile ("merge-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"))
                          .getChildFile (juce::String (project.profile().getTrack (trackIndex).fileStem) + ".wav");

    const int numClips = (int) track.clips.size();

    juce::MouseCursor::showWaitCursor();
    const auto result = mergeClipsToFile (track.clips, track.numChannels, engine.getSampleRate(), file);
    juce::MouseCursor::hideWaitCursor();

    if (! result.ok)
    {
        infoLabel.setText ("Merge failed: " + result.error, juce::dontSendNotification);
        return;
    }

    const auto clipsBefore = track.clips;
    const auto takesBefore = track.takes;

    Take take;
    take.number = track.nextTakeNumber++;
    take.name = "Take " + juce::String (take.number);
    take.clip = result.clip;
    track.takes.push_back (take);
    track.clips = { result.clip };

    history.record (trackIndex, clipsBefore, track.clips, takesBefore, track.takes, "Merge clips");
    engine.getPlayback().setClips (trackIndex, track.clips);
    trackArea.clearSelection();
    trackArea.refreshClips();

    infoLabel.setText ("Merged " + juce::String (numClips) + " clips into " + take.name + " (" + file.getFullPathName() + ")"
                         + (result.missingClips > 0 ? " - " + juce::String (result.missingClips) + " clip(s) could not be read and are silent" : juce::String()),
                       juce::dontSendNotification);
}

void MainComponent::deleteSelectedClip()
{
    if (transport.getState() == TransportState::recording)
        return;

    const auto selection = trackArea.getSelection();

    if (selection.track < 0 || selection.clip < 0)
    {
        infoLabel.setText ("Select a clip to delete", juce::dontSendNotification);
        return;
    }

    auto& clips = project.getTrack (selection.track).clips;

    if ((size_t) selection.clip < clips.size() && clips[(size_t) selection.clip].locked)
    {
        infoLabel.setText ("The clip is locked and cannot be deleted (right-click it, then Unlock clip)", juce::dontSendNotification);
        return;
    }

    const auto before = clips;

    if ((size_t) selection.clip < clips.size())
        clips.erase (clips.begin() + selection.clip);   // only the clip: the WAV file stays on disk

    history.record (selection.track, before, clips, "Delete clip");
    trackArea.clearSelection();
    engine.getPlayback().setClips (selection.track, clips);
    trackArea.refreshClips();
    infoLabel.setText ("Clip deleted (the audio file is kept)", juce::dontSendNotification);
}

void MainComponent::copySelectedClip()
{
    const auto selection = trackArea.getSelection();

    if (selection.track < 0 || selection.clip < 0)
    {
        infoLabel.setText ("Select a clip to copy", juce::dontSendNotification);
        return;
    }

    const auto& clips = project.getTrack (selection.track).clips;

    if ((size_t) selection.clip >= clips.size())
    {
        trackArea.clearSelection();
        return;
    }

    clipboard = clips[(size_t) selection.clip];
    hasClipboard = true;
    infoLabel.setText ("Clip copied (Ctrl+V pastes it at the playhead on the selected track)",
                       juce::dontSendNotification);
}

void MainComponent::pasteClip()
{
    if (transport.getState() == TransportState::recording)
        return;

    if (! hasClipboard)
    {
        infoLabel.setText ("Nothing to paste: select a clip and copy it first (Ctrl+C)", juce::dontSendNotification);
        return;
    }

    const int track = juce::jlimit (0, project.activeTrackCount() - 1, selectedTrackIndex);

    auto& clips = project.getTrack (track).clips;
    const auto before = clips;

    clips.push_back (pastedClip (clipboard, transport.getPositionSamples()));

    history.record (track, before, clips, "Paste clip");
    engine.getPlayback().setClips (track, clips);
    trackArea.selectClip (track, (int) clips.size() - 1);
    trackArea.refreshClips();
    const auto conversion = getChannelConversion (clipboard.numChannels, project.getTrack (track).numChannels);
    infoLabel.setText ("Pasted the clip at the playhead on track " + juce::String (project.profile().getTrack (track).label)
                         + (conversion == ChannelConversion::dualMono ? " (mono clip plays on both channels)"
                            : conversion == ChannelConversion::mixToMono ? " (stereo clip plays as a mono mix)" : ""),
                       juce::dontSendNotification);
}

void MainComponent::dropClipOnTrack (int fromTrack, int toTrack, int clipIndex, juce::int64 newStart, bool copy)
{
    const int tracks = project.activeTrackCount();

    if (isRecordingNow() || fromTrack == toTrack || fromTrack < 0 || toTrack < 0 || fromTrack >= tracks || toTrack >= tracks
        || clipIndex < 0 || (size_t) clipIndex >= project.getTrack (fromTrack).clips.size())
    {
        trackArea.refreshClips();
        return;
    }

    const auto& clip = project.getTrack (fromTrack).clips[(size_t) clipIndex];
    const auto& destination = project.getTrack (toTrack);

    if (clip.locked && ! copy)
    {
        infoLabel.setText ("The clip is locked and cannot be moved (hold Ctrl to copy it to the other track)", juce::dontSendNotification);
        trackArea.refreshClips();
        return;
    }

    const auto conversion = getChannelConversion (clip.numChannels, destination.numChannels);

    if (conversion == ChannelConversion::none)
    {
        transferClip (fromTrack, toTrack, clipIndex, newStart, copy);
        return;
    }

    const auto destinationName = juce::String (project.profile().getTrack (toTrack).label);
    const auto action = copy ? juce::String ("Copy") : juce::String ("Move");

    const auto message = conversion == ChannelConversion::dualMono
        ? "This is a mono clip and track " + destinationName + " is stereo.\n\nThe clip will play on both channels (dual mono)."
        : "This is a stereo clip and track " + destinationName + " is mono.\n\nThe clip will play as a mono mix of its two channels.";

    auto* window = new juce::AlertWindow (conversion == ChannelConversion::dualMono ? "Mono clip on a stereo track?"
                                                                                       : "Stereo clip on a mono track?",
                                          message + "\n\n" + action + " the clip to track " + destinationName + "?",
                                          juce::MessageBoxIconType::QuestionIcon);
    window->addButton (action, 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([self = juce::Component::SafePointer<MainComponent> (this),
                                              fromTrack, toTrack, clipIndex, newStart, copy] (int choice)
        {
            if (self.getComponent() == nullptr)
                return;

            if (choice == 1)
                self->transferClip (fromTrack, toTrack, clipIndex, newStart, copy);
            else
                self->trackArea.refreshClips();
        }),
        true);
}

void MainComponent::transferClip (int fromTrack, int toTrack, int clipIndex, juce::int64 newStart, bool copy)
{
    const int tracks = project.activeTrackCount();

    if (isRecordingNow() || fromTrack == toTrack || fromTrack < 0 || toTrack < 0 || fromTrack >= tracks || toTrack >= tracks
        || clipIndex < 0 || (size_t) clipIndex >= project.getTrack (fromTrack).clips.size())
    {
        trackArea.refreshClips();
        return;
    }

    auto& source = project.getTrack (fromTrack);
    auto& destination = project.getTrack (toTrack);
    const auto destinationName = juce::String (project.profile().getTrack (toTrack).label);

    if (copy && (int) destination.takes.size() >= maxTakesPerTrack)
    {
        infoLabel.setText ("Track " + destinationName + " already has " + juce::String (maxTakesPerTrack)
                             + " takes: delete one first, then copy the clip again",
                           juce::dontSendNotification);
        trackArea.refreshClips();
        return;
    }

    if (source.clips[(size_t) clipIndex].locked && ! copy)   // (the question may have been open while the clip was locked)
    {
        infoLabel.setText ("The clip is locked and cannot be moved (hold Ctrl to copy it to the other track)", juce::dontSendNotification);
        trackArea.refreshClips();
        return;
    }

    Clip moved = source.clips[(size_t) clipIndex];
    moved.timelineStart = juce::jmax ((juce::int64) 0, newStart);
    moved.locked = false;   // the copy of a locked clip is not locked

    const auto sourceBefore = source.clips;
    const auto destinationClipsBefore = destination.clips;
    const auto destinationTakesBefore = destination.takes;
    juce::String takeName;

    history.beginGroup();   // both tracks are undone together

    if (copy)
    {
        // A copy is a new take of the destination track, and it plays there: the source clip stays where it is.
        Take take;
        take.number = destination.nextTakeNumber++;
        take.name = "Take " + juce::String (take.number);
        take.clip = moved;
        take.clip.fadeInSamples = 0;    // a take has no fades
        take.clip.fadeOutSamples = 0;
        takeName = take.name;

        destination.takes.push_back (take);
        destination.clips.push_back (moved);
        history.record (toTrack, destinationClipsBefore, destination.clips, destinationTakesBefore, destination.takes,
                        "Copy clip to track");
    }
    else
    {
        // A move only reassigns the clip: no take is made, the audio file is the same.
        source.clips.erase (source.clips.begin() + clipIndex);
        destination.clips.push_back (moved);
        history.record (fromTrack, sourceBefore, source.clips, "Move clip to track");
        history.record (toTrack, destinationClipsBefore, destination.clips, "Move clip to track");
    }

    history.endGroup();

    if (! copy)
        engine.getPlayback().setClips (fromTrack, source.clips);

    engine.getPlayback().setClips (toTrack, destination.clips);
    trackArea.selectClip (toTrack, (int) destination.clips.size() - 1);
    trackArea.refreshClips();

    const auto sourceName = juce::String (project.profile().getTrack (fromTrack).label);
    infoLabel.setText (copy ? "Copied the clip to track " + destinationName + " as " + takeName
                            : "Moved the clip from track " + sourceName + " to track " + destinationName,
                       juce::dontSendNotification);
}

void MainComponent::duplicateSelectedClip()
{
    if (transport.getState() == TransportState::recording)
        return;

    const auto selection = trackArea.getSelection();

    if (selection.track < 0 || selection.clip < 0)
    {
        infoLabel.setText ("Select a clip to duplicate", juce::dontSendNotification);
        return;
    }

    auto& clips = project.getTrack (selection.track).clips;

    if ((size_t) selection.clip >= clips.size())
    {
        trackArea.clearSelection();
        return;
    }

    const auto before = clips;

    clips.push_back (duplicatedClip (clips[(size_t) selection.clip]));

    history.record (selection.track, before, clips, "Duplicate clip");
    engine.getPlayback().setClips (selection.track, clips);
    trackArea.selectClip (selection.track, (int) clips.size() - 1);
    trackArea.refreshClips();
    infoLabel.setText ("Duplicated the clip after its end", juce::dontSendNotification);
}

void MainComponent::togglePlayPause()
{
    if (shuttleDirection != 0 || transport.isPlayheadLocked())
        return;

    if (transport.getState() == TransportState::stopped)
    {
        transport.play();
    }
    else
    {
        stopRecording();      // ends a take if one is running
        transport.stop();     // the playhead stays where it is
    }
}

void MainComponent::applyHistoryResult (const std::vector<int>& changedTracks, const juce::String& message)
{
    if (changedTracks.empty())
        return;

    for (int track : changedTracks)
        engine.getPlayback().setClips (track, project.getTrack (track).clips);

    trackArea.clearSelection();
    trackArea.refreshClips();
    infoLabel.setText (message, juce::dontSendNotification);
}

void MainComponent::performUndo()
{
    if (transport.getState() == TransportState::recording)
        return;

    const auto name = history.getUndoName();
    applyHistoryResult (history.undo (project), "Undid: " + name);
}

void MainComponent::performRedo()
{
    if (transport.getState() == TransportState::recording)
        return;

    const auto name = history.getRedoName();
    applyHistoryResult (history.redo (project), "Redid: " + name);
}

void MainComponent::updateShuttle()
{
    const int direction = ffButton.isDown() ? 1 : (rwButton.isDown() ? -1 : 0);

    if (direction == shuttleDirection)
        return;

    if (shuttleDirection == 0)   // a shuttle starts: park the transport, remember if it was playing
    {
        if (transport.isPlayheadLocked())
            return;

        resumeAfterShuttle = transport.getState() == TransportState::playing;
        stopRecording();
        transport.stop();
    }

    shuttleDirection = direction;

    if (direction == 0 && resumeAfterShuttle)   // released: carry on playing from the new position
    {
        resumeAfterShuttle = false;
        transport.play();
    }
}

void MainComponent::timerCallback()
{
    const auto nowMs = juce::Time::getMillisecondCounter();
    const double elapsed = juce::jmin (0.2, (double) (nowMs - lastTickMs) / 1000.0);
    lastTickMs = nowMs;

    if (shuttleDirection != 0)
        transport.locate (transport.getPositionSamples()
                            + (juce::int64) std::llround (shuttleDirection * shuttleSpeed * elapsed * engine.getSampleRate()));

    {
        // The gain reduction meters of the strip panel show the selected track.
        const auto& playback = engine.getPlayback();
        stripPanel.setReductionMeters (playback.getGateReductionDb (selectedTrackIndex),
                                       playback.getCompressorReductionDb (selectedTrackIndex),
                                       playback.getLimiterReductionDb (selectedTrackIndex));
    }

    const double seconds = (double) transport.getPositionSamples() / engine.getSampleRate();

    const int totalMs = (int) (seconds * 1000.0);
    const bool tempoChanged = project.tempo.bpm != shownBpm || project.tempo.signature.numerator != shownNumerator
                                || project.tempo.signature.denominator != shownDenominator;

    // Nothing is rebuilt while the playhead stands still and the tempo is the same (the usual state).
    if (totalMs != shownMs || tempoChanged)
    {
        shownMs = totalMs;

        timeLabel.setText (juce::String::formatted ("%02d:%02d:%02d.%03d",
                                                    totalMs / 3600000, (totalMs / 60000) % 60,
                                                    (totalMs / 1000) % 60, totalMs % 1000),
                           juce::dontSendNotification);

        const auto bb = project.tempo.toBarsBeats (seconds);
        barsLabel.setText (juce::String::formatted ("%03d | %d | %03d", bb.bar, bb.beat, bb.tick),
                           juce::dontSendNotification);
    }

    if (tempoChanged)
    {
        shownBpm = project.tempo.bpm;
        shownNumerator = project.tempo.signature.numerator;
        shownDenominator = project.tempo.signature.denominator;

        tempoLabel.setText (TempoEditor::formatBpm (project.tempo.bpm) + " BPM  "
                              + juce::String (project.tempo.signature.numerator) + "/"
                              + juce::String (project.tempo.signature.denominator),
                            juce::dontSendNotification);   // double-click: the tempo editor
    }

    // The punch-out was reached: close the take and go back to the pre-roll position.
    if (punchSession.active && engine.getCapture().isRecording() && engine.getCapture().isWindowFinished())
        finishPunch();

    // The transport stopped by itself (the song end marker): close the take.
    if (engine.getCapture().isRecording() && transport.getState() != TransportState::recording)
    {
        stopRecording();
        infoLabel.setText ("Recording stopped at the song end marker", juce::dontSendNotification);
    }

    syncPlaybackState();
    updateRecordingInfo();
    trackArea.updateMeters();

    if (++monitorTick >= 10)   // three times a second: follows the mixer's device, and reopens a monitor device that stopped
    {
        monitorTick = 0;
        engine.getMonitorOutput().update (engine.getDeviceManager().getAudioDeviceSetup().outputDeviceName);
    }

    if (++diskTick >= 30)
    {
        diskTick = 0;
        updateDiskInfo();
    }

    if (++dirtyTick >= 15)   // twice a second: are there unsaved changes?
    {
        dirtyTick = 0;
        updateDirtyState();
        runAutosave();
    }

    const bool recording = transport.getState() == TransportState::recording;

    // The transport pictures: filled while active, outlined while idle.
    const auto transportState = transport.getState();
    playButton.setActive (transportState == TransportState::playing);
    stopButton.setActive (transportState == TransportState::stopped);
    recordButton.setActive (recording);

    undoButton.setEnabled (history.canUndo() && ! recording);
    redoButton.setEnabled (history.canRedo() && ! recording);
    pasteButton.setEnabled (hasClipboard && ! recording);

    // The scrollable timeline always extends past the last clip and the playhead. The end of the last clip is
    // looked up five times a second, not at every tick.
    const double rate = engine.getSampleRate();

    if (timelineTick++ % 6 == 0)
    {
        clipsEndSeconds = 0.0;

        for (int i = 0; i < project.activeTrackCount(); ++i)
            for (const auto& clip : project.getTrack (i).clips)
                clipsEndSeconds = juce::jmax (clipsEndSeconds, (double) clip.timelineEnd() / rate);
    }

    const double timelineEnd = juce::jmax (seconds, clipsEndSeconds);

    trackArea.setSampleRate (rate);
    trackArea.setTimelineSeconds (timelineEnd + 60.0);
    trackArea.setPlayheadSeconds (seconds, transport.getState() != TransportState::stopped);
}

// =========================================================================================================
// Menu bar
// =========================================================================================================

namespace
{
enum MenuId { idNew = 1, idOpen, idSave, idSaveAs, idShowFolder, idCleanUnused, idQuit,
              idUndo, idRedo, idSplit, idCopy, idPaste, idDuplicate, idDelete, idMerge,
              idSettings, idOptionsPunch, idOptionsLoop, idExportMain,
              idAutosaveBase = 20,     // 20 ... 24: the five autosave choices
              idPresetBase = 5000,     // 5001 ...: the Channel Strip Presets submenu (items of StripPanel::createPresetMenu)
              idTemplateBase = 7000 }; // 7001 ...: the Song Templates submenu (items of SongTemplateMenu::createMenu)

constexpr int autosaveChoices[] = { 0, 1, 2, 5, 10 };   // minutes, 0 = off

void showWarning (const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, message);
}
}

juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Options", "Settings" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int topLevelMenuIndex, const juce::String&)
{
    juce::PopupMenu menu;
    const bool recording = isRecordingNow();

   #if JUCE_MAC
    const juce::String mod = "Cmd+";
   #else
    const juce::String mod = "Ctrl+";
   #endif

    auto add = [&menu] (int id, const juce::String& text, const juce::String& shortcut, bool enabled, bool ticked = false)
    {
        juce::PopupMenu::Item item (text);
        item.setID (id).setEnabled (enabled).setTicked (ticked);

        if (shortcut.isNotEmpty())
            item.shortcutKeyDescription = shortcut;

        menu.addItem (item);
    };

    if (topLevelMenuIndex == 0)
    {
        add (idNew,  "New Project...",     mod + "N",         ! recording);
        add (idOpen, "Open Project...",    mod + "O",         ! recording);
        menu.addSeparator();
        add (idSave,   "Save",             mod + "S",         ! recording);
        add (idSaveAs, "Save As...",       mod + "Shift+S",   ! recording);
        menu.addSeparator();
        add (idExportMain, "Export Main Mix...", {}, ! recording);
        menu.addSeparator();
        add (idShowFolder, "Show Project Folder", {}, true);
        add (idCleanUnused, "Clean Unused Files...", {}, true);
        menu.addSeparator();

        juce::PopupMenu autosaveMenu;
        const int current = settings.getAutosaveMinutes();

        for (int i = 0; i < (int) std::size (autosaveChoices); ++i)
        {
            const int minutes = autosaveChoices[i];
            const juce::String text = minutes == 0 ? juce::String ("Off")
                                    : minutes == 1 ? juce::String ("Every minute")
                                                   : "Every " + juce::String (minutes) + " minutes";

            juce::PopupMenu::Item item (text);
            item.setID (idAutosaveBase + i).setTicked (minutes == current);
            autosaveMenu.addItem (item);
        }

        menu.addSubMenu ("Song Templates", songTemplateMenu.createMenu (idTemplateBase));
        menu.addSubMenu ("Channel Strip Presets", stripPanel.createPresetMenu (idPresetBase));
        menu.addSubMenu ("Autosave", autosaveMenu);
       #if ! JUCE_MAC
        menu.addSeparator();
        add (idQuit, "Quit", mod + "Q", true);
       #endif
    }
    else if (topLevelMenuIndex == 1)
    {
        add (idUndo, history.canUndo() ? "Undo " + history.getUndoName() : juce::String ("Undo"), mod + "Z", history.canUndo() && ! recording);
        add (idRedo, history.canRedo() ? "Redo " + history.getRedoName() : juce::String ("Redo"), mod + "Shift+Z", history.canRedo() && ! recording);
        menu.addSeparator();
        add (idSplit,     "Split at Playhead", "S",          ! recording);
        add (idCopy,      "Copy Clip",         mod + "C",    ! recording);
        add (idPaste,     "Paste Clip",        mod + "V",    hasClipboard && ! recording);
        add (idDuplicate, "Duplicate Clip",    mod + "D",    ! recording);
        add (idDelete,    "Delete Clip",       "Del",        ! recording);
        menu.addSeparator();
        add (idMerge, "Merge Clips", {}, ! recording);
    }
    else if (topLevelMenuIndex == 2)
    {
        // The same functions as the Punch and Loop buttons of the toolbar (ticked = on).
        add (idOptionsPunch, "Punch", {}, ! recording, project.punchEnabled);
        add (idOptionsLoop,  "Loop",  {}, project.punchEnabled, loopEnabled);
    }
    else
    {
        add (idSettings, "Settings...", mod + ",", true);
    }

    return menu;
}

void MainComponent::menuItemSelected (int menuItemID, int)
{
    switch (menuItemID)
    {
        case idNew:        newProject(); break;
        case idOpen:       openProject(); break;
        case idSave:       saveProject(); break;
        case idSaveAs:     saveProjectAs(); break;
        case idShowFolder: projectFolder.revealToUser(); break;
        case idCleanUnused: cleanUnusedFiles(); break;
        case idExportMain: exportMainMix(); break;
        case idQuit:       juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
        case idUndo:       performUndo(); break;
        case idRedo:       performRedo(); break;
        case idSplit:      splitSelectedClip(); break;
        case idCopy:       copySelectedClip(); break;
        case idPaste:      pasteClip(); break;
        case idDuplicate:  duplicateSelectedClip(); break;
        case idDelete:     deleteSelectedClip(); break;
        case idMerge:      mergeClips(); break;
        case idOptionsPunch: setPunchEnabled (! project.punchEnabled); break;
        case idOptionsLoop:  setLoopEnabled (! loopEnabled); break;
        case idSettings:   openSettings(); break;

        default:
            if (menuItemID > idTemplateBase)
            {
                songTemplateMenu.handleMenuResult (menuItemID - idTemplateBase);
            }
            else if (menuItemID > idPresetBase)
            {
                stripPanel.handlePresetMenuResult (menuItemID - idPresetBase);
            }
            else if (menuItemID >= idAutosaveBase && menuItemID < idAutosaveBase + (int) std::size (autosaveChoices))
            {
                const int minutes = autosaveChoices[menuItemID - idAutosaveBase];
                settings.setAutosaveMinutes (minutes);
                settings.save();
                autosaveArmed = false;   // the interval starts again
                infoLabel.setText (minutes == 0 ? juce::String ("Autosave is off")
                                                : "Autosave every " + juce::String (minutes) + (minutes == 1 ? " minute" : " minutes"),
                                   juce::dontSendNotification);
            }
            break;
    }
}

// =========================================================================================================
// Song (project) folder: <Name>/<Name>.aravel + audio/
// =========================================================================================================

bool MainComponent::isRecordingNow()
{
    return engine.getCapture().isRecording();
}

/** The disk space is that of the volume of the project folder (the folder itself may not exist yet). */
juce::File MainComponent::getDiskCheckFolder() const
{
    auto f = projectFolder;

    while (! f.exists() && f != f.getParentDirectory())
        f = f.getParentDirectory();

    return f;
}

/** The clip positions are in samples at one rate. A project with audio keeps the rate it was recorded at. */
double MainComponent::getRateToSave() const
{
    bool hasAudio = false;

    for (int i = 0; i < project.getNumTracks() && ! hasAudio; ++i)
        hasAudio = ! project.getTrack (i).clips.empty() || ! project.getTrack (i).takes.empty();

    const double deviceRate = engine.getSampleRate();

    if (hasAudio && projectSampleRate > 0.0)
        return projectSampleRate;

    return deviceRate > 0.0 ? deviceRate : projectSampleRate;
}

void MainComponent::refreshTitle()
{
    lastTitle = {};
    updateTitle();
}

void MainComponent::updateTitle()
{
    const auto text = projectFolder.getFileName() + (projectDirty ? " *" : "");

    if (text == lastTitle)
        return;

    lastTitle = text;

    if (onTitleChanged != nullptr)
        onTitleChanged (text);
}

/** Unsaved changes = what would be written now differs from what was last saved or loaded (so undoing back to the
    saved state is clean again). Not checked while recording (the take is added when the recording stops). */
void MainComponent::updateDirtyState()
{
    if (! isRecordingNow())
    {
        currentFingerprint = projectfile::fingerprint (project, projectFolder);
        projectDirty = currentFingerprint != savedFingerprint;
    }

    updateTitle();
}

/** Autosave: when there are unsaved changes, a copy of the project is written to project.autosave.aravel once the
    chosen interval has passed (the interval starts with the first change after a save or an earlier autosave).
    The song file is never touched. Not while recording. The file is deleted by Save, by "Don't save", and when the
    changes are undone back to the saved state. */
void MainComponent::runAutosave()
{
    if (isRecordingNow() || promptOpen)
        return;

    if (! projectDirty)
    {
        autosaveArmed = false;

        if (autosaveOnDisk)
        {
            projectfile::discardAutosave (projectFolder);
            autosaveOnDisk = false;
            autosavedFingerprint = 0;
        }

        return;
    }

    const int minutes = settings.getAutosaveMinutes();

    if (minutes <= 0 || (autosaveOnDisk && currentFingerprint == autosavedFingerprint))   // off, or this state is already autosaved
    {
        autosaveArmed = false;
        return;
    }

    const auto now = juce::Time::getMillisecondCounter();

    if (! autosaveArmed)
    {
        autosaveArmed = true;
        autosaveDueMs = now + (juce::uint32) minutes * 60000u;
        return;
    }

    if ((juce::int32) (now - autosaveDueMs) < 0)
        return;

    autosaveArmed = false;

    juce::String error;

    if (projectfile::saveAutosave (project, projectFolder, getRateToSave(), error))
    {
        autosaveOnDisk = true;
        autosavedFingerprint = currentFingerprint;
    }
    else
    {
        infoLabel.setText ("Autosave failed: " + error, juce::dontSendNotification);
    }
}

/** After a project was opened: if an autosave with unsaved work from an earlier run is there, ask what to do with it. */
void MainComponent::offerAutosaveRecovery()
{
    if (promptOpen || ! projectfile::getAutosaveFile (projectFolder).existsAsFile())
        return;

    if (! projectfile::hasRecoverableAutosave (projectFolder))
    {
        projectfile::discardAutosave (projectFolder);   // the same as the saved project, or unreadable: nothing to offer
        return;
    }

    promptOpen = true;

    auto* window = new juce::AlertWindow ("Recover unsaved changes?",
                                          "\"" + projectFolder.getFileName() + "\" has an autosaved version with changes that were never saved "
                                          "(the app may have closed unexpectedly).\n\nRecover them? Nothing is replaced until you press Save.",
                                          juce::MessageBoxIconType::QuestionIcon);
    window->addButton ("Recover", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Discard", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), folder = projectFolder] (int result)
        {
            if (safe == nullptr)
                return;

            safe->promptOpen = false;

            if (safe->projectFolder != folder)
                return;

            if (result == 1)
                safe->recoverAutosave();
            else
                projectfile::discardAutosave (folder);
        }),
        true);
}

void MainComponent::recoverAutosave()
{
    Project recovered;
    const auto result = projectfile::loadAutosave (projectFolder, recovered);

    if (! result.ok)
    {
        projectfile::discardAutosave (projectFolder);
        showWarning ("Could not recover", result.error);
        return;
    }

    const auto savedState = savedFingerprint;

    recovered.setMainShown (project.isMainShown());
    recovered.mainOutput = project.mainOutput;
    project = recovered;

    if (result.sampleRate > 0.0)
        projectSampleRate = result.sampleRate;

    transport.stop();
    applyLoadedProject();

    savedFingerprint = savedState;   // still compared with what is saved, so the project shows as changed
    updateDirtyState();

    autosaveOnDisk = true;
    autosavedFingerprint = currentFingerprint;
    infoLabel.setText ("Recovered the autosaved changes. Press Save to keep them", juce::dontSendNotification);
}

void MainComponent::openStartupProject()
{
    const auto scratch = apppaths::getScratchProjectFolder();
    const auto lastPath = settings.getLastProjectFolder();
    const juce::File last (lastPath);

    if (lastPath.isNotEmpty() && projectfile::isProjectFolder (last) && loadProject (last))
        return;

    projectFolder = scratch;

    if (projectfile::isProjectFolder (scratch))
    {
        if (loadProject (scratch))
        {
            if (lastPath.isNotEmpty() && last != scratch)
                infoLabel.setText ("The last project was not found: started with \"Untitled\"", juce::dontSendNotification);

            return;
        }

        // Damaged: keep the file for inspection and start again.
        projectfile::getProjectFile (scratch).moveFileTo (scratch.getChildFile (scratch.getFileName() + projectfile::damagedSuffix));
    }

    // Nothing to reopen: the first start asks for the mixer model (or an existing project).
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
                                     { if (safe != nullptr) safe->askFirstLaunchModel(); });
}

/** Opens a window with one button per mixer model (the last chosen one is the default). `result` gets the model.
    With `withOpenExisting` there is also an "Open existing project..." button (result == -1). Cancel (when
    allowed) does nothing. */
void MainComponent::askModel (const juce::String& heading, const juce::String& message, bool withOpenExisting, bool withCancel,
                              std::function<void (int)> onChosen)
{
    auto* window = new juce::AlertWindow (heading, message, juce::MessageBoxIconType::QuestionIcon);

    const auto last = settings.getLastModel();

    for (auto m : { Model::model12, Model::model16, Model::model24 })
        window->addButton (DeviceProfile::get (m).name, 10 + DeviceProfile::toIndex (m),
                           m == last ? juce::KeyPress (juce::KeyPress::returnKey) : juce::KeyPress());

    if (withOpenExisting)
        window->addButton ("Open existing project...", 1);

    if (withCancel)
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([onChosen] (int result)
        {
            if (result >= 10)
                onChosen (result - 10);
            else if (result == 1)
                onChosen (-1);
        }),
        true);
}

/** First start: choose the model of the first project, or open one that exists. */
void MainComponent::askFirstLaunchModel()
{
    askModel ("Welcome to Aravel",
              "Which TASCAM mixer do you record with? The model is fixed for a project: it decides the tracks. "
              "You can start other projects for the other models later (File > New Project).",
              true, false,
              [safe = juce::Component::SafePointer<MainComponent> (this)] (int choice)
              {
                  if (safe == nullptr)
                      return;

                  if (choice >= 0)
                  {
                      safe->createScratchProject ((Model) choice);
                      return;
                  }

                  const auto start = apppaths::getSongsFolder();
                  start.createDirectory();
                  safe->fileChooser = std::make_unique<juce::FileChooser> ("Open project", start, "*");
                  safe->fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                      [safe] (const juce::FileChooser& chooser)
                      {
                          if (safe == nullptr)
                              return;

                          const auto folder = chooser.getResult();

                          if (folder == juce::File() || ! projectfile::isProjectFolder (folder) || ! safe->loadProject (folder))
                              safe->askFirstLaunchModel();   // cancelled or not a project: ask again
                      });
              });
}

/** The scratch project "Untitled" for a model (named later with Save As). */
void MainComponent::createScratchProject (Model model)
{
    settings.setLastModel (model);
    settings.save();

    const auto scratch = apppaths::getScratchProjectFolder();
    projectFolder = scratch;

    juce::String error;

    if (projectfile::createEmptyProject (scratch, model, error))
        loadProject (scratch);
    else
        infoLabel.setText ("Cannot create the project folder: " + error, juce::dontSendNotification);
}

/** Opens the project in `folder`. On failure nothing changes and the user is told why. */
bool MainComponent::loadProject (const juce::File& folder)
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording first", juce::dontSendNotification);
        return false;
    }

    Project loaded;   // load() makes it a project of the model that the file says
    const auto result = projectfile::load (folder, loaded);

    if (! result.ok)
    {
        infoLabel.setText ("Could not open the project: " + result.error, juce::dontSendNotification);
        showWarning ("Could not open the project", result.error);
        return false;
    }

    transport.stop();

    // Whether Main is shown and where it plays to are app settings, not part of the project.
    loaded.setMainShown (project.isMainShown());
    loaded.mainOutput = settings.getMainOutput (loaded.getModel());

    // A project of another mixer model has other tracks: the audio engine lays them out again, and the
    // Settings window (it shows the model's Main output choices) is closed.
    const bool modelChanged = loaded.getModel() != project.getModel();

    if (modelChanged)
    {
        settingsWindow.reset();
        engine.setModel (loaded.getModel());
    }

    project = loaded;
    projectFolder = folder;
    projectSampleRate = result.sampleRate;

    settings.setLastProjectFolder (folder.getFullPathName());
    settings.save();

    applyLoadedProject();

    juce::StringArray notes;

    if (! result.missingFiles.empty())
    {
        juce::String text = juce::String ((int) result.missingFiles.size())
                              + (result.missingFiles.size() == 1 ? " audio file is" : " audio files are")
                              + " missing. The clips stay in the project and play silence until the files are back in place:";

        for (size_t i = 0; i < result.missingFiles.size() && i < 5; ++i)
            text << "\n" << result.missingFiles[i].getFullPathName();

        if (result.missingFiles.size() > 5)
            text << "\n...";

        notes.add (text);
    }

    bool hasAudio = false;
    for (int i = 0; i < project.getNumTracks() && ! hasAudio; ++i)
        hasAudio = ! project.getTrack (i).clips.empty();

    const double deviceRate = engine.getSampleRate();

    if (hasAudio && result.sampleRate > 0.0 && deviceRate > 0.0 && std::abs (result.sampleRate - deviceRate) > 0.5)
        notes.add ("This project was recorded at " + juce::String (result.sampleRate / 1000.0, 1) + " kHz, but the audio device runs at "
                   + juce::String (deviceRate / 1000.0, 1) + " kHz. The clips would play at the wrong speed: set the device to "
                   + juce::String (result.sampleRate / 1000.0, 1) + " kHz in Settings.");

    if (result.skippedClips > 0)
        notes.add (juce::String (result.skippedClips) + " clip(s) with invalid data in the project file were left out.");

    infoLabel.setText (notes.isEmpty() ? "Opened " + folder.getFullPathName() : "Opened " + folder.getFileName() + " - see the warning",
                       juce::dontSendNotification);

    if (! notes.isEmpty())
        showWarning ("Project opened with problems", notes.joinIntoString ("\n\n"));

    offerAutosaveRecovery();
    return true;
}

/** Everything that shows or plays the project is told that it is a different one now. */
void MainComponent::applyLoadedProject()
{
    auto& playback = engine.getPlayback();

    applyMainOutput();
    applyMonitor();      // the monitor pair follows the model's number of outputs

    for (int i = 0; i < project.getNumTracks(); ++i)
        playback.setClips (i, project.getTrack (i).clips);

    history.clear();
    hasClipboard = false;
    selectedTrackIndex = 0;
    punchSession.active = false;
    loopEnabled = false;   // Loop is not saved in the song

    trackArea.setSongMarkers (project.songStart, project.songEnd);
    refreshPunchView();
    trackArea.rebuild();                 // the rows are made again, so their buttons need the focus rule again
    disableButtonFocus (trackArea);
    trackArea.repaintGrid();
    stripPanel.clearPresetNames();       // "Preset: None" for every track of the opened song
    stripPanel.setTrack (project.getTrack (0), project.profile());

    transport.setSongEnd (project.songEnd);      // the transport stops at the song end marker of the loaded song
    transport.locate (project.songStart);

    savedFingerprint = projectfile::fingerprint (project, projectFolder);
    currentFingerprint = savedFingerprint;
    projectDirty = false;
    autosaveArmed = false;
    autosaveOnDisk = false;
    autosavedFingerprint = 0;
    refreshTitle();
    updateDeviceLabel();
    updateDiskInfo();
}

bool MainComponent::saveProject()
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording before saving", juce::dontSendNotification);
        return false;
    }

    juce::String error;
    const double rate = getRateToSave();

    if (! projectfile::save (project, projectFolder, rate, error))
    {
        infoLabel.setText ("Could not save: " + error, juce::dontSendNotification);
        showWarning ("Could not save the project", error);
        return false;
    }

    projectSampleRate = rate;
    savedFingerprint = projectfile::fingerprint (project, projectFolder);
    currentFingerprint = savedFingerprint;
    projectDirty = false;
    autosaveArmed = false;        // the save deleted the autosave file
    autosaveOnDisk = false;
    autosavedFingerprint = 0;
    updateTitle();
    infoLabel.setText ("Saved " + projectFolder.getFullPathName(), juce::dontSendNotification);
    return true;
}

/** File > Clean Unused Files: deletes the .wav files in the project's audio folder that no clip and no take uses
    (clips that were deleted, takes that were deleted, merge sources ...). Asks first and lists what it found. */
/** File > Export Main Mix: checks the Main track, then opens the export window (modal: the song files must stay
    where they are while it renders). */
void MainComponent::exportMainMix()
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording before exporting", juce::dontSendNotification);
        return;
    }

    if (exportWindow != nullptr)
    {
        exportWindow->toFront (true);
        return;
    }

    if (promptOpen)
        return;

    const int mainIndex = project.profile().mainTrackIndex();
    const auto& mainTrack = project.getTrack (mainIndex);

    const auto check = mixdown::checkMainTrack (mainTrack);

    if (! check.ok)
    {
        showWarning ("Export Main Mix", check.error);
        return;
    }

    const auto range = mixdown::resolveRange (project.songStart, project.songEnd, check);

    if (! range.valid)
    {
        showWarning ("Export Main Mix", range.error);
        return;
    }

    if (transport.getState() != TransportState::stopped)
        transport.stop();

    ExportMainMixComponent::Setup setup;
    setup.source.clips = mainTrack.clips;
    setup.source.sampleRate = getRateToSave() > 0.0 ? getRateToSave() : 48000.0;
    setup.source.strip = mainTrack.strip;
    setup.source.strip.bypassAll = setup.source.strip.bypassAll || ! allStripsOn;   // All Channel Strips off: Main's strip is off too
    setup.check = check;
    setup.range = range;
    setup.songName = project.name;
    setup.trackLabel = "Main (USB " + project.profile().getMainLabel() + ")";
    const int wantedOutput = project.profile().getMainOutputChannel (project.mainOutput);
    const auto deviceInfo = engine.getDeviceInfo();
    setup.canPlayAudio = wantedOutput >= 0 && deviceInfo.open && wantedOutput + 2 <= deviceInfo.activeOutputs;

    setup.onPlaybackPrepare = [safe = juce::Component::SafePointer<MainComponent> (this), start = range.start]
    {
        if (safe == nullptr)
            return;

        safe->exportIsolatesMain = true;
        safe->syncPlaybackState();
        safe->transport.stop();
        safe->transport.locate (start);
    };
    setup.onPlaybackPlay = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe != nullptr)
            safe->transport.play();
    };
    setup.onPlaybackStop = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr)
            return;

        safe->transport.stop();
        safe->exportIsolatesMain = false;
        safe->syncPlaybackState();
    };
    setup.onStatus = [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::String& message)
    {
        if (safe != nullptr)
            safe->infoLabel.setText (message, juce::dontSendNotification);
    };
    setup.onClose = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr && safe->exportWindow != nullptr)
            {
                safe->exportWindow->exitModalState (0);
                safe->exportWindow.reset();
            }
        });
    };

    exportWindow = std::make_unique<ToolWindow> ("Export Main Mix",
        new ExportMainMixComponent (std::move (setup), settings),
        [safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe != nullptr && safe->exportWindow != nullptr)
                {
                    safe->exportWindow->exitModalState (0);
                    safe->exportWindow.reset();
                }
            });
        });

    exportWindow->enterModalState (true, nullptr, false);
}

void MainComponent::cleanUnusedFiles()
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording before cleaning unused files", juce::dontSendNotification);
        return;
    }

    if (promptOpen)
        return;

    const auto unused = projectfile::findUnusedFiles (project, projectFolder);

    if (unused.files.empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Clean Unused Files",
                                                "Every audio file in the project's audio folder is used by a clip or a take. Nothing to clean.");
        return;
    }

    const auto audioFolder = projectfile::getAudioFolder (projectFolder);
    juce::String text = juce::String ((int) unused.files.size()) + (unused.files.size() == 1 ? " audio file" : " audio files")
                          + " (" + juce::File::descriptionOfSizeInBytes (unused.bytes)
                          + ") in the project's audio folder " + (unused.files.size() == 1 ? "is" : "are")
                          + " not used by any clip or take:\n";

    for (size_t i = 0; i < unused.files.size() && i < 6; ++i)
        text << "\n" << unused.files[i].getRelativePathFrom (projectFolder).replaceCharacter ('\\', '/');

    if (unused.files.size() > 6)
        text << "\n... and " << juce::String ((int) unused.files.size() - 6) << " more";

    text << "\n\nThey will be deleted for good. The project is saved first if it has unsaved changes, and the undo history is cleared.";

    promptOpen = true;

    auto* window = new juce::AlertWindow ("Delete unused files?", text, juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Delete files", 1);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), folder = projectFolder] (int result)
        {
            if (safe == nullptr)
                return;

            safe->promptOpen = false;

            if (result == 1 && safe->projectFolder == folder)
                safe->performCleanUnusedFiles();
        }),
        true);
}

void MainComponent::performCleanUnusedFiles()
{
    if (isRecordingNow())
        return;

    if (projectDirty && ! saveProject())   // the saved project must not need any of these files
        return;

    const auto unused = projectfile::findUnusedFiles (project, projectFolder);   // again: nothing changed meanwhile, but be sure

    // The playback thread may still have a deleted clip's file open (Windows cannot delete open files): let it
    // close the files first. The undo history could bring back clips that use the files: it is cleared.
    for (int i = 0; i < project.getNumTracks(); ++i)
        engine.getPlayback().setClips (i, {});

    juce::Thread::sleep (100);

    const auto result = projectfile::deleteUnusedFiles (unused.files, projectFolder);

    for (int i = 0; i < project.getNumTracks(); ++i)
        engine.getPlayback().setClips (i, project.getTrack (i).clips);

    history.clear();
    updateDiskInfo();

    juce::String message = "Deleted " + juce::String (result.deleted) + (result.deleted == 1 ? " unused file (" : " unused files (")
                             + juce::File::descriptionOfSizeInBytes (result.bytesFreed) + ")";

    if (result.failed > 0)
        message << ", " << juce::String (result.failed) << " could not be deleted";

    infoLabel.setText (message, juce::dontSendNotification);

    if (result.failed > 0)
        showWarning ("Some files could not be deleted", juce::String (result.failed) + " unused file(s) could not be deleted. "
                                                            "Are they open in another program?");
}

/** Renames the project folder. Unsaved changes are saved first and the project is opened again from its new place
    (like Save As, this starts the undo history again). Returns an error text, or an empty string when it worked. */
juce::String MainComponent::renameProject (const juce::String& newName)
{
    if (isRecordingNow())
        return "Stop recording before renaming the project.";

    const auto name = newName.trim();
    const auto problem = projectfile::validateProjectName (name, projectFolder);

    if (problem.isNotEmpty())
        return problem;

    if (name == projectFolder.getFileName())
        return {};

    if (projectDirty && ! saveProject())
        return "The project could not be saved, so it was not renamed.";

    // The playback thread keeps the audio files open: let it close them first (a folder with open files cannot be
    // renamed on Windows).
    for (int i = 0; i < project.getNumTracks(); ++i)
        engine.getPlayback().setClips (i, {});

    juce::Thread::sleep (100);

    juce::File renamed;
    juce::String error;

    if (! projectfile::renameFolder (projectFolder, name, renamed, error))
    {
        for (int i = 0; i < project.getNumTracks(); ++i)   // nothing moved: the clips play again
            engine.getPlayback().setClips (i, project.getTrack (i).clips);

        return error;
    }

    if (! loadProject (renamed))
        return "The project was renamed to \"" + renamed.getFullPathName() + "\" but could not be reopened.";

    infoLabel.setText ("Renamed to " + renamed.getFileName(), juce::dontSendNotification);
    return {};
}

/** `suggestedName` is only the suggestion shown in the dialog. The chosen path is the new project folder. */
void MainComponent::launchProjectChooser (const juce::String& dialogTitle, const juce::String& suggestedName, bool openExisting,
                                          std::function<void (const juce::File&)> onChosen)
{
    const auto start = apppaths::getSongsFolder();
    start.createDirectory();

    fileChooser = std::make_unique<juce::FileChooser> (dialogTitle, openExisting ? start : start.getChildFile (suggestedName), "*");

    const int chooserFlags = openExisting ? (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories)
                                   : (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles);

    fileChooser->launchAsync (chooserFlags,
        [safe = juce::Component::SafePointer<MainComponent> (this), onChosen] (const juce::FileChooser& chooser)
        {
            const auto result = chooser.getResult();

            if (safe != nullptr && result != juce::File())
                onChosen (result);
        });
}

/** A folder for a new project: it must not exist yet (an empty folder is fine). */
bool MainComponent::prepareNewFolder (const juce::File& folder, juce::String& error) const
{
    const auto name = folder.getFileName();

    if (folder.existsAsFile())
    {
        error = "\"" + name + "\" is a file, not a folder. Choose another name.";
        return false;
    }

    if (folder.isDirectory())
    {
        if (projectfile::isProjectFolder (folder))
        {
            error = "A project named \"" + name + "\" already exists there. Use Open Project to open it, or choose another name.";
            return false;
        }

        if (folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0)
        {
            error = "The folder \"" + name + "\" already exists and is not empty. Choose another name.";
            return false;
        }

        folder.deleteRecursively();   // empty: it is made again when the project is written
    }

    return true;
}

/** "Save changes?" before the open project is replaced or the app quits. Save: proceeds when the save worked.
    Don't save: proceeds. Cancel: nothing. */
void MainComponent::confirmDiscardChanges (std::function<void()> proceed)
{
    if (promptOpen)
        return;

    updateDirtyState();

    if (! projectDirty)
    {
        if (autosaveOnDisk)
        {
            projectfile::discardAutosave (projectFolder);   // changes that were undone: nothing to recover
            autosaveOnDisk = false;
        }

        proceed();
        return;
    }

    promptOpen = true;

    auto* window = new juce::AlertWindow ("Unsaved changes",
                                          "Save the changes to \"" + projectFolder.getFileName() + "\" before continuing?",
                                          juce::MessageBoxIconType::QuestionIcon);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Don't save", 2);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), proceed] (int result)
        {
            if (safe == nullptr)
                return;

            safe->promptOpen = false;

            if (result == 1)
            {
                if (safe->saveProject())
                    proceed();
            }
            else if (result == 2)
            {
                projectfile::discardAutosave (safe->projectFolder);   // "Don't save" also means: no recovery next time
                safe->autosaveOnDisk = false;
                proceed();
            }
        }),
        true);
}

void MainComponent::requestQuit (std::function<void()> proceed)
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording before closing the app", juce::dontSendNotification);
        return;
    }

    confirmDiscardChanges (std::move (proceed));
}

void MainComponent::newProject()
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording before starting a new project", juce::dontSendNotification);
        return;
    }

    confirmDiscardChanges ([safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr)
            return;

        safe->askModel ("New project", "Which TASCAM mixer is the project for? The model cannot be changed afterwards.",
                        false, true,
                        [safe] (int choice)
                        {
                            if (safe == nullptr || choice < 0)
                                return;

                            const auto model = (Model) choice;
                            safe->settings.setLastModel (model);
                            safe->settings.save();

                            safe->launchProjectChooser ("New project (type a name for its folder)", "New project", false,
                                                        [safe, model] (const juce::File& folder)
                                                        { if (safe != nullptr) safe->createAndOpenProject (folder, model); });
                        });
    });
}

void MainComponent::createAndOpenProject (const juce::File& folder, Model model)
{
    juce::String error;

    if (! prepareNewFolder (folder, error) || ! projectfile::createEmptyProject (folder, model, error))
    {
        infoLabel.setText ("Could not create the project: " + error, juce::dontSendNotification);
        showWarning ("Could not create the project", error);
        return;
    }

    if (loadProject (folder))
        infoLabel.setText ("New project " + folder.getFullPathName(), juce::dontSendNotification);
}

void MainComponent::openProject()
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording before opening a project", juce::dontSendNotification);
        return;
    }

    confirmDiscardChanges ([safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr)
            return;

        safe->launchProjectChooser ("Open project (choose the project folder)", {}, true,
            [safe] (const juce::File& folder)
            {
                if (safe == nullptr)
                    return;

                if (! projectfile::isProjectFolder (folder))
                {
                    const auto message = "\"" + folder.getFileName() + "\" is not a song folder (it has no \"" + folder.getFileName() + projectfile::songFileExtension + "\" file).";
                    safe->infoLabel.setText (message, juce::dontSendNotification);
                    showWarning ("Not a project folder", message);
                    return;
                }

                safe->loadProject (folder);
            });
    });
}

void MainComponent::saveProjectAs()
{
    if (isRecordingNow())
    {
        infoLabel.setText ("Stop recording before saving", juce::dontSendNotification);
        return;
    }

    const bool scratch = projectFolder == apppaths::getScratchProjectFolder();

    launchProjectChooser ("Save project as (type a name for the new folder)",
                          scratch ? juce::String ("My project") : projectFolder.getFileName() + " copy", false,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::File& target)
                          { if (safe != nullptr) safe->performSaveAs (target); });
}

/** Save As makes a new project folder. The unnamed starting project is moved (so no "Untitled" is left behind); any
    other project is copied, audio included, and the original stays as it was last saved. The new folder is then
    opened, so the undo history starts again. */
void MainComponent::performSaveAs (const juce::File& target)
{
    if (isRecordingNow())
        return;

    if (target == projectFolder)
    {
        saveProject();
        return;
    }

    juce::String error;

    if (! prepareNewFolder (target, error))
    {
        infoLabel.setText ("Could not save: " + error, juce::dontSendNotification);
        showWarning ("Could not save the project", error);
        return;
    }

    const bool moveOriginal = projectFolder == apppaths::getScratchProjectFolder();
    const auto oldFolder = projectFolder;
    const double rate = getRateToSave();

    if (moveOriginal)
    {
        // The playback thread keeps the audio files open: let it close them first (a folder with open files
        // cannot be renamed on Windows).
        for (int i = 0; i < project.getNumTracks(); ++i)
            engine.getPlayback().setClips (i, {});

        juce::Thread::sleep (100);
    }

    juce::MouseCursor::showWaitCursor();

    bool ok = projectfile::relocateFolder (oldFolder, target, ! moveOriginal, error);
    const bool folderMoved = ok;

    if (ok)
    {
        // Our clips still point into the old folder: the copy that is written points into the new one.
        Project relocated = project;
        projectfile::relocateFiles (relocated, oldFolder, target);
        ok = projectfile::save (relocated, target, rate, error);
    }

    juce::MouseCursor::hideWaitCursor();

    if (! ok)
    {
        infoLabel.setText ("Could not save: " + error, juce::dontSendNotification);
        showWarning ("Could not save the project", error);

        if (folderMoved && moveOriginal)
        {
            loadProject (target);   // the old folder is gone: carry on with what is in the new one
        }
        else if (moveOriginal)
        {
            for (int i = 0; i < project.getNumTracks(); ++i)   // nothing moved: the clips play again
                engine.getPlayback().setClips (i, project.getTrack (i).clips);
        }

        return;
    }

    if (loadProject (target))
        infoLabel.setText ("Saved as " + target.getFullPathName(), juce::dontSendNotification);
}
} // namespace ts9
