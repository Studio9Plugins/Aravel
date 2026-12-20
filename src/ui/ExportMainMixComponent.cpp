#include "ui/ExportMainMixComponent.h"
#include "engine/AppPaths.h"
#include "engine/Mp3Encoder.h"
#include "project/NamedFiles.h"
#include "ui/Colours.h"
#include <cmath>

namespace ts9
{
namespace
{
const juce::Colour okGreen { 0xff4caf7d };
const juce::Colour problemRed { 0xffe5646a };

/** 3:29.5 (minutes, seconds, tenths), or 1:03:29 from one hour. */
juce::String clockText (double seconds)
{
    seconds = juce::jmax (0.0, seconds);
    const int whole = (int) std::floor (seconds);
    const int hours = whole / 3600, minutes = (whole / 60) % 60, secs = whole % 60;
    const int tenths = juce::jlimit (0, 9, (int) ((seconds - (double) whole) * 10.0));

    return hours > 0 ? juce::String::formatted ("%d:%02d:%02d", hours, minutes, secs)
                     : juce::String::formatted ("%d:%02d.%d", minutes, secs, tenths);
}

juce::String rateText (double rate)
{
    const auto khz = rate / 1000.0;
    return juce::String (khz, std::abs (khz - std::round (khz)) < 0.001 ? 0 : 1) + " kHz";
}

void styleLabel (juce::Label& label, juce::Colour colour = colours::text, float size = 13.0f)
{
    label.setFont (juce::FontOptions (size));
    label.setColour (juce::Label::textColourId, colour);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setMinimumHorizontalScale (1.0f);
}
} // namespace

ExportMainMixComponent::ExportMainMixComponent (Setup setupToUse, AppSettings& appSettings)
    : setup (std::move (setupToUse)), settings (appSettings)
{
    const double projectRate = juce::jmax (1.0, setup.source.sampleRate);
    const double startSeconds = (double) setup.range.start / projectRate;
    const double endSeconds = (double) setup.range.end / projectRate;

    // ---- what the song holds
    infoTrack.setText ("Track:  " + setup.trackLabel + ", stereo  -  " + juce::String (setup.check.numClips)
                         + (setup.check.numClips == 1 ? " clip" : " clips") + " on the main lane, "
                         + juce::String (setup.check.numTakes) + (setup.check.numTakes == 1 ? " take" : " takes"),
                       juce::dontSendNotification);

    infoRange.setText ("Range:  " + clockText (startSeconds) + "  to  " + clockText (endSeconds)
                         + "   (length " + clockText (endSeconds - startSeconds) + ")",
                       juce::dontSendNotification);

    const auto strip = mixdown::describeStrip (setup.source.strip);
    infoStrip.setText ("Channel Strip:  " + strip.summary, juce::dontSendNotification);

    styleLabel (infoTrack);
    styleLabel (infoRange);
    styleLabel (infoStrip, strip.enabled ? okGreen : colours::accent);

    juce::StringArray warnings = setup.check.warnings;

    if (! setup.range.hasEndFlag)
    {
        warnings.add ("No song END flag is set: the export ends where the last clip on Main ends (" + clockText (endSeconds) + ").");
        warnings.add ("To mark the end, close this window, place the END flag on the ruler (Set End) and export again. "
                      "Or press Export to go on with the range above.");
    }

    juce::String warningText;

    for (const auto& w : warnings)
    {
        warningText << (warningText.isEmpty() ? "" : "\n") << juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 ")) << w;
        warningLines += 1 + w.length() / 80;
    }

    infoWarnings.setText (warningText, juce::dontSendNotification);
    styleLabel (infoWarnings, colours::accent, 12.0f);
    infoWarnings.setJustificationType (juce::Justification::topLeft);

    // ---- options
    folderLabel.setText ("Folder", juce::dontSendNotification);
    nameLabel.setText ("File name", juce::dontSendNotification);
    formatLabel.setText ("Format", juce::dontSendNotification);
    mp3ModeLabel.setText ("Mode", juce::dontSendNotification);
    mp3ValueLabel.setText ("Bitrate", juce::dontSendNotification);
    mp3StereoLabel.setText ("Stereo", juce::dontSendNotification);
    flacLevelLabel.setText ("Compression", juce::dontSendNotification);
    oggQualityLabel.setText ("Quality", juce::dontSendNotification);
    rateLabel.setText ("Sample rate", juce::dontSendNotification);
    bitsLabel.setText ("Bit depth", juce::dontSendNotification);
    modeLabel.setText ("Render", juce::dontSendNotification);
    extensionLabel.setText (".wav", juce::dontSendNotification);

    for (auto* l : { &folderLabel, &nameLabel, &formatLabel, &rateLabel, &bitsLabel, &modeLabel,
                     &mp3ModeLabel, &mp3ValueLabel, &mp3StereoLabel, &flacLevelLabel, &oggQualityLabel })
        styleLabel (*l, colours::mutedText);

    styleLabel (extensionLabel, colours::mutedText);

    const auto savedFolder = settings.getExportFolder();
    const juce::File folder = savedFolder.isNotEmpty() && juce::File (savedFolder).isDirectory() ? juce::File (savedFolder)
                                                                                                 : apppaths::getExportFolder();
    folderEditor.setText (folder.getFullPathName(), false);

    auto defaultName = namedfiles::cleanName (setup.songName + " - Main Mix", ".wav");

    if (defaultName.isEmpty())
        defaultName = "Main Mix";

    nameEditor.setText (defaultName, false);
    nameEditor.setInputRestrictions (120);

    chooseButton.onClick = [this] { chooseFolder(); };

    // ---- the format tabs: WAV and MP3 work, FLAC and Ogg Vorbis are shown but disabled until they are written
    for (int i = 0; i < mixdown::numFormats; ++i)
    {
        const auto format = (mixdown::Format) i;
        auto& button = formatButtons[i];
        button.setButtonText (mixdown::formatName (format));
        button.setClickingTogglesState (true);
        button.setRadioGroupId (4711);
        button.setColour (juce::TextButton::buttonColourId, colours::headerBg);
        button.setColour (juce::TextButton::buttonOnColourId, colours::headerSelected);
        button.setColour (juce::TextButton::textColourOffId, colours::mutedText);
        button.setColour (juce::TextButton::textColourOnId, colours::text);
        button.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < mixdown::numFormats - 1 ? juce::Button::ConnectedOnRight : 0));

