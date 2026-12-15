#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include "engine/DeviceProfile.h"
#include <memory>
#include <vector>
#include "dsp/ChannelStrip.h"
#include "engine/CaptureEngine.h"
#include "engine/ClipRender.h"
#include "project/Clip.h"
#include "transport/Transport.h"

namespace ts9
{
/** Plays each track's clips to its USB output channel(s), as laid out by DeviceProfile:
    tracks 1 to 6 are mono (output 1 to 6), 7/8 and 9/10 are stereo pairs (outputs 7/8 and 9/10).
    The Main track has no USB output unless setMainOutput() gives it one (7/8 or 9/10, for listening to it
    on the mixer); that pair's own track is then switched off.

    A clip is turned into its track's channels on playback: a mono file on a stereo track plays on both
    channels (dual mono), and a stereo file on a mono track plays as the mix of its two channels.

    Reader thread: keeps a ring buffer per track filled from disk around the
                   transport position (about 1.5 s ahead). While the transport is
                   parked it pre-buffers, so Play starts without a gap. After a
                   locate the ring is refilled from the new position. A stereo track has
                   one ring per channel; they always hold the same positions.
    Audio thread:  process() copies the block from the ring, runs the track's
                   ChannelStrip and adds it to the output. It never touches
                   disk, locks or allocates. If the ring has no data for a block
                   (reader too slow, or just after a locate) that part is silent
                   and the underrun counter goes up.

    The ring is addressed by absolute timeline position. validFrom/validTo say
    which positions currently hold good data, so a seek is just "move the window".

    prepare(), setClips(), setMuted() and setSoloed() are for the message thread;
    process() is for the audio thread. prepare() must not overlap process(). */
class PlaybackEngine : private juce::Thread
{
public:
    explicit PlaybackEngine (Transport&);
    ~PlaybackEngine() override;

    /** (Re)allocates the rings and starts the reader thread. `numTracks` counts from track 1 (all = Main included).
        The track layout is the profile of setProfile() (the Model 12 until it is called).
        Clips of tracks that still exist are kept. */
    void prepare (int numTracks, double sampleRate, int maxBlockSize);

    /** The mixer model whose layout the tracks follow. Only call while the audio device is stopped (before prepare()). */
    void setProfile (const DeviceProfile& newProfile) noexcept   { profile = &newProfile; }

    /** Stops the reader thread and closes all files. */
    void shutdown();

    /** Replaces a track's clips. Ignored for a track that does not exist. */
    void setClips (int track, std::vector<Clip> clips);
    void setMuted (int track, bool shouldBeMuted);
    void setSoloed (int track, bool shouldBeSoloed);

    /** Hands a track's channel strip settings to the audio thread (thread-safe, no allocation). */
    void setStripSettings (int track, const ChannelStripSettings& settings);

    /** Sends the Main track to the USB output pair that starts at this zero-based channel (for example 6 = 7/8 on the Model 12),
        or -1 for none. The track that normally uses that pair is switched off. Survives prepare(). */
    void setMainOutput (int firstOutputChannel);

    /** The monitor output: the stereo pair that starts at this zero-based output channel, at `gain` (linear); -1 = off.
        A pair that overlaps the mixer's own outputs, or that the device does not have, stays silent. A mono track plays
        on both sides, 3 dB down on each (monoMonitorGain). Nothing here changes what the mixer gets.
        Which tracks it plays: see setMonitorTracks(). Survives prepare(). */
    void setMonitor (int firstOutputChannel, float gain);

    /** For setMonitor(): the monitor is another audio device. process() then adds it to `separateMonitor`. */
    static constexpr int separateDevice = 1 << 20;

    /** The pan law of the monitor output: a mono track sits in the centre, at -3 dB on each side, so it has the same power
        as a stereo track of the same level. */
    static constexpr float monoMonitorGain = 0.70710678f;

    /** What the monitor output plays: bit n = track n, 0 = nothing. The chosen tracks are heard after their strips,
        whatever their mute and solo, and also when they have no USB output (Main by default, or a pair that Main has
        taken). Main plays its recording while the transport plays, and otherwise (stopped, recording, or nothing recorded
        on it) its live input: the mixer's own mix. That live signal only ever goes to the monitor pair, never to a mixer
        output (it would be a loop). Cheap when nothing changed. Survives prepare(). */
    void setMonitorTracks (juce::uint32 trackMask);

    /** How many tracks have allocated their buffer ring so far (a track gets one when it first has clips to play). */
    int getNumTracksWithRing() const noexcept
    {
        int count = 0;

        for (const auto& t : tracks)
            if (t->ringReady.load (std::memory_order_acquire))
                ++count;

        return count;
    }

    int getNumTracks() const noexcept        { return (int) tracks.size(); }
    int getUnderrunCount() const noexcept    { return underruns.load(); }

    /** Output meters: the level of a track after its channel strip (what goes to the mixer). pollOutputMeter()
        returns the peak (0..1) of one channel since the last call. The clip indicator stays lit until cleared.
        They only touch atomics, so a const engine can be polled by the UI. */
    float pollOutputMeter (int track, int channel) const noexcept;

    /** Gain reduction of a track's Gate/Expander and Compressor in dB (0 = none, negative = reduction), for the
        strip panel's meters. 0 for a track that is not running or does not exist. */
    float getGateReductionDb (int track) const noexcept;
    float getCompressorReductionDb (int track) const noexcept;
    float getLimiterReductionDb (int track) const noexcept;
    bool isOutputClipped (int track, int channel) const noexcept;
    void clearOutputClip (int track, int channel) const noexcept;

    /** Timeline position up to which the track's ring is filled (for tests and diagnostics). */
    juce::int64 getBufferedUntil (int track) const noexcept;

