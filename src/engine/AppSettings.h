#pragma once
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>   // PropertiesFile
#include <memory>
#include "engine/DeviceProfile.h"

namespace ts9
{
/** Settings of the app itself, kept between runs in a small XML file in the user's application data folder:
    the chosen audio device, whether the Main track is shown, where Main plays to, and the latency compensation.
    (Per-project settings will move into the project file when projects exist.) */
class AppSettings
{
public:
    explicit AppSettings (const juce::File& file);
    ~AppSettings();

    static juce::File getDefaultFile();

    std::unique_ptr<juce::XmlElement> getAudioDeviceState() const;
    void setAudioDeviceState (const juce::XmlElement* state);

    bool getShowMainTrack() const;                 // default true
    void setShowMainTrack (bool);

    /** Where Main plays to, kept for each model: 0 = none (default), n = the n-th stereo pair of the model
        (DeviceProfile::getMainOutputChannel). The Model 12 keeps the key of the earlier versions. */
    int getMainOutput (Model) const;
    void setMainOutput (Model, int);

    /** The monitor output (DeviceProfile::getMonitorChannel): 0 = off (default), n = the n-th stereo pair after the
        mixer's own outputs. Kept even when the device has no such pair now. */
    int getMonitorOutput() const;
    void setMonitorOutput (int);
    /** The separate device that the monitor plays on (MonitorOutput), by name; "" = none. While there is one,
        getMonitorOutput() is not used. Kept while the device is not connected. */
    juce::String getMonitorDevice() const;
    void setMonitorDevice (const juce::String&);
    double getMonitorLevelDb() const;              // -60 to 0 dB, default -6
    void setMonitorLevelDb (double);
    static constexpr double minMonitorLevelDb = -60.0;

    /** The model chosen last when a project was created (the default in the New Project question). */
    Model getLastModel() const;
    void setLastModel (Model);

    bool getInputMonitoring() const;               // hear each track's input through its channel strip, default true
    void setInputMonitoring (bool);

    bool getShowMeters() const;                    // level meters in the track headers, default true
    void setShowMeters (bool);
    bool getShowClipIndicators() const;            // clip indicators on the meters, default true
    void setShowClipIndicators (bool);

    int getPreRollBars() const;                    // pre-roll of a punch: 0 (none), 1, 2 (default), 4 or 8 bars
    void setPreRollBars (int);                     // other values are ignored

    bool getLatencyAuto() const;                   // default true: use the measured latency
    void setLatencyAuto (bool);
    double getMeasuredLatencyMs() const;           // default 0 (never measured)
    void setMeasuredLatencyMs (double);
    double getManualLatencyMs() const;             // default 0
    void setManualLatencyMs (double);

    /** The latency that recordings are corrected by (measured or manual, depending on the mode). */
    double getLatencyMs() const;

    /** The project folder that was open last time ("" = none). */
    juce::String getLastProjectFolder() const;
    void setLastProjectFolder (const juce::String&);

    /** Autosave interval in minutes: 0 (off), 1, 2 (default), 5 or 10. Other values are ignored. */
    int getAutosaveMinutes() const;
    void setAutosaveMinutes (int);

    /** File > Export Main Mix: the options used last time. The folder is "" until the user chose one; the sample rate
        is 0 until the user chose one (the dialog then offers the song's own rate); the bit depth is 16 or 24
        (default 24). Invalid values are ignored. */
    juce::String getExportFolder() const;
    void setExportFolder (const juce::String&);
    int getExportSampleRate() const;               // 0 (not chosen), 44100 or 48000
    void setExportSampleRate (int);
    int getExportBitDepth() const;                 // 16 or 24
    void setExportBitDepth (int);
    bool getExportRealtime() const;                // default false: offline
    void setExportRealtime (bool);
    bool getExportDither() const;                  // dither when exporting 16 bits, default true
    void setExportDither (bool);

    void save();

    static constexpr double maxLatencyMs = 500.0;

private:
    std::unique_ptr<juce::PropertiesFile> props;
};
} // namespace ts9