        if (mixdown::isFormatAvailable (format))
        {
            button.onClick = [this, format] { if (formatButtons[(int) format].getToggleState()) formatChosen (format); };
        }
        else
        {
            button.setEnabled (false);
            button.setTooltip (juce::String (mixdown::formatName (format)) + " export comes in the next version.");
        }
    }

    rateBox.addItem ("44.1 kHz", 1);
    rateBox.addItem ("48 kHz", 2);

    bitsBox.addItem ("16-bit", 1);
    bitsBox.addItem ("24-bit", 2);

    ditherToggle.setTooltip ("Adds a tiny amount of noise before rounding to 16 bits, which keeps quiet passages and fade-outs "
                             "free of rounding distortion. Leave it on unless the file is processed further.");

    mp3ModeBox.addItem ("CBR (constant bitrate)", 1);
    mp3ModeBox.addItem ("VBR (variable bitrate)", 2);
    mp3ModeBox.setTooltip ("CBR: every second of the song gets the same number of bits, the file size is known in advance. "
                           "VBR: the encoder spends more bits where the music needs them, so the same quality needs a smaller file.");
    mp3StereoBox.addItem ("Joint stereo", 1);
    mp3StereoBox.addItem ("Stereo", 2);
    mp3StereoBox.setTooltip ("Joint stereo shares what the two channels have in common and is the usual choice. "
                             "Stereo codes both channels separately.");

    for (int level = mixdown::minFlacLevel; level <= mixdown::maxFlacLevel; ++level)
        flacLevelBox.addItem (juce::String (level) + (level == mixdown::minFlacLevel ? " (fastest, largest file)"
                                                       : level == mixdown::defaultFlacLevel ? " (default)"
                                                       : level == mixdown::maxFlacLevel ? " (slowest, smallest file)" : ""), level);

    flacLevelBox.setTooltip ("FLAC is lossless: every level gives exactly the same audio. A higher level only takes longer to "
                             "encode and makes the file a little smaller.");

    for (int quality = 0; quality <= mixdown::maxOggQuality; ++quality)
        oggQualityBox.addItem ("Quality " + juce::String (quality) + "  -  about " + juce::String (mixdown::oggTypicalKbps (quality)) + " kbps"
                                   + (quality == 0 ? " (smallest)" : quality == mixdown::maxOggQuality ? " (best)" : ""), quality + 1);

    oggQualityBox.setTooltip ("Ogg Vorbis uses a variable bitrate: the encoder spends more bits where the music needs them. "
                              "The kbps shown is the typical average.");

    modeBox.addItem ("Offline (as fast as possible)", 1);
    modeBox.addItem ("Real time (at normal speed)", 2);
    modeBox.setSelectedId (settings.getExportRealtime() ? 2 : 1, juce::dontSendNotification);

    for (auto* box : { &rateBox, &bitsBox, &modeBox, &mp3ValueBox, &mp3StereoBox, &flacLevelBox, &oggQualityBox })
        box->onChange = [this] { optionsChanged(); };

    mp3ModeBox.onChange = [this]
    {
        // CBR and VBR have their own list in the same box; each remembers its last choice
        const bool vbr = mp3ModeBox.getSelectedId() == 2;
        const bool wasVbr = mp3ValueLabel.getText() == "Quality";   // what the list held until now

        if (wasVbr && mp3ValueBox.getSelectedId() > 0)
            settings.setExportMp3VbrQuality (mp3ValueBox.getSelectedId() - 1);
        else if (! wasVbr)
            settings.setExportMp3Bitrate (mp3ValueBox.getSelectedId());

        fillMp3ValueBox (vbr, vbr ? settings.getExportMp3VbrQuality() : settings.getExportMp3Bitrate());
        optionsChanged();
    };

    ditherToggle.onClick = [this] { optionsChanged(); };

    styleLabel (modeNote, colours::mutedText, 12.0f);
    modeNote.setJustificationType (juce::Justification::topLeft);
    styleLabel (summaryLabel, colours::text, 12.0f);
    styleLabel (problemLabel, problemRed, 12.0f);
    problemLabel.setJustificationType (juce::Justification::topLeft);

    exportButton.onClick = [this] { startExport(); };
    cancelButton.onClick = [this]
    {
        if (page == Page::running && launchPending)   // still in the short lead-in before the render starts
        {
            launchPending = false;
            endPlayback();
            showPage (Page::options);
            showProblem ("The export was cancelled. Nothing was written.");
        }
        else if (page == Page::running)
        {
            if (job != nullptr)
                job->cancel();

            cancelling = true;
            cancelButton.setEnabled (false);
            runningLabel.setText ("Cancelling...", juce::dontSendNotification);
        }
        else if (setup.onClose != nullptr)
        {
            setup.onClose();
        }
    };

    styleLabel (runningLabel, colours::text, 14.0f);
    styleLabel (resultLabel, colours::text, 13.0f);
    resultLabel.setJustificationType (juce::Justification::topLeft);

    showButton.onClick = [this] { lastFile.revealToUser(); };
    closeButton.onClick = [this] { if (setup.onClose != nullptr) setup.onClose(); };

    for (auto* c : std::initializer_list<juce::Component*> {
             &infoTrack, &infoRange, &infoStrip, &infoWarnings,
             &folderLabel, &nameLabel, &formatLabel, &rateLabel, &bitsLabel, &modeLabel, &extensionLabel,
             &mp3ModeLabel, &mp3ValueLabel, &mp3StereoLabel,
             &folderEditor, &nameEditor, &chooseButton, &rateBox, &bitsBox, &modeBox, &ditherToggle,
             &mp3ModeBox, &mp3ValueBox, &mp3StereoBox, &flacLevelLabel, &flacLevelBox, &oggQualityLabel, &oggQualityBox,
             &formatButtons[0], &formatButtons[1], &formatButtons[2], &formatButtons[3],
             &modeNote, &summaryLabel, &problemLabel, &exportButton, &cancelButton,
             &progressBar, &runningLabel, &resultLabel, &showButton, &closeButton })
        addAndMakeVisible (c);

    // The tab that was used last (WAV when that format is not available), and its settings
    currentFormat = (mixdown::Format) settings.getExportFormat();

    if (! mixdown::isFormatAvailable (currentFormat))
        currentFormat = mixdown::Format::wav;

    formatButtons[(int) currentFormat].setToggleState (true, juce::dontSendNotification);
    loadFormatValues (currentFormat);

    const int warningHeight = warningLines > 0 ? warningLines * 16 + 6 : 0;
    setSize (640, 32 + 64 + warningHeight + 10 + 410 + 38);   // room for the MP3 tab, the tallest

    optionsChanged();
    showPage (Page::options);
}

