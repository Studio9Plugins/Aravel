#include "ui/SettingsComponent.h"
#include "ui/Colours.h"
#include "ui/TempoEditor.h"

namespace ts9
{
// ------------------------------------------------------------- Device & audio
class SettingsComponent::DevicePage : public juce::Component
{
public:
    DevicePage (AudioEngine& e, AppSettings& s, Model m, Callbacks cb)
        : engine (e), settings (s), model (m), callbacks (std::move (cb)),
          selector (e.getDeviceManager(), 0, DeviceProfile::maxUsbInputs, 0, DeviceProfile::maxDeviceOutputs, false, false, false, false)
    {
        addAndMakeVisible (selector);

        statusLabel.setFont (juce::FontOptions (12.0f));
        statusLabel.setColour (juce::Label::textColourId, colours::mutedText);
        statusLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusLabel);

        channelsWarning.setFont (juce::FontOptions (12.0f));
        channelsWarning.setColour (juce::Label::textColourId, colours::accent);
        channelsWarning.setJustificationType (juce::Justification::topLeft);
        addChildComponent (channelsWarning);

        mainOutLabel.setText ("Main USB output", juce::dontSendNotification);
        const auto& profile = DeviceProfile::get (model);

        for (int choice = 0; choice < profile.getNumMainOutputChoices(); ++choice)
            mainOutBox.addItem (profile.getMainOutputLabel (choice), choice + 1);

        mainOutBox.setSelectedId (settings.getMainOutput (model) + 1, juce::dontSendNotification);
        mainOutBox.onChange = [this]
        {
            if (callbacks.setMainOutput != nullptr)
                callbacks.setMainOutput (mainOutBox.getSelectedId() - 1);
        };
        monitorOutLabel.setText ("Monitor output", juce::dontSendNotification);
        monitorOutBox.onChange = [this] { monitorChosen(); };
        monitorLevel.setSliderStyle (juce::Slider::LinearHorizontal);
        monitorLevel.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
        monitorLevel.setRange (AppSettings::minMonitorLevelDb, 0.0, 0.5);
        monitorLevel.setTextValueSuffix (" dB");
        monitorLevel.setValue (settings.getMonitorLevelDb(), juce::dontSendNotification);
        monitorLevel.onValueChange = [this]
        {
            if (callbacks.setMonitorLevel != nullptr)
                callbacks.setMonitorLevel (monitorLevel.getValue());
        };
        monitorOutNote.setText ("Where you listen besides the mixer: the computer's speakers, a headset or another interface (also in the "
                                "menu at the top right of the main window). It plays the tracks whose headphone button is on, whatever their "
                                "mute and solo; none on: silence. The mixer is not changed.",
                                juce::dontSendNotification);
        styleNote (monitorOutNote);

        mainOutNote.setText ("Listen to Main on any stereo pair of the mixer's USB outputs (after Main's channel strip). "
                             "The tracks on that pair are switched off.", juce::dontSendNotification);
        styleNote (mainOutNote);

        monitorToggle.setButtonText ("Input monitoring");
        monitorToggle.setToggleState (settings.getInputMonitoring(), juce::dontSendNotification);
        monitorToggle.onClick = [this]
        {
            if (callbacks.setInputMonitoring != nullptr)
                callbacks.setInputMonitoring (monitorToggle.getToggleState());
        };
        monitorNote.setText ("While stopped, and on a track that is recording, each track's input goes through its channel strip "
                             "and back to the mixer. With the mixer channel on PC you hear it with the USB latency; on LIVE you "
                             "hear the direct signal as well, so switch this off to avoid doubling.", juce::dontSendNotification);
        styleNote (monitorNote);

        latencyLabel.setText ("Latency compensation", juce::dontSendNotification);
        latencyModeBox.addItem ("Auto", 1);
        latencyModeBox.addItem ("Manual", 2);
        latencyModeBox.setSelectedId (settings.getLatencyAuto() ? 1 : 2, juce::dontSendNotification);
        latencyModeBox.onChange = [this]
        {
            settings.setLatencyAuto (latencyModeBox.getSelectedId() == 1);
            settings.save();
            refresh();

            if (callbacks.latencyChanged != nullptr)
                callbacks.latencyChanged();
        };

