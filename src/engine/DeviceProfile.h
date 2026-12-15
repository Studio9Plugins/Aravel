#pragma once
#include <juce_core/juce_core.h>

namespace ts9
{
/** The TASCAM mixers that Aravel supports. The model is chosen when a project is created and never changes. */
enum class Model { model12, model16, model24 };

/** One track of a model's layout: how it maps to the USB channels.
    A stereo track is a linked pair (left, right = firstUsbIn, firstUsbIn + 1). */
struct TrackLayout
{
    const char* label;      // "1", "7/8", "Main" ...
    const char* fileStem;   // take file name without ".wav"
    int numChannels;        // 1 = mono, 2 = stereo
    int firstUsbIn;         // zero-based USB input channel (what the computer receives)
    int firstUsbOut;        // zero-based USB output channel (what the computer sends back), -1 = none (Main; see the Main output choice)
    bool isMain;            // the main mix: recorded when armed, never played back
};

/** Does Main's listening pair (the two USB output channels from `pairFirstChannel`, -1 = none) use any of the USB
    output channels of a track (`firstOut`, `numChannels`; firstOut < 0 = the track has none)? */
inline bool mainPairUsesOutputs (int pairFirstChannel, int firstOut, int numChannels) noexcept
{
    return pairFirstChannel >= 0 && firstOut >= 0 && firstOut < pairFirstChannel + 2 && firstOut + numChannels > pairFirstChannel;
}

/** The USB layout of one mixer model. The Main track is always the last track and has no USB output of its own.

    Model 12: 12 in / 10 out. Tracks 1-6 mono, 7/8 and 9/10 stereo, Main 11/12.
    Model 16: 16 in / 14 out. Tracks 1-8 mono, 9/10, 11/12 and 13/14 stereo, Main 15/16.
    Model 24: 24 in / 22 out. Tracks 1-12 mono, 13/14 to 21/22 stereo, Main 23/24. */
struct DeviceProfile
{
    Model model;
    const char* name;          // "Model 12"
    const char* key;           // "model12": what the project file stores
    int usbInputs;
    int usbOutputs;
    int numTracks;             // all tracks, Main included
    const TrackLayout* layout;

    static constexpr int maxUsbInputs = 24;
    static constexpr int maxUsbOutputs = 22;
    static constexpr int maxDeviceOutputs = 32;      // the most outputs to open: the mixer's, then pairs for the monitor output
    static constexpr int maxTracks = 18;
    static constexpr int maxMainOutputChoices = 12;  // none + up to 11 stereo pairs (Model 24: 1/2 ... 21/22)

    int mainTrackIndex() const noexcept      { return numTracks - 1; }
    int numPlayableTracks() const noexcept   { return numTracks - 1; }

    const TrackLayout& getTrack (int index) const;

    /** "Track 1" .. "Track 9/10", "Main". */
    juce::String getDefaultTrackName (int index) const;

    /** Where Main can be listened to: choice 0 = none, then every stereo pair of the model's USB outputs, in order
        (Model 12: 1/2, 3/4, 5/6, 7/8, 9/10; Model 16: 1/2 ... 13/14; Model 24: 1/2 ... 21/22). The tracks that use a
        channel of that pair are switched off while Main plays there (see mainPairUsesOutputs). */
    int getNumMainOutputChoices() const;
    int getMainOutputChannel (int choice) const;       // first USB output channel, -1 = none
    juce::String getMainOutputLabel (int choice) const; // "None", "USB 1/2", "USB 3/4" ...
    int clampMainOutputChoice (int choice) const;

    /** The monitor output: a stereo pair after the mixer's own USB outputs, for listening somewhere else than the mixer
        (on macOS an Aggregate Device of the mixer, first, and the Mac's speakers or another interface adds such pairs).
        Choice 0 = off, n = the n-th pair after the model's outputs (Model 12: 1 = outputs 11/12, 2 = 13/14 ...). */
    int getMonitorChannel (int choice) const noexcept      { return choice <= 0 ? -1 : usbOutputs + 2 * (choice - 1); }
    /** Off, then every whole pair that a device with `deviceOutputs` outputs has after the model's outputs. */
    int getNumMonitorChoices (int deviceOutputs) const noexcept   { return 1 + juce::jmax (0, (deviceOutputs - usbOutputs) / 2); }
    juce::String getMonitorLabel (int choice) const;    // "Off", "Out 11/12" ...

    /** Is this the name of one of the mixers (any driver)? Such a device is never offered as a separate monitor device: the
        mixer's own mix would go back into it. */
    static bool isMixerName (const juce::String& deviceName);

    /** Can this track be used with an audio interface that has `activeInputs` USB inputs and `activeOutputs` USB
        outputs? Its inputs must exist (to record it) and, if it has a USB output of its own, that must exist too
        (to play it back). Main only needs its inputs. With fewer channels the first tracks work and the rest are off:
        8 in / 8 out on a Model 12 gives tracks 1 to 6 and 7/8. */
    bool isTrackAvailable (int index, int activeInputs, int activeOutputs) const;

    /** "11/12", "15/16", "23/24": the USB channels of the Main track. */
    juce::String getMainLabel() const;

    static const DeviceProfile& get (Model);

    /** False when `key` is not one of the known model keys. */
    static bool fromKey (const juce::String& key, Model& result);

    static int toIndex (Model m) noexcept   { return (int) m; }
};
} // namespace ts9