ExportMainMixComponent::~ExportMainMixComponent()
{
    stopTimer();
    launchPending = false;
    job.reset();   // cancels the render and waits for its thread
    endPlayback();
}

void ExportMainMixComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
}

void ExportMainMixComponent::resized()
{
    auto area = getLocalBounds().reduced (20, 16);

    infoTrack.setBounds (area.removeFromTop (20));
    infoRange.setBounds (area.removeFromTop (20));
    infoStrip.setBounds (area.removeFromTop (20));
    area.removeFromTop (4);

    if (warningLines > 0)
        infoWarnings.setBounds (area.removeFromTop (warningLines * 16 + 6));
    else
        infoWarnings.setBounds ({});

    area.removeFromTop (10);

    auto buttons = area.removeFromBottom (30);
    area.removeFromBottom (8);

    // Buttons: Export + Cancel (options), Cancel (running), Show in folder + Close (done).
    auto right = buttons.removeFromRight (100);
    cancelButton.setBounds (right);
    closeButton.setBounds (right);
    exportButton.setBounds (buttons.removeFromRight (110).withTrimmedRight (0));
    buttons.removeFromRight (8);
    showButton.setBounds (buttons.removeFromRight (130));

    // The options page
    constexpr int labelWidth = 110, rowHeight = 26, gap = 8;
    auto options = area;

    auto nextRow = [&options, gap] (int height)   // gap is a constexpr local: MSVC needs it captured
    {
        auto r = options.removeFromTop (height);
        options.removeFromTop (gap);
        return r;
    };

    {
        auto row = nextRow (rowHeight);
        folderLabel.setBounds (row.removeFromLeft (labelWidth));
        chooseButton.setBounds (row.removeFromRight (90));
        row.removeFromRight (6);
        folderEditor.setBounds (row);
    }
    {
        auto row = nextRow (rowHeight);
        nameLabel.setBounds (row.removeFromLeft (labelWidth));
        extensionLabel.setBounds (row.removeFromRight (40));
        nameEditor.setBounds (row);
    }
    {
        auto row = nextRow (rowHeight);
        formatLabel.setBounds (row.removeFromLeft (labelWidth));

        for (auto& button : formatButtons)
            button.setBounds (row.removeFromLeft (108));
    }
    {
        auto row = nextRow (rowHeight);
        rateLabel.setBounds (row.removeFromLeft (labelWidth));
        rateBox.setBounds (row.removeFromLeft (150));
    }

    if (currentFormat == mixdown::Format::mp3)
    {
        {
            auto row = nextRow (rowHeight);
            mp3ModeLabel.setBounds (row.removeFromLeft (labelWidth));
            mp3ModeBox.setBounds (row.removeFromLeft (220));
        }
        {
            auto row = nextRow (rowHeight);
            mp3ValueLabel.setBounds (row.removeFromLeft (labelWidth));
            mp3ValueBox.setBounds (row.removeFromLeft (260));
        }
        {
            auto row = nextRow (rowHeight);
            mp3StereoLabel.setBounds (row.removeFromLeft (labelWidth));
            mp3StereoBox.setBounds (row.removeFromLeft (150));
        }
    }
    else if (currentFormat == mixdown::Format::oggVorbis)
    {
        auto row = nextRow (rowHeight);
        oggQualityLabel.setBounds (row.removeFromLeft (labelWidth));
        oggQualityBox.setBounds (row.removeFromLeft (260));
    }
    else   // WAV and FLAC: bit depth and dither; FLAC also has the compression level
    {
        {
            auto row = nextRow (rowHeight);
            bitsLabel.setBounds (row.removeFromLeft (labelWidth));
            bitsBox.setBounds (row.removeFromLeft (150));
            row.removeFromLeft (14);
            ditherToggle.setBounds (row.removeFromLeft (170));
        }

        if (currentFormat == mixdown::Format::flac)
        {
            auto row = nextRow (rowHeight);
            flacLevelLabel.setBounds (row.removeFromLeft (labelWidth));
            flacLevelBox.setBounds (row.removeFromLeft (260));
        }
    }

    {
        auto row = nextRow (rowHeight);
        modeLabel.setBounds (row.removeFromLeft (labelWidth));
        modeBox.setBounds (row.removeFromLeft (260));
    }

    modeNote.setBounds (options.removeFromTop (48).withTrimmedLeft (labelWidth));
    summaryLabel.setBounds (options.removeFromTop (24));
    problemLabel.setBounds (options.removeFromTop (48));

    // The running and the done page share the same area.
    progressBar.setBounds (area.withHeight (24).withTrimmedTop (0));
    runningLabel.setBounds (area.withTrimmedTop (36).withHeight (28));
    resultLabel.setBounds (area);
}