        manualEditor.setInputRestrictions (6, "0123456789.");
        manualEditor.setJustification (juce::Justification::centredRight);
        manualEditor.onReturnKey = [this] { commitManual(); };
        manualEditor.onFocusLost = [this] { commitManual(); };
        manualUnit.setText ("ms", juce::dontSendNotification);
        measuredLabel.setColour (juce::Label::textColourId, colours::mutedText);

        runCheckButton.onClick = [this] { if (callbacks.runSetupCheck != nullptr) callbacks.runSetupCheck(); };

        for (auto* c : { (juce::Component*) &mainOutLabel, (juce::Component*) &mainOutBox, (juce::Component*) &mainOutNote,
                         (juce::Component*) &latencyLabel, (juce::Component*) &latencyModeBox, (juce::Component*) &manualEditor,
                         (juce::Component*) &manualUnit, (juce::Component*) &measuredLabel, (juce::Component*) &runCheckButton,
                         (juce::Component*) &monitorToggle, (juce::Component*) &monitorNote,
                         (juce::Component*) &monitorOutLabel, (juce::Component*) &monitorOutBox,
                         (juce::Component*) &monitorLevel, (juce::Component*) &monitorOutNote })
            addAndMakeVisible (c);

        refresh();
        setSize (640, 790);
    }