    /** Where a track's signal comes from. Idle: the transport is stopped, the strip gets the USB input. Play: the
        transport runs and the strip gets the playback. Rec: the track is being captured, the strip gets the USB
        input (which also goes to the recorder). The strip is always followed by the USB output. The track meters
        show the input (before the strip) on idle and rec, and the output (after the strip) on play. */
    enum class Route { idle = 0, play = 1, rec = 2 };

    Route getRoute (int track) const noexcept
    {
        return juce::isPositiveAndBelow (track, (int) tracks.size())
                 ? (Route) tracks[(size_t) track]->route.load (std::memory_order_relaxed)
                 : Route::idle;
    }

    /** Audio thread. Adds the signal of each track to `outputs`, which the caller has cleared: the playback on the
        Play route and, when `monitoring` is on, the USB input (`inputs`) on the Idle and Rec routes, always through
        the track's channel strip. Main's input never goes back to the mixer (it is the mixer's own mix:
        that would be a loop); it is only passed to the monitor output, when chosen there and `liveMain` is on (whatever
        `monitoring` says).
        `separateMonitor`: two cleared channels for the monitor signal while it goes to another device (separateDevice).
        With `monitoring` on, a track that changes route is cross-faded over about 5 ms; with it off the playback
        starts and stops at once. A muted or not soloed track is silent. */
    void process (const float* const* inputs, int numInputChannels,
                  float* const* outputs, int numOutputChannels, int numSamples,
                  juce::int64 position, bool playing, bool monitoring, const CaptureEngine& capture,
                  bool liveMain = true, float* const* separateMonitor = nullptr) noexcept;

    /** Playback only (no input monitoring). */
    void process (float* const* outputs, int numOutputChannels, int numSamples,
                  juce::int64 position, bool playing, const CaptureEngine& capture) noexcept
    {
        process (nullptr, 0, outputs, numOutputChannels, numSamples, position, playing, false, capture);
    }

private:
    static constexpr int maxChannels = 2;

    struct Track
    {
        int index = 0;
        int numChannels = 1;
        int firstIn = 0;                        // USB input channel of this track (to stay silent while it records)
        std::atomic<int> firstOut { 0 };        // USB output channel (the left one for a stereo track), -1 = off

        // Ring, addressed by absolute position modulo its size. Channel c starts at c * ringSize.
        // It is allocated by the reader thread when the track first has something to play (ringReady, release/acquire):
        // a track without clips, or without a USB output, never takes the memory. It is not freed until prepare().
        std::vector<float> ring;
        std::atomic<bool> ringReady { false };
        std::atomic<juce::int64> validFrom { 0 };
        std::atomic<juce::int64> validTo { 0 };

        std::atomic<int> generation { 1 };      // bumped by setClips()
        int seenGeneration = 0;                 // reader thread only

        std::atomic<float> meterPeak[maxChannels] { 0.0f, 0.0f };     // after the strip, since the last poll
        std::atomic<bool> meterClip[maxChannels] { false, false };

        bool isMain = false;                    // the main mix: its input never goes back to the mixer
        std::atomic<int> route { 0 };           // Route, for the meters

        // Audio thread only: the gains of the playback and of the monitored input (cross-fade between the routes).
        float playGain = 0.0f, monGain = 0.0f;
        Route lastRoute = Route::idle;
        bool wasAudible = false;

        std::atomic<bool> hasClips { false };
        std::atomic<bool> muted { false };
        std::atomic<bool> soloed { false };

        // The clip list is immutable once set: setClips() swaps the pointer, the reader thread takes a reference and
        // renders from it without copying the clips (clipLock only guards the pointer).
        juce::CriticalSection clipLock;         // message thread vs reader thread only
        std::shared_ptr<const std::vector<Clip>> clips = std::make_shared<const std::vector<Clip>>();

        // Audio thread only. Channel c of the scratch block starts at c * blockCapacity.
        ChannelStrip strip;
        std::vector<float> scratch;
    };

    void run() override;
    void applyMainOutput();
    bool fill (Track&, juce::int64 playhead);
    void resetRing (Track&, juce::int64 playhead);
    void render (Track&, juce::int64 start, int numSamples, float* const* dest);
    bool readRing (Track&, juce::int64 start, int numSamples, float* const* dest) const noexcept;

    static constexpr double ringSeconds = 2.5;   // the reader keeps lookaheadSeconds + keepBehind in it
    static constexpr double lookaheadSeconds = 1.5;
    static constexpr int chunkSize = 8192;
    static constexpr int idleWaitMs = 250;   // the reader thread's sleep while the transport is stopped (it is woken by notify())

    Transport& transport;
    std::vector<std::unique_ptr<Track>> tracks;
    double sampleRate = 48000.0;
    int blockCapacity = 512;
    float rampStep = 1.0f;                      // gain change per sample: a full ramp takes about 5 ms
    juce::int64 ringSize = 0;
    juce::int64 lookahead = 0;
    juce::int64 keepBehind = 0;
    std::atomic<int> underruns { 0 };
    std::atomic<int> mainOutputChannel { -1 };
    std::atomic<int> monitorChannel { -1 };
    std::atomic<juce::uint32> monitorTracks { 0 };  // bit n = track n
    std::atomic<float> monitorGain { 0.5f };
    float lastMonitorGain = 0.5f;               // audio thread only: the gain is ramped over a block when it changes
    const DeviceProfile* profile = &DeviceProfile::get (Model::model12);

    // Reader thread only. Channel c of `chunk` starts at c * chunkSize.
    ClipRenderer renderer;
    std::vector<float> chunk;
};
} // namespace ts9