void ExportMainMixComponent::showPage (Page newPage)
{
    page = newPage;

    const bool onOptions = page == Page::options, onRunning = page == Page::running, onDone = page == Page::done;

    for (auto* c : std::initializer_list<juce::Component*> {
             &folderLabel, &nameLabel, &formatLabel, &rateLabel, &modeLabel, &extensionLabel,
             &folderEditor, &nameEditor, &chooseButton, &rateBox, &modeBox,
             &formatButtons[0], &formatButtons[1], &formatButtons[2], &formatButtons[3],
             &modeNote, &summaryLabel, &problemLabel, &exportButton })
        c->setVisible (onOptions);

    updateFormatWidgets();

    progressBar.setVisible (onRunning);
    runningLabel.setVisible (onRunning);
    resultLabel.setVisible (onDone);
    showButton.setVisible (onDone);
    closeButton.setVisible (onDone);
    cancelButton.setVisible (! onDone);
    cancelButton.setButtonText (onOptions ? "Cancel" : "Stop");
    cancelButton.setEnabled (true);
}

// ----------------------------------------------------------------------------------------------- options
int ExportMainMixComponent::selectedSampleRate() const   { return rateBox.getSelectedId() == 1 ? 44100 : 48000; }
int ExportMainMixComponent::selectedBitDepth() const     { return bitsBox.getSelectedId() == 1 ? 16 : 24; }
bool ExportMainMixComponent::realtimeSelected() const    { return modeBox.getSelectedId() == 2; }

int ExportMainMixComponent::defaultSampleRate() const
{
    return std::abs (setup.source.sampleRate - 44100.0) < 1.0 ? 44100 : 48000;   // the song's own rate when it is one of the two
}