    void refresh()
    {
        const auto info = engine.getDeviceInfo();

        if (! info.open)
        {
            statusLabel.setText ("No audio device is open. Choose the TASCAM " + juce::String (DeviceProfile::get (model).name) + " above.", juce::dontSendNotification);
        }
        else
        {
            statusLabel.setText (info.name + " (" + info.typeName + ")  -  " + juce::String (info.activeInputs) + " in / "
                                   + juce::String (info.activeOutputs) + " out active  -  "
                                   + juce::String (info.sampleRate / 1000.0, 1) + " kHz"
                                   + (info.bitDepth > 0 ? " / " + juce::String (info.bitDepth) + "-bit" : juce::String())
                                   + "  -  buffer " + juce::String (info.bufferSize) + " samples ("
                                   + juce::String (info.sampleRate > 0.0 ? 1000.0 * info.bufferSize / info.sampleRate : 0.0, 1) + " ms)",
                                 juce::dontSendNotification);
        }

        const auto hint = setupcheck::channelsHint (info, DeviceProfile::get (model));
        channelsWarning.setText (hint.isEmpty() ? juce::String()
                                                : "Only " + juce::String (info.activeInputs) + " in / " + juce::String (info.activeOutputs)
                                                      + " out are active. " + hint,
                                 juce::dontSendNotification);
        channelsWarning.setVisible (hint.isNotEmpty());

        // Off, the devices to listen on, then the pairs that the mixer's device has after the mixer's outputs. The chosen one
        // is kept (and marked) while it is not there.
        {
            const auto& profile = DeviceProfile::get (model);
            const auto device = settings.getMonitorDevice();
            const int pair = settings.getMonitorOutput();
            const int available = info.open ? profile.getNumMonitorChoices (info.activeOutputs) : 1;

            monitorDevices = engine.getMonitorOutput().getDeviceNames();
            monitorOutBox.clear (juce::dontSendNotification);
            monitorOutBox.addItem ("Off", 1);

            const bool missing = device.isNotEmpty() && ! monitorDevices.contains (device);

            if (missing)
                monitorDevices.add (device);

            for (int i = 0; i < monitorDevices.size(); ++i)
                monitorOutBox.addItem (monitorDevices[i] + (missing && i == monitorDevices.size() - 1 ? " (not available)" : ""),
                                       firstMonitorDeviceId + i);

            for (int choice = 1; choice < juce::jmax (available, pair + 1); ++choice)
                monitorOutBox.addItem (profile.getMonitorLabel (choice) + (choice >= available ? " (not on this device)" : ""), choice + 1);

            monitorOutBox.setSelectedId (device.isNotEmpty() ? firstMonitorDeviceId + monitorDevices.indexOf (device) : pair + 1,
                                         juce::dontSendNotification);
            monitorLevel.setEnabled (device.isNotEmpty() || pair > 0);
        }

        const bool manual = settings.getLatencyAuto() == false;
        manualEditor.setVisible (manual);
        manualUnit.setVisible (manual);
        manualEditor.setText (juce::String (settings.getManualLatencyMs(), 1), juce::dontSendNotification);

        measuredLabel.setText (settings.getMeasuredLatencyMs() > 0.0
                                   ? juce::String (settings.getMeasuredLatencyMs(), 1) + " ms measured"
                                   : juce::String ("not measured yet: run the setup check"),
                               juce::dontSendNotification);
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (16, 12);

        // The device selector sizes itself to its content (its height depends on the font), so everything below
        // it follows its real bottom edge; a fixed height made the status text overlap the buffer size row.
        selector.setBounds (b.getX(), b.getY(), b.getWidth(), 330);
        b.removeFromTop (selector.getHeight() + 8);
        statusLabel.setBounds (b.removeFromTop (34));

        if (channelsWarning.isVisible())
            channelsWarning.setBounds (b.removeFromTop (34));

        b.removeFromTop (10);

        auto row = b.removeFromTop (28);
        mainOutLabel.setBounds (row.removeFromLeft (150));
        mainOutBox.setBounds (row.removeFromLeft (160));
        mainOutNote.setBounds (b.removeFromTop (34).withTrimmedLeft (150));
        b.removeFromTop (8);

        row = b.removeFromTop (28);
        latencyLabel.setBounds (row.removeFromLeft (150));
        latencyModeBox.setBounds (row.removeFromLeft (100));
        row.removeFromLeft (10);

        if (manualEditor.isVisible())
        {
            manualEditor.setBounds (row.removeFromLeft (70));
            manualUnit.setBounds (row.removeFromLeft (30));
        }

        measuredLabel.setBounds (row.removeFromLeft (230));
        runCheckButton.setBounds (row.removeFromRight (120));
        b.removeFromTop (8);

        monitorToggle.setBounds (b.removeFromTop (26).withTrimmedLeft (146));
        monitorNote.setBounds (b.removeFromTop (46).withTrimmedLeft (150));
        b.removeFromTop (8);

        row = b.removeFromTop (28);
        monitorOutLabel.setBounds (row.removeFromLeft (150));
        monitorOutBox.setBounds (row.removeFromLeft (220));
        row.removeFromLeft (10);
        monitorLevel.setBounds (row);
        monitorOutNote.setBounds (b.removeFromTop (46).withTrimmedLeft (150));
    }

private:
    static void styleNote (juce::Label& l)
    {
        l.setFont (juce::FontOptions (11.0f));
        l.setColour (juce::Label::textColourId, colours::mutedText);
        l.setJustificationType (juce::Justification::topLeft);
    }

    void monitorChosen()
    {
        const int id = monitorOutBox.getSelectedId();

        if (id > 0 && callbacks.setMonitor != nullptr)   // (this refreshes the page)
            callbacks.setMonitor (id >= firstMonitorDeviceId ? monitorDevices[id - firstMonitorDeviceId] : juce::String(),
                                  id >= firstMonitorDeviceId ? 0 : id - 1);
    }

    void commitManual()
    {
        settings.setManualLatencyMs (manualEditor.getText().getDoubleValue());
        settings.save();
        manualEditor.setText (juce::String (settings.getManualLatencyMs(), 1), juce::dontSendNotification);

        if (callbacks.latencyChanged != nullptr)
            callbacks.latencyChanged();
    }

    AudioEngine& engine;
    AppSettings& settings;
    Model model;
    Callbacks callbacks;

    juce::AudioDeviceSelectorComponent selector;
    juce::Label statusLabel, channelsWarning, mainOutLabel, mainOutNote, latencyLabel, manualUnit, measuredLabel, monitorNote;
    juce::ToggleButton monitorToggle;
    juce::ComboBox mainOutBox, latencyModeBox, monitorOutBox;
    juce::Label monitorOutLabel, monitorOutNote;
    juce::Slider monitorLevel;
    static constexpr int firstMonitorDeviceId = 1000;
    juce::StringArray monitorDevices;      // the items from firstMonitorDeviceId on
    juce::TextEditor manualEditor;
    juce::TextButton runCheckButton { "Run setup check" };
};

