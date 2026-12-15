#include "engine/AppSettings.h"
#include "engine/AppPaths.h"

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

int AppSettings::getMonitorOutput() const            { return juce::jlimit (0, 32, props->getIntValue ("monitorOutput", 0)); }
void AppSettings::setMonitorOutput (int choice)       { props->setValue ("monitorOutput", juce::jlimit (0, 32, choice)); }

juce::String AppSettings::getMonitorDevice() const            { return props->getValue ("monitorDevice"); }
void AppSettings::setMonitorDevice (const juce::String& name)  { props->setValue ("monitorDevice", name); }

double AppSettings::getMonitorLevelDb() const
{
    return juce::jlimit (minMonitorLevelDb, 0.0, props->getDoubleValue ("monitorLevelDb", -6.0));
}

void AppSettings::setMonitorLevelDb (double db)       { props->setValue ("monitorLevelDb", juce::jlimit (minMonitorLevelDb, 0.0, db)); }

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