mixdown::Mp3Options ExportMainMixComponent::selectedMp3() const
{
    mixdown::Mp3Options mp3;
    mp3.vbr = mp3ModeBox.getSelectedId() == 2;
    mp3.jointStereo = mp3StereoBox.getSelectedId() != 2;

    if (mp3.vbr)
        mp3.vbrQuality = juce::jlimit (0, 9, mp3ValueBox.getSelectedId() - 1);   // the item ids are quality + 1
    else if (Mp3Encoder::isValidBitrate (mp3ValueBox.getSelectedId()))
        mp3.bitrateKbps = mp3ValueBox.getSelectedId();                           // the item ids are the kbps

    return mp3;
}

mixdown::Options ExportMainMixComponent::currentOptions() const
{
    mixdown::Options options;
    options.format = currentFormat;
    options.outputRate = (double) selectedSampleRate();
    options.bitDepth = selectedBitDepth();
    options.dither = ditherToggle.getToggleState();
    options.mp3 = selectedMp3();
    options.flac.bitDepth = selectedBitDepth();
    options.flac.dither = ditherToggle.getToggleState();
    options.flac.compressionLevel = juce::jlimit (mixdown::minFlacLevel, mixdown::maxFlacLevel, flacLevelBox.getSelectedId());
    options.ogg.quality = juce::jlimit (0, mixdown::maxOggQuality, oggQualityBox.getSelectedId() - 1);
    return options;
}

juce::int64 ExportMainMixComponent::estimatedBytes() const
{
    const double seconds = (double) (setup.range.end - setup.range.start) / juce::jmax (1.0, setup.source.sampleRate);
    return mixdown::estimateFileBytes (currentOptions(), seconds);
}

// ----------------------------------------------------------------------------------------------- format tabs
void ExportMainMixComponent::fillMp3ValueBox (bool vbr, int selectedValue)
{
    mp3ValueBox.clear (juce::dontSendNotification);
    mp3ValueLabel.setText (vbr ? "Quality" : "Bitrate", juce::dontSendNotification);

    if (vbr)
    {
        for (int q = 0; q <= 9; ++q)
            mp3ValueBox.addItem ("V" + juce::String (q) + (q == 0 ? " (best)" : q == 9 ? " (smallest)" : "")
                                   + "  -  about " + juce::String (Mp3Encoder::typicalVbrKbps (q)) + " kbps", q + 1);

        mp3ValueBox.setSelectedId (juce::jlimit (0, 9, selectedValue) + 1, juce::dontSendNotification);
    }
    else
    {
        for (int kbps : Mp3Encoder::validBitrates())
            mp3ValueBox.addItem (juce::String (kbps) + " kbps" + (kbps == 320 ? " (highest)" : ""), kbps);

        mp3ValueBox.setSelectedId (Mp3Encoder::isValidBitrate (selectedValue) ? selectedValue : 320, juce::dontSendNotification);
    }
}

void ExportMainMixComponent::storeFormatValues (mixdown::Format format)
{
    if (format == mixdown::Format::mp3)
    {
        const auto mp3 = selectedMp3();
        settings.setExportMp3SampleRate (selectedSampleRate());
        settings.setExportMp3Vbr (mp3.vbr);

        if (mp3.vbr)
            settings.setExportMp3VbrQuality (mp3.vbrQuality);
        else
            settings.setExportMp3Bitrate (mp3.bitrateKbps);

        settings.setExportMp3JointStereo (mp3.jointStereo);
    }
    else if (format == mixdown::Format::flac)
    {
        settings.setExportFlacSampleRate (selectedSampleRate());
        settings.setExportFlacBitDepth (selectedBitDepth());
        settings.setExportFlacDither (ditherToggle.getToggleState());
        settings.setExportFlacLevel (juce::jlimit (mixdown::minFlacLevel, mixdown::maxFlacLevel, flacLevelBox.getSelectedId()));
    }
    else if (format == mixdown::Format::oggVorbis)
    {
        settings.setExportOggSampleRate (selectedSampleRate());
        settings.setExportOggQuality (juce::jlimit (0, mixdown::maxOggQuality, oggQualityBox.getSelectedId() - 1));
    }
    else if (format == mixdown::Format::wav)
    {
        settings.setExportSampleRate (selectedSampleRate());
        settings.setExportBitDepth (selectedBitDepth());
        settings.setExportDither (ditherToggle.getToggleState());
    }
}

