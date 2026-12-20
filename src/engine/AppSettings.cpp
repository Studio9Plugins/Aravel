#include "engine/AppSettings.h"
#include "engine/AppPaths.h"
#include "engine/Mp3Encoder.h"

namespace ts9
{
AppSettings::AppSettings (const juce::File& file)
{
    juce::PropertiesFile::Options options;
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    options.millisecondsBeforeSaving = 500;

    file.getParentDirectory().createDirectory();
    props = std::make_unique<juce::PropertiesFile> (file, options);

    // Settings layout 1 (0.0.26): the folders changed (Documents/Aravel/Song/<Name>/), so a last-project path stored
    // by an earlier version (Documents/Aravel-12/Projects/...) is dropped once.
    if (props->getIntValue ("settingsLayout", 0) < 1)
    {
        props->removeValue ("lastProjectFolder");
        props->setValue ("settingsLayout", 1);
    }
}

AppSettings::~AppSettings()
{
    save();
}

juce::File AppSettings::getDefaultFile()
{
    return apppaths::getSettingsFile();
}

std::unique_ptr<juce::XmlElement> AppSettings::getAudioDeviceState() const
{
    return props->getXmlValue ("audioDevice");
}

void AppSettings::setAudioDeviceState (const juce::XmlElement* state)
{
    props->setValue ("audioDevice", state);
}

bool AppSettings::getShowMainTrack() const            { return props->getBoolValue ("showMainTrack", true); }
void AppSettings::setShowMainTrack (bool shown)       { props->setValue ("showMainTrack", shown); }

static juce::String mainOutputKey (Model model)
{
    return model == Model::model12 ? juce::String ("mainOutput") : "mainOutput." + juce::String (DeviceProfile::get (model).key);
}

int AppSettings::getMainOutput (Model model) const
{
    return DeviceProfile::get (model).clampMainOutputChoice (props->getIntValue (mainOutputKey (model), 0));
}

void AppSettings::setMainOutput (Model model, int choice)
{
    props->setValue (mainOutputKey (model), DeviceProfile::get (model).clampMainOutputChoice (choice));
}

Model AppSettings::getLastModel() const
{
    Model model = Model::model12;
    DeviceProfile::fromKey (props->getValue ("lastModel", "model12"), model);
    return model;
}

void AppSettings::setLastModel (Model model)          { props->setValue ("lastModel", DeviceProfile::get (model).key); }

bool AppSettings::getInputMonitoring() const          { return props->getBoolValue ("inputMonitoring", true); }
void AppSettings::setInputMonitoring (bool on)        { props->setValue ("inputMonitoring", on); }

bool AppSettings::getShowMeters() const               { return props->getBoolValue ("showMeters", true); }
void AppSettings::setShowMeters (bool shown)          { props->setValue ("showMeters", shown); }

bool AppSettings::getShowClipIndicators() const       { return props->getBoolValue ("showClipIndicators", true); }
void AppSettings::setShowClipIndicators (bool shown)  { props->setValue ("showClipIndicators", shown); }

static bool isValidPreRoll (int bars)   { return bars == 0 || bars == 1 || bars == 2 || bars == 4 || bars == 8; }

int AppSettings::getPreRollBars() const
{
    const int bars = props->getIntValue ("preRollBars", 2);
    return isValidPreRoll (bars) ? bars : 2;
}

void AppSettings::setPreRollBars (int bars)
{
    if (isValidPreRoll (bars))
        props->setValue ("preRollBars", bars);
}

static bool isValidAutosave (int minutes)   { return minutes == 0 || minutes == 1 || minutes == 2 || minutes == 5 || minutes == 10; }

int AppSettings::getAutosaveMinutes() const
{
    const int minutes = props->getIntValue ("autosaveMinutes", 2);
    return isValidAutosave (minutes) ? minutes : 2;
}

void AppSettings::setAutosaveMinutes (int minutes)
{
    if (isValidAutosave (minutes))
        props->setValue ("autosaveMinutes", minutes);
}

juce::String AppSettings::getExportFolder() const        { return props->getValue ("exportFolder", juce::String()); }
void AppSettings::setExportFolder (const juce::String& f) { props->setValue ("exportFolder", f); }

int AppSettings::getExportSampleRate() const
{
    const int rate = props->getIntValue ("exportSampleRate", 0);
    return (rate == 44100 || rate == 48000) ? rate : 0;
}

void AppSettings::setExportSampleRate (int rate)
{
    if (rate == 44100 || rate == 48000)
        props->setValue ("exportSampleRate", rate);
}

int AppSettings::getExportBitDepth() const
{
    const int bits = props->getIntValue ("exportBitDepth", 24);
    return bits == 16 ? 16 : 24;
}

void AppSettings::setExportBitDepth (int bits)
{
    if (bits == 16 || bits == 24)
        props->setValue ("exportBitDepth", bits);
}

bool AppSettings::getExportRealtime() const           { return props->getBoolValue ("exportRealtime", false); }
void AppSettings::setExportRealtime (bool realtime)   { props->setValue ("exportRealtime", realtime); }

bool AppSettings::getExportDither() const             { return props->getBoolValue ("exportDither", true); }
void AppSettings::setExportDither (bool dither)       { props->setValue ("exportDither", dither); }

bool AppSettings::getStripPanelVisible() const        { return props->getBoolValue ("stripPanelVisible", true); }
void AppSettings::setStripPanelVisible (bool visible) { props->setValue ("stripPanelVisible", visible); }

int AppSettings::getExportFormat() const
{
    const int format = props->getIntValue ("exportFormat", 0);
    return (format >= 0 && format <= 3) ? format : 0;
}

void AppSettings::setExportFormat (int format)
{
    if (format >= 0 && format <= 3)
        props->setValue ("exportFormat", format);
}

int AppSettings::getExportMp3SampleRate() const
{
    const int rate = props->getIntValue ("exportMp3SampleRate", 0);
    return (rate == 44100 || rate == 48000) ? rate : 0;
}

void AppSettings::setExportMp3SampleRate (int rate)
{
    if (rate == 44100 || rate == 48000)
        props->setValue ("exportMp3SampleRate", rate);
}

bool AppSettings::getExportMp3Vbr() const             { return props->getBoolValue ("exportMp3Vbr", false); }
void AppSettings::setExportMp3Vbr (bool vbr)          { props->setValue ("exportMp3Vbr", vbr); }

int AppSettings::getExportMp3Bitrate() const
{
    const int kbps = props->getIntValue ("exportMp3Bitrate", 320);
    return Mp3Encoder::isValidBitrate (kbps) ? kbps : 320;
}

void AppSettings::setExportMp3Bitrate (int kbps)
{
    if (Mp3Encoder::isValidBitrate (kbps))
        props->setValue ("exportMp3Bitrate", kbps);
}

int AppSettings::getExportMp3VbrQuality() const
{
    const int q = props->getIntValue ("exportMp3VbrQuality", 2);
    return (q >= 0 && q <= 9) ? q : 2;
}

void AppSettings::setExportMp3VbrQuality (int q)
{
    if (q >= 0 && q <= 9)
        props->setValue ("exportMp3VbrQuality", q);
}

bool AppSettings::getExportMp3JointStereo() const     { return props->getBoolValue ("exportMp3JointStereo", true); }
void AppSettings::setExportMp3JointStereo (bool joint) { props->setValue ("exportMp3JointStereo", joint); }

int AppSettings::getExportFlacSampleRate() const
{
    const int rate = props->getIntValue ("exportFlacSampleRate", 0);
    return (rate == 44100 || rate == 48000) ? rate : 0;
}

void AppSettings::setExportFlacSampleRate (int rate)
{
    if (rate == 44100 || rate == 48000)
        props->setValue ("exportFlacSampleRate", rate);
}

int AppSettings::getExportFlacBitDepth() const
{
    return props->getIntValue ("exportFlacBitDepth", 24) == 16 ? 16 : 24;
}

void AppSettings::setExportFlacBitDepth (int bits)
{
    if (bits == 16 || bits == 24)
        props->setValue ("exportFlacBitDepth", bits);
}

bool AppSettings::getExportFlacDither() const         { return props->getBoolValue ("exportFlacDither", true); }
void AppSettings::setExportFlacDither (bool dither)   { props->setValue ("exportFlacDither", dither); }

int AppSettings::getExportFlacLevel() const
{
    const int level = props->getIntValue ("exportFlacLevel", 5);
    return (level >= 1 && level <= 8) ? level : 5;
}

void AppSettings::setExportFlacLevel (int level)
{
    if (level >= 1 && level <= 8)
        props->setValue ("exportFlacLevel", level);
}

int AppSettings::getExportOggSampleRate() const
{
    const int rate = props->getIntValue ("exportOggSampleRate", 0);
    return (rate == 44100 || rate == 48000) ? rate : 0;
}

void AppSettings::setExportOggSampleRate (int rate)
{
    if (rate == 44100 || rate == 48000)
        props->setValue ("exportOggSampleRate", rate);
}

int AppSettings::getExportOggQuality() const
{
    const int q = props->getIntValue ("exportOggQuality", 6);
    return (q >= 0 && q <= 10) ? q : 6;
}

void AppSettings::setExportOggQuality (int q)
{
    if (q >= 0 && q <= 10)
        props->setValue ("exportOggQuality", q);
}

bool AppSettings::getLatencyAuto() const              { return props->getBoolValue ("latencyAuto", true); }
void AppSettings::setLatencyAuto (bool automatic)     { props->setValue ("latencyAuto", automatic); }

double AppSettings::getMeasuredLatencyMs() const      { return juce::jlimit (0.0, maxLatencyMs, props->getDoubleValue ("measuredLatencyMs", 0.0)); }
void AppSettings::setMeasuredLatencyMs (double ms)    { props->setValue ("measuredLatencyMs", juce::jlimit (0.0, maxLatencyMs, ms)); }

double AppSettings::getManualLatencyMs() const        { return juce::jlimit (0.0, maxLatencyMs, props->getDoubleValue ("manualLatencyMs", 0.0)); }
void AppSettings::setManualLatencyMs (double ms)      { props->setValue ("manualLatencyMs", juce::jlimit (0.0, maxLatencyMs, ms)); }

double AppSettings::getLatencyMs() const
{
    return getLatencyAuto() ? getMeasuredLatencyMs() : getManualLatencyMs();
}

juce::String AppSettings::getLastProjectFolder() const         { return props->getValue ("lastProjectFolder", juce::String()); }
void AppSettings::setLastProjectFolder (const juce::String& f) { props->setValue ("lastProjectFolder", f); }

void AppSettings::save()
{
    props->saveIfNeeded();
}
} // namespace ts9
