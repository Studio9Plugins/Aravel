#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "dsp/StripSettings.h"
#include "engine/DeviceProfile.h"
#include "project/Clip.h"
#include "project/Take.h"
#include "project/Tempo.h"

namespace ts9
{
struct TrackInfo
{
    int index = 0;                // position in the project (0 .. number of tracks - 1)
    juce::String name;
    int numChannels = 1;          // 1 = mono, 2 = stereo (left/right)
    int firstUsbIn = 0;           // USB input channel (zero-based); a stereo track also uses the next one
    int firstUsbOut = -1;         // USB output channel, -1 = none (Main)
    bool isMain = false;          // the main mix: recorded when armed, never played back
    bool available = true;        // the audio device has the USB channels of this track (not saved; see applyDeviceChannels)
    bool recordArmed = false;
    bool muted = false;
    bool soloed = false;
    bool monitored = false;       // plays on the monitor output (its headphone button); on for Main in a new project
    int heightMultiplier = 1;     // 1 or 2 (2x the minimum height)
    std::vector<Clip> clips;          // the comp lane: what plays
    std::vector<Take> takes;          // every recording pass, newest last (up to maxTakesPerTrack)
    bool takesExpanded = false;       // the take lanes are shown under the track
    int nextTakeNumber = 1;
    ChannelStripSettings strip;       // this track's channel strip (saved in the song file)
};

/** Project settings and the tracks of the project's model (Model 12: 9 tracks, Model 16: 12, Model 24: 18; the last
    track is always Main). The model is fixed when the project is created.

    Main has no USB output of its own. `mainOutput` says where it can be listened to: 0 = none, otherwise the
    n-th stereo track's USB return of the model (see DeviceProfile::getMainOutputChannel). That pair's own track is
    then switched off.

    The Main track can be hidden. Main is always the last track, so hiding it just shortens the list:
    "active" tracks are the visible ones, and a hidden Main is never recorded. Its settings and clips are kept. */
class Project
{
public:
    explicit Project (Model projectModel = Model::model12);

    /** Switches off the tracks whose USB channels the audio device does not have (an interface with fewer inputs or
        outputs than the mixer): `available` is cleared and the track is disarmed. Pass large numbers when no device is
        open. Returns true when any track changed. Not saved in the project. */
    bool applyDeviceChannels (int activeInputs, int activeOutputs);

    /** How many tracks (Main included) are off for the audio device. */
    int getNumUnavailableTracks() const noexcept;

    Model getModel() const noexcept                   { return model; }
    const DeviceProfile& profile() const noexcept     { return DeviceProfile::get (model); }
    int getNumTracks() const noexcept                 { return profile().numTracks; }

    bool isMainShown() const noexcept                 { return mainShown; }
    void setMainShown (bool shouldBeShown) noexcept   { mainShown = shouldBeShown; }

    /** The visible tracks: all with Main, one less without. */
    int activeTrackCount() const noexcept
    {
        return mainShown ? profile().numTracks : profile().mainTrackIndex();
    }

    /** Any track (a hidden Main can still be reached). */
    TrackInfo& getTrack (int index);
    const TrackInfo& getTrack (int index) const;

    juce::String name { "Untitled" };
    Tempo tempo;
    int mainOutput = 0;           // 0 = none, n = the n-th stereo pair (DeviceProfile::getMainOutputChannel)

    /** Song start and end markers (samples). Rewind goes to the start; the transport stops at the end.
        songEnd < 0 means no end marker. */
    juce::int64 songStart = 0;
    juce::int64 songEnd = -1;

    /** Punch in/out marks (samples, -1 = not set). With punchEnabled and both marks set, Record plays in from the
        pre-roll and records only between the marks. */
    juce::int64 punchIn = -1;
    juce::int64 punchOut = -1;
    bool punchEnabled = false;

private:
    Model model = Model::model12;
    bool mainShown = true;
    std::vector<TrackInfo> tracks;
};
} // namespace ts9