void ExportMainMixComponent::loadFormatValues (mixdown::Format format)
{
    if (format == mixdown::Format::mp3)
    {
        int rate = settings.getExportMp3SampleRate();

        if (rate == 0)
            rate = defaultSampleRate();

        rateBox.setSelectedId (rate == 44100 ? 1 : 2, juce::dontSendNotification);

        const bool vbr = settings.getExportMp3Vbr();
        mp3ModeBox.setSelectedId (vbr ? 2 : 1, juce::dontSendNotification);
        fillMp3ValueBox (vbr, vbr ? settings.getExportMp3VbrQuality() : settings.getExportMp3Bitrate());
        mp3StereoBox.setSelectedId (settings.getExportMp3JointStereo() ? 1 : 2, juce::dontSendNotification);
    }
    else if (format == mixdown::Format::flac)
    {
        int rate = settings.getExportFlacSampleRate();

        if (rate == 0)
            rate = defaultSampleRate();

        rateBox.setSelectedId (rate == 44100 ? 1 : 2, juce::dontSendNotification);
        bitsBox.setSelectedId (settings.getExportFlacBitDepth() == 16 ? 1 : 2, juce::dontSendNotification);
        ditherToggle.setToggleState (settings.getExportFlacDither(), juce::dontSendNotification);
        flacLevelBox.setSelectedId (settings.getExportFlacLevel(), juce::dontSendNotification);
    }
    else if (format == mixdown::Format::oggVorbis)
    {
        int rate = settings.getExportOggSampleRate();

        if (rate == 0)
            rate = defaultSampleRate();

        rateBox.setSelectedId (rate == 44100 ? 1 : 2, juce::dontSendNotification);
        oggQualityBox.setSelectedId (settings.getExportOggQuality() + 1, juce::dontSendNotification);
    }
    else
    {
        int rate = settings.getExportSampleRate();

        if (rate == 0)
            rate = defaultSampleRate();

        rateBox.setSelectedId (rate == 44100 ? 1 : 2, juce::dontSendNotification);
        bitsBox.setSelectedId (settings.getExportBitDepth() == 16 ? 1 : 2, juce::dontSendNotification);
        ditherToggle.setToggleState (settings.getExportDither(), juce::dontSendNotification);
    }

    extensionLabel.setText (mixdown::fileExtension (format), juce::dontSendNotification);
    updateFormatWidgets();
}

void ExportMainMixComponent::updateFormatWidgets()
{
    const bool onOptions = page == Page::options;
    const bool mp3 = currentFormat == mixdown::Format::mp3;
    const bool flac = currentFormat == mixdown::Format::flac;
    const bool ogg = currentFormat == mixdown::Format::oggVorbis;

    for (auto* c : std::initializer_list<juce::Component*> { &bitsLabel, &bitsBox, &ditherToggle })
        c->setVisible (onOptions && ! mp3 && ! ogg);

    for (auto* c : std::initializer_list<juce::Component*> { &flacLevelLabel, &flacLevelBox })
        c->setVisible (onOptions && flac);

    for (auto* c : std::initializer_list<juce::Component*> { &oggQualityLabel, &oggQualityBox })
        c->setVisible (onOptions && ogg);

    for (auto* c : std::initializer_list<juce::Component*> { &mp3ModeLabel, &mp3ModeBox, &mp3ValueLabel, &mp3ValueBox,
                                                              &mp3StereoLabel, &mp3StereoBox })
        c->setVisible (onOptions && mp3);

    resized();
}

void ExportMainMixComponent::formatChosen (mixdown::Format format)
{
    if (format == currentFormat)
        return;

    storeFormatValues (currentFormat);   // each tab keeps its own settings
    currentFormat = format;
    settings.setExportFormat ((int) format);
    loadFormatValues (format);
    showProblem ({});
    optionsChanged();
}

void ExportMainMixComponent::optionsChanged()
{
    ditherToggle.setEnabled (selectedBitDepth() == 16);

    const double seconds = (double) (setup.range.end - setup.range.start) / juce::jmax (1.0, setup.source.sampleRate);

    modeNote.setText (realtimeSelected()
                        ? (setup.canPlayAudio
                               ? "Real time renders at normal speed (about " + clockText (seconds) + ") and plays Main through its USB output while it renders. "
                                 "All other tracks are muted during the export and restored afterwards. The file is the same as offline."
                               : "Real time renders at normal speed (about " + clockText (seconds) + "). Nothing is heard: Main has no USB output "
                                 "(choose one in Settings). The file is the same as offline.")
                        : "Offline renders as fast as the computer allows, straight from the audio files. It is silent.",
                      juce::dontSendNotification);

    const bool converts = std::abs (setup.source.sampleRate - (double) selectedSampleRate()) > 0.5;

    summaryLabel.setText ("About " + juce::File::descriptionOfSizeInBytes (estimatedBytes()) + ", "
                            + (currentFormat == mixdown::Format::mp3 && selectedMp3().vbr ? "varies with the music, "
                                : currentFormat == mixdown::Format::oggVorbis ? "varies with the music, "
                                : currentFormat == mixdown::Format::flac ? "depends on the music, " : "")
                            + (converts ? "converted from the song's " + rateText (setup.source.sampleRate) + " to " + rateText (selectedSampleRate())
                                        : "the song's own sample rate, no conversion"),
                          juce::dontSendNotification);
    problemLabel.setText ({}, juce::dontSendNotification);
}