// -------------------------------------------------------------------- Project
class SettingsComponent::ProjectPage : public juce::Component
{
public:
    explicit ProjectPage (Callbacks cb)
        : callbacks (std::move (cb)),
          tempoEditor (Tempo(), [this] (double bpm, int numerator, int denominator)
                       {
                           if (callbacks.setTempo != nullptr)
                               callbacks.setTempo (bpm, numerator, denominator);
                       })
    {
        nameLabel.setText ("Name", juce::dontSendNotification);
        nameEditor.setInputRestrictions (100);
        nameEditor.onReturnKey = [this] { rename(); };
        renameButton.onClick = [this] { rename(); };

        modelLabel.setText ("Mixer model", juce::dontSendNotification);
        modelValue.setColour (juce::Label::textColourId, colours::mutedText);

        locationLabel.setText ("Location", juce::dontSendNotification);
        locationValue.setColour (juce::Label::textColourId, colours::mutedText);
        showFolderButton.onClick = [this] { if (callbacks.showProjectFolder != nullptr) callbacks.showProjectFolder(); };

        styleNote (renameNote);
        renameNote.setText ("Renaming renames the project folder. The project is saved first and then reopened, so the undo "
                            "history starts again. The recordings stay in it.", juce::dontSendNotification);

        resultLabel.setFont (juce::FontOptions (12.0f));
        resultLabel.setJustificationType (juce::Justification::topLeft);

        tempoLabel.setText ("Tempo", juce::dontSendNotification);
        styleNote (tempoNote);
        tempoNote.setText ("The clips and markers stay where they are; the bar ruler, the grid and the pre-roll follow the tempo.",
                           juce::dontSendNotification);

        styleNote (infoLabel);
        infoLabel.setFont (juce::FontOptions (13.0f));
        infoLabel.setColour (juce::Label::textColourId, colours::text);

        for (auto* c : { (juce::Component*) &nameLabel, (juce::Component*) &nameEditor, (juce::Component*) &renameButton,
                         (juce::Component*) &renameNote, (juce::Component*) &resultLabel,
                         (juce::Component*) &modelLabel, (juce::Component*) &modelValue,
                         (juce::Component*) &locationLabel, (juce::Component*) &locationValue, (juce::Component*) &showFolderButton,
                         (juce::Component*) &tempoLabel, (juce::Component*) &tempoEditor, (juce::Component*) &tempoNote,
                         (juce::Component*) &infoLabel })
            addAndMakeVisible (c);

        reload();
        setSize (640, 600);
    }

    /** Reads the project again (name, location, tempo, counts). */
    void reload()
    {
        if (callbacks.getProjectInfo == nullptr)
            return;

        const auto info = callbacks.getProjectInfo();

        nameEditor.setText (info.folder.getFileName(), juce::dontSendNotification);
        locationValue.setText (info.folder.getParentDirectory().getFullPathName(), juce::dontSendNotification);

        const auto& profile = DeviceProfile::get (info.model);
        modelValue.setText (juce::String ("TASCAM ") + profile.name + "  (" + juce::String (profile.numTracks - 1)
                              + " tracks and Main; fixed when the project was created)", juce::dontSendNotification);

        tempoEditor.setCurrent (info.tempo);

        juce::String text;
        text << "Sample rate:  " << (info.sampleRate > 0.0 ? juce::String (info.sampleRate / 1000.0, 1) + " kHz (the rate the audio was recorded at)"
                                                          : juce::String ("not set yet (the first recording sets it)"))
             << "\nTakes:  " << info.summary.takes << "     Clips:  " << info.summary.clips
             << "\nAudio files:  " << info.summary.audioFiles << "  ("
             << juce::File::descriptionOfSizeInBytes (info.summary.audioBytes) << ")";
        infoLabel.setText (text, juce::dontSendNotification);

        resized();
    }

