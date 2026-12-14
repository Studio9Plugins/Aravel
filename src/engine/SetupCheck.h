#pragma once
#include "engine/DeviceProfile.h"
#include <juce_core/juce_core.h>
#include <vector>

namespace ts9
{
/** What the open audio device looks like (filled in by AudioEngine::getDeviceInfo()). */
struct DeviceInfo
{
    bool open = false;
    juce::String name;
    juce::String typeName;      // driver type: "ASIO", "Windows Audio", "CoreAudio", "ALSA" ...
    int activeInputs = 0;
    int activeOutputs = 0;
    int deviceInputs = -1;      // channels the device offers, active or not; -1 = not known
    int deviceOutputs = -1;
    double sampleRate = 0.0;
    int bitDepth = 0;
    int bufferSize = 0;         // samples
};

/** The logic of the setup check: a short test pulse is played on each USB output in turn and recorded back
    from Main 11/12 (the mixer's main mix). A channel in PC mode with its fader up shows the pulse in the main
    mix. The level says whether the channel is audible; the delay of the pulse is the round-trip latency.
    Everything here is plain computation, so it is unit tested without a device. */
namespace setupcheck
{
constexpr float pulseAmplitude = 0.25f;        // -12 dBFS
constexpr double pulseSeconds = 0.020;
constexpr double recordSeconds = 0.5;          // recorded after each pulse starts
constexpr float okThresholdDb = -40.0f;        // quieter than this in the main mix: "low level"
constexpr float detectThreshold = 0.0005f;     // -66 dBFS: nothing above this means "no signal"
constexpr float minCorrelation = 0.3f;         // how much the recording must look like the pulse

/** A short sweep (200 Hz to 8 kHz). A sweep has one sharp correlation peak, so the delay can be found to the sample. */
std::vector<float> makePulse (double sampleRate);

struct PulseResult
{
    bool found = false;
    int lagSamples = 0;          // delay of the pulse in the recording
    float peakDb = -120.0f;      // loudest sample of the pulse in the recording (left or right)
    float correlation = 0.0f;    // 0..1
};

/** Looks for `pulse` in the recording of Main left and right (`right` may be empty). */
PulseResult analysePulse (const std::vector<float>& pulse, const std::vector<float>& left, const std::vector<float>& right);

enum class Status { ok, lowLevel, noSignal };
Status classify (const PulseResult&);

struct DeviceCheck
{
    bool ok = true;
    juce::String text;
};

/** Empty when the device has enough active channels for the model. Otherwise what to do about it: enable the
    channels in Settings when the device offers them, or, when the device itself offers too few (a TASCAM mixer
    whose macOS format is set to 2 channels in Audio MIDI Setup, or one in DAW mode), how to change that. */
juce::String channelsHint (const DeviceInfo&, const DeviceProfile& profile = DeviceProfile::get (Model::model12));

std::vector<DeviceCheck> checkDevice (const DeviceInfo&, const DeviceProfile& profile = DeviceProfile::get (Model::model12));

struct TrackResult
{
    juce::String label;          // "1".."6", "7/8", "9/10"
    Status status = Status::noSignal;
    float peakDb = -120.0f;
    juce::String fix;
};

struct Report
{
    std::vector<DeviceCheck> device;
    std::vector<TrackResult> tracks;
    bool latencyKnown = false;
    double latencyMs = 0.0;
    int issues = 0;
    int tracksPassed = 0;
};

/** `perOutput` has one result per USB output channel (10 for the Model 12, 14 for the Model 16, 22 for the Model 24). A stereo track is as good as its worse channel. */
Report buildReport (const DeviceInfo&, const std::vector<PulseResult>& perOutput,
                    const DeviceProfile& profile = DeviceProfile::get (Model::model12));

juce::String reportToText (const Report&);
} // namespace setupcheck
} // namespace ts9