void ExportMainMixComponent::chooseFolder()
{
    juce::File start (folderEditor.getText().trim());

    if (! start.isDirectory())
        start = apppaths::getExportFolder().getParentDirectory();

    chooser = std::make_unique<juce::FileChooser> ("Choose the folder to export to", start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<ExportMainMixComponent> (this)] (const juce::FileChooser& fc)
                          {
                              const auto chosen = fc.getResult();

                              if (safe != nullptr && chosen != juce::File())
                                  safe->folderEditor.setText (chosen.getFullPathName(), false);
                          });
}

void ExportMainMixComponent::showProblem (const juce::String& message)
{
    problemLabel.setText (message, juce::dontSendNotification);
}

// ----------------------------------------------------------------------------------------------- start
void ExportMainMixComponent::startExport()
{
    showProblem ({});

    const auto typedFolder = folderEditor.getText().trim();

    if (typedFolder.isEmpty() || ! juce::File::isAbsolutePath (typedFolder))
    {
        showProblem ("Enter the full path of the folder, or press Choose...");
        return;
    }

    const juce::File folder (typedFolder);

    if (folder.existsAsFile())
    {
        showProblem ("That path is a file, not a folder.");
        return;
    }

    const auto typedName = nameEditor.getText().trim();
    const juce::String extension = mixdown::fileExtension (currentFormat);
    const auto name = namedfiles::cleanName (typedName, extension);

    if (name.isEmpty())
    {
        showProblem ("Type a file name (the extension " + extension + " is added for you).");
        return;
    }

    if (name != typedName)   // illegal characters removed, or shortened: show what will be used and let the user look at it
    {
        nameEditor.setText (name, false);
        showProblem ("The file name was changed to be usable (illegal characters removed, at most 64 characters). "
                     "Check it, then press Export again.");
        return;
    }

    mixdown::Resampler probe (setup.source.sampleRate, (double) selectedSampleRate(), 2);

    if (! probe.isValid())
    {
        showProblem ("This song's sample rate (" + rateText (setup.source.sampleRate) + ") cannot be converted to "
                     + rateText (selectedSampleRate()) + ". Choose the song's own rate.");
        return;
    }

    // Room for the file?
    juce::File existing = folder;

    while (! existing.exists() && existing.getParentDirectory() != existing)
        existing = existing.getParentDirectory();

    const auto freeBytes = existing.getBytesFreeOnVolume();
    const auto needed = estimatedBytes() + 16 * 1024 * 1024;

    if (freeBytes > 0 && freeBytes < needed)
    {
        showProblem ("Not enough free disk space in that folder: the export needs about "
                     + juce::File::descriptionOfSizeInBytes (needed) + ", "
                     + juce::File::descriptionOfSizeInBytes (freeBytes) + " are free.");
        return;
    }

    const auto target = folder.getChildFile (name + extension);

    if (target.exists())
        confirmReplace (target);
    else
        beginRender (target);
}

void ExportMainMixComponent::confirmReplace (const juce::File& target)
{
    auto* window = new juce::AlertWindow ("Replace file?",
                                          "\"" + target.getFileName() + "\" already exists in this folder. Replace it with the new export?",
                                          juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Replace", 1);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ExportMainMixComponent> (this), target] (int result)
        {
            if (safe != nullptr && result == 1)
                safe->beginRender (target);
        }),
        true);
}

void ExportMainMixComponent::beginRender (const juce::File& target)
{
    if (job != nullptr)
        return;

    settings.setExportFolder (target.getParentDirectory().getFullPathName());
    storeFormatValues (currentFormat);
    settings.setExportFormat ((int) currentFormat);
    settings.setExportRealtime (realtimeSelected());
    settings.save();

    mixdown::Options options = currentOptions();
    options.file = target;
    options.start = setup.range.start;
    options.end = setup.range.end;
    options.mode = realtimeSelected() ? mixdown::RenderMode::realtime : mixdown::RenderMode::offline;

    lastFile = target;
    progressValue = 0.0;
    cancelling = false;
    pendingOptions = options;

    runningLabel.setText ("Starting...", juce::dontSendNotification);
    showPage (Page::running);

    // Real time with a USB output for Main: the song plays while it renders. The playback is prepared first (the other
    // tracks muted, the playhead at the start) and started together with the render a moment later, so that the
    // audio engine has its buffer ready and the first notes are not lost.
    const bool playAudio = options.mode == mixdown::RenderMode::realtime && setup.canPlayAudio && setup.onPlaybackPrepare != nullptr;

    if (playAudio)
    {
        setup.onPlaybackPrepare();
        playbackPrepared = true;
    }

    launchPending = true;
    juce::Timer::callAfterDelay (playAudio ? 300 : 0, [safe = juce::Component::SafePointer<ExportMainMixComponent> (this)]
    {
        if (safe != nullptr)
            safe->launchJob();
    });
}