    void visibilityChanged() override
    {
        if (isVisible())
            reload();   // e.g. the tempo was changed in the footer meanwhile
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (20, 20);

        auto row = b.removeFromTop (28);
        nameLabel.setBounds (row.removeFromLeft (110));
        nameEditor.setBounds (row.removeFromLeft (300));
        row.removeFromLeft (8);
        renameButton.setBounds (row.removeFromLeft (90));

        renameNote.setBounds (b.removeFromTop (34).withTrimmedLeft (110));
        resultLabel.setBounds (b.removeFromTop (34).withTrimmedLeft (110));
        b.removeFromTop (4);

        row = b.removeFromTop (28);
        modelLabel.setBounds (row.removeFromLeft (110));
        modelValue.setBounds (row);
        b.removeFromTop (6);

        row = b.removeFromTop (28);
        locationLabel.setBounds (row.removeFromLeft (110));
        showFolderButton.setBounds (row.removeFromRight (110));
        row.removeFromRight (8);
        locationValue.setBounds (row);
        b.removeFromTop (20);

        tempoLabel.setBounds (b.removeFromTop (28).removeFromLeft (110));

        tempoEditor.setBounds (b.getX() + 110 - 14, b.getY() - 6, 270, 96);   // the editor has its own margin

        b.removeFromTop (92);
        tempoNote.setBounds (b.removeFromTop (34).withTrimmedLeft (110));
        b.removeFromTop (16);
        infoLabel.setBounds (b.removeFromTop (70).withTrimmedLeft (110));
    }

private:
    static void styleNote (juce::Label& l)
    {
        l.setFont (juce::FontOptions (11.0f));
        l.setColour (juce::Label::textColourId, colours::mutedText);
        l.setJustificationType (juce::Justification::topLeft);
    }

    void rename()
    {
        if (callbacks.renameProject == nullptr)
            return;

        const auto error = callbacks.renameProject (nameEditor.getText());

        if (error.isEmpty())
        {
            resultLabel.setColour (juce::Label::textColourId, colours::mutedText);
            resultLabel.setText ("Done.", juce::dontSendNotification);
        }
        else
        {
            resultLabel.setColour (juce::Label::textColourId, juce::Colours::orangered);
            resultLabel.setText (error, juce::dontSendNotification);
        }

        reload();
    }

    Callbacks callbacks;
    juce::Label nameLabel, renameNote, resultLabel, modelLabel, modelValue, locationLabel, locationValue, tempoLabel, tempoNote, infoLabel;
    juce::TextEditor nameEditor;
    juce::TextButton renameButton { "Rename" }, showFolderButton { "Show folder" };
    TempoEditor tempoEditor;
};

// ------------------------------------------------------------------ Interface
class SettingsComponent::InterfacePage : public juce::Component
{
public:
    InterfacePage (AppSettings& s, Model model, bool mainShown, Callbacks cb) : callbacks (std::move (cb))
    {
        metersToggle.setToggleState (s.getShowMeters(), juce::dontSendNotification);
        clipToggle.setToggleState (s.getShowClipIndicators(), juce::dontSendNotification);

        auto meterChanged = [this]
        {
            if (callbacks.setMeterOptions != nullptr)
                callbacks.setMeterOptions (metersToggle.getToggleState(), clipToggle.getToggleState());
        };
        metersToggle.onClick = meterChanged;
        clipToggle.onClick = meterChanged;
        addAndMakeVisible (metersToggle);
        addAndMakeVisible (clipToggle);

        showMainToggle.setToggleState (mainShown, juce::dontSendNotification);
        showMainToggle.onClick = [this]
        {
            if (callbacks.setShowMainTrack == nullptr)
                return;

            const bool nowShown = callbacks.setShowMainTrack (showMainToggle.getToggleState());
            showMainToggle.setToggleState (nowShown, juce::dontSendNotification);   // it refuses while recording
        };
        addAndMakeVisible (showMainToggle);

        note.setText ("The Main track records the mixer's main mix (USB " + DeviceProfile::get (model).getMainLabel()
                      + "). A hidden Main track is not recorded and not played.",
                      juce::dontSendNotification);
        note.setFont (juce::FontOptions (11.0f));
        note.setColour (juce::Label::textColourId, colours::mutedText);
        note.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (note);

        setSize (640, 600);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (20, 20);
        showMainToggle.setBounds (b.removeFromTop (28));
        note.setBounds (b.removeFromTop (40).withTrimmedLeft (4));
        b.removeFromTop (12);
        metersToggle.setBounds (b.removeFromTop (28));
        clipToggle.setBounds (b.removeFromTop (28));
    }

private:
    Callbacks callbacks;
    juce::ToggleButton showMainToggle { "Show Main track" };
    juce::ToggleButton metersToggle { "Show level meters in track headers" };
    juce::ToggleButton clipToggle { "Show clip indicators on meters" };
    juce::Label note;
};