void ExportMainMixComponent::launchJob()
{
    if (! launchPending || job != nullptr)
        return;

    launchPending = false;
    job = std::make_unique<mixdown::Job> (setup.source, pendingOptions);
    job->start();
    startedMs = juce::Time::getMillisecondCounter();

    if (playbackPrepared && setup.onPlaybackPlay != nullptr)
        setup.onPlaybackPlay();

    startTimerHz (10);
}

void ExportMainMixComponent::endPlayback()
{
    if (! playbackPrepared)
        return;

    playbackPrepared = false;

    if (setup.onPlaybackStop != nullptr)
        setup.onPlaybackStop();   // stops the transport and gives the tracks their own mute states back
}

// ----------------------------------------------------------------------------------------------- running
void ExportMainMixComponent::timerCallback()
{
    if (job == nullptr)
    {
        stopTimer();
        return;
    }

    progressValue = job->getProgress();

    if (! cancelling)
    {
        const double elapsed = (double) (juce::Time::getMillisecondCounter() - startedMs) / 1000.0;
        runningLabel.setText ((realtimeSelected() ? "Rendering in real time: " : "Rendering offline: ")
                                + juce::String (juce::roundToInt (progressValue * 100.0)) + " %   -   "
                                + clockText (elapsed) + " elapsed",
                              juce::dontSendNotification);
    }

    if (job->isFinished())
    {
        stopTimer();
        finishRender();
    }
}

void ExportMainMixComponent::finishRender()
{
    const auto result = job->getResult();
    const auto options = job->getOptions();
    job.reset();
    endPlayback();

    if (result.ok)
    {
        juce::String text;
        text << "Exported to:\n" << result.file.getFullPathName() << "\n\n"
             << clockText (result.durationSeconds) << " long, " << rateText (options.outputRate) << ", ";

        if (options.format == mixdown::Format::mp3)
            text << "stereo MP3 (" << (options.mp3.vbr ? "VBR V" + juce::String (options.mp3.vbrQuality) : "CBR " + juce::String (options.mp3.bitrateKbps) + " kbps")
                 << (options.mp3.jointStereo ? ", joint stereo" : ", stereo") << "), ";
        else if (options.format == mixdown::Format::flac)
            text << options.flac.bitDepth << "-bit stereo FLAC (compression " << options.flac.compressionLevel << "), ";
        else if (options.format == mixdown::Format::oggVorbis)
            text << "stereo Ogg Vorbis (quality " << options.ogg.quality << ", about " << mixdown::oggTypicalKbps (options.ogg.quality) << " kbps), ";
        else
            text << options.bitDepth << "-bit stereo WAV, ";

        text << juce::File::descriptionOfSizeInBytes (result.fileBytes > 0 ? result.fileBytes : result.file.getSize()) << "\n"
             << "Peak level: " << (result.peakDb <= -199.0 ? juce::String ("silence") : juce::String (result.peakDb, 1) + " dBFS") << "\n"
             << "Rendered " << (options.mode == mixdown::RenderMode::realtime ? "in real time" : "offline")
             << " in " << clockText (result.elapsedSeconds) << ".\n";

        if ((options.format == mixdown::Format::mp3 || options.format == mixdown::Format::oggVorbis) && result.peakDb > -1.0 && result.peakDb > -199.0)
            text << "\nNote: " << mixdown::formatName (options.format) << " encoding can add up to about 1 dB at the peaks when the file is decoded, so a peak this close to 0 dBFS "
                 << "may clip in a player. Leave some headroom (Main's Gain, or its Limiter) if that matters.\n";

        if (result.clippedSamples > 0)
            text << "\nWARNING: " << juce::String (result.clippedSamples) << " samples were above 0 dBFS and are limited to full scale in the file. "
                 << "Lower Main's Gain, or switch its Limiter on, and export again.\n";

        if (result.missingClips > 0)
            text << "\nWARNING: " << juce::String (result.missingClips) << " clip(s) could not be read and are silent in the file.\n";

        resultLabel.setText (text, juce::dontSendNotification);
        showPage (Page::done);

        if (setup.onStatus != nullptr)
            setup.onStatus ("Exported the Main mix to " + result.file.getFullPathName());
    }
    else if (result.cancelled)
    {
        showPage (Page::options);
        showProblem ("The export was cancelled. Nothing was written.");

        if (setup.onStatus != nullptr)
            setup.onStatus ("Export of the Main mix cancelled");
    }
    else
    {
        showPage (Page::options);
        showProblem ("The export failed: " + result.error);

        if (setup.onStatus != nullptr)
            setup.onStatus ("Export of the Main mix failed: " + result.error);
    }

    cancelling = false;
}
} // namespace ts9