// ------------------------------------------------------------------ Recording
namespace
{
class RecordingPage : public juce::Component
{
public:
    explicit RecordingPage (AppSettings& s) : settings (s)
    {
        preRollLabel.setText ("Pre-roll for punch in/out", juce::dontSendNotification);
        addAndMakeVisible (preRollLabel);

        for (int i = 0; i < numChoices; ++i)
            preRollBox.addItem (i == 0 ? juce::String ("None") : juce::String (choices[i]) + (choices[i] == 1 ? " bar" : " bars"), i + 1);

        int selected = 2;   // 2 bars
        for (int i = 0; i < numChoices; ++i)
            if (choices[i] == settings.getPreRollBars())
                selected = i;

        preRollBox.setSelectedId (selected + 1, juce::dontSendNotification);
        preRollBox.onChange = [this]
        {
            settings.setPreRollBars (choices[juce::jlimit (0, numChoices - 1, preRollBox.getSelectedId() - 1)]);
            settings.save();
        };
        addAndMakeVisible (preRollBox);

        note.setText ("With punch in/out on, Record plays in from this long before the punch-in (in bars of the project tempo). "
                      "You can also start from any point before the punch-in. At the punch-out, recording stops and the "
                      "playhead returns to the pre-roll position, ready for the next go.", juce::dontSendNotification);
        note.setFont (juce::FontOptions (11.0f));
        note.setColour (juce::Label::textColourId, colours::mutedText);
        note.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (note);

        setSize (640, 600);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (20, 20);
        auto row = b.removeFromTop (28);
        preRollLabel.setBounds (row.removeFromLeft (180));
        preRollBox.setBounds (row.removeFromLeft (140));
        note.setBounds (b.removeFromTop (60).withTrimmedLeft (180));
    }

private:
    static constexpr int numChoices = 5;
    static constexpr int choices[numChoices] = { 0, 1, 2, 4, 8 };

    AppSettings& settings;
    juce::Label preRollLabel, note;
    juce::ComboBox preRollBox;
};
} // namespace

// ------------------------------------------------------------ SettingsComponent
SettingsComponent::SettingsComponent (AudioEngine& e, AppSettings& s, Model model, bool mainTrackShown, Callbacks cb)
    : engine (e)
{
    auto* device = new DevicePage (e, s, model, cb);
    devicePage = device;

    tabs.addTab ("Device & audio", colours::panel, device, true);
    projectPage = new ProjectPage (cb);
    tabs.addTab ("Project", colours::panel, projectPage, true);
    tabs.addTab ("Recording", colours::panel, new RecordingPage (s), true);
    tabs.addTab ("Interface", colours::panel, new InterfacePage (s, model, mainTrackShown, std::move (cb)), true);
    addAndMakeVisible (tabs);

    engine.getDeviceManager().addChangeListener (this);
    engine.getMonitorOutput().addChangeListener (this);
    setSize (640, 830);
}

SettingsComponent::~SettingsComponent()
{
    engine.getDeviceManager().removeChangeListener (this);
    engine.getMonitorOutput().removeChangeListener (this);
}

void SettingsComponent::refresh()
{
    if (devicePage != nullptr)
        devicePage->refresh();
}

void SettingsComponent::refreshProject()
{
    if (projectPage != nullptr)
        projectPage->reload();
}

void SettingsComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();   // the device, sample rate or buffer size changed
}

void SettingsComponent::resized()
{
    tabs.setBounds (getLocalBounds());
}
} // namespace ts9
