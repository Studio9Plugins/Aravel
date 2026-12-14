#include "engine/SetupCheck.h"
#include "engine/DeviceProfile.h"
#include <algorithm>
#include <cmath>

namespace ts9::setupcheck
{
std::vector<float> makePulse (double sampleRate)
{
    const int n = juce::jmax (16, (int) std::lround (sampleRate * pulseSeconds));
    const int ramp = juce::jmax (1, (int) std::lround (sampleRate * 0.001));
    constexpr double f0 = 200.0, f1 = 8000.0;
    const double length = (double) n / sampleRate;

    std::vector<float> pulse ((size_t) n);

    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / sampleRate;
        const double phase = 2.0 * juce::MathConstants<double>::pi * (f0 * t + (f1 - f0) * t * t / (2.0 * length));
        const double envelope = juce::jmin (1.0, (double) (i + 1) / ramp, (double) (n - i) / ramp);
        pulse[(size_t) i] = (float) (pulseAmplitude * envelope * std::sin (phase));
    }

    return pulse;
}

PulseResult analysePulse (const std::vector<float>& pulse, const std::vector<float>& left, const std::vector<float>& right)
{
    PulseResult result;

    const int m = (int) pulse.size();
    const int n = (int) left.size();

    if (m == 0 || n <= m)
        return result;

    const bool haveRight = right.size() == left.size();

    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i)
        mono[(size_t) i] = left[(size_t) i] + (haveRight ? right[(size_t) i] : 0.0f);

    double pulseEnergy = 0.0;
    for (float p : pulse)
        pulseEnergy += (double) p * p;

    // Cross-correlation: the lag where the recording looks most like the pulse.
    double best = 0.0;
    int bestLag = 0;

    for (int lag = 0; lag + m <= n; ++lag)
    {
        double acc = 0.0;
        const float* s = mono.data() + lag;

        for (int i = 0; i < m; ++i)
            acc += (double) pulse[(size_t) i] * s[i];

        if (std::abs (acc) > best)
        {
            best = std::abs (acc);
            bestLag = lag;
        }
    }

    double segmentEnergy = 0.0;
    float peak = 0.0f;

    for (int i = 0; i < m; ++i)
    {
        const float l = left[(size_t) (bestLag + i)];
        const float r = haveRight ? right[(size_t) (bestLag + i)] : 0.0f;
        const float sum = mono[(size_t) (bestLag + i)];

        segmentEnergy += (double) sum * sum;
        peak = juce::jmax (peak, std::abs (l), std::abs (r));
    }

    result.lagSamples = bestLag;
    result.peakDb = peak > 1.0e-6f ? 20.0f * std::log10 (peak) : -120.0f;
    result.correlation = (pulseEnergy > 0.0 && segmentEnergy > 0.0)
                           ? (float) (best / std::sqrt (pulseEnergy * segmentEnergy)) : 0.0f;
    result.found = peak >= detectThreshold && result.correlation >= minCorrelation;
    return result;
}

Status classify (const PulseResult& r)
{
    if (! r.found)
        return Status::noSignal;

    return r.peakDb >= okThresholdDb ? Status::ok : Status::lowLevel;
}

juce::String channelsHint (const DeviceInfo& info, const DeviceProfile& profile)
{
    if (! info.open || (info.activeInputs >= profile.usbInputs && info.activeOutputs >= profile.usbOutputs))
        return {};

    const bool deviceHasEnough = (info.deviceInputs < 0 || info.deviceInputs >= profile.usbInputs)
                              && (info.deviceOutputs < 0 || info.deviceOutputs >= profile.usbOutputs);

    if (deviceHasEnough)
        return "Enable all channels in Settings.";

    const juce::String offered = "The device itself only offers " + juce::String (juce::jmax (0, info.deviceInputs)) + " in / "
                               + juce::String (juce::jmax (0, info.deviceOutputs)) + " out: ";

    if (info.typeName.containsIgnoreCase ("CoreAudio"))
        return offered + "open Audio MIDI Setup (Applications > Utilities), select the " + juce::String (profile.name)
             + ", set its Input and Output format to the multi-channel one, then restart Aravel.";

    return offered + "check that the " + juce::String (profile.name) + " is in its normal audio interface mode (not DAW mode).";
}

std::vector<DeviceCheck> checkDevice (const DeviceInfo& info, const DeviceProfile& profile)
{
    std::vector<DeviceCheck> checks;

    if (! info.open)
    {
        checks.push_back ({ false, "No audio device is open. Choose the " + juce::String (profile.name) + " in Settings." });
        return checks;
    }

    const juce::String modelName (profile.name);                       // "Model 12"

    // All TASCAM Model mixers share one Windows driver ("Model Mixer ASIO"), and any USB audio interface can be used,
    // so the device name is not checked against the model: the device is listed and counts as found.
    checks.push_back ({ true, "Device found: " + info.name + " (" + info.typeName + ")" });

    const bool channelsOk = info.activeInputs >= profile.usbInputs && info.activeOutputs >= profile.usbOutputs;

    checks.push_back ({ channelsOk,
                        channelsOk ? "USB audio mode: multi-channel (" + juce::String (info.activeInputs) + " in / "
                                       + juce::String (info.activeOutputs) + " out)"
                                   : "The device has " + juce::String (info.activeInputs) + " in / " + juce::String (info.activeOutputs)
                                       + " out active; the " + modelName + " needs " + juce::String (profile.usbInputs) + " in / "
                                       + juce::String (profile.usbOutputs) + " out. " + channelsHint (info, profile) });

    const bool rateOk = std::abs (info.sampleRate - 44100.0) < 1.0 || std::abs (info.sampleRate - 48000.0) < 1.0;
    const bool depthOk = info.bitDepth == 0 || info.bitDepth >= 24;   // some drivers do not report a depth

    checks.push_back ({ rateOk && depthOk,
                        rateOk && depthOk ? "Sample rate " + juce::String (info.sampleRate / 1000.0, 1) + " kHz"
                                                + (info.bitDepth > 0 ? " / " + juce::String (info.bitDepth) + "-bit" : juce::String())
                                                + " matches the " + modelName
                                          : "Sample rate " + juce::String (info.sampleRate / 1000.0, 1) + " kHz / "
                                                + juce::String (info.bitDepth) + "-bit: the " + modelName + " runs at 44.1 or 48 kHz, 24-bit" });
    return checks;
}

Report buildReport (const DeviceInfo& info, const std::vector<PulseResult>& perOutput, const DeviceProfile& profile)
{
    Report report;
    report.device = checkDevice (info, profile);

    bool anyFound = false;
    std::vector<int> lags;

    for (const auto& r : perOutput)
    {
        if (r.found)
        {
            anyFound = true;

            if (classify (r) == Status::ok)
                lags.push_back (r.lagSamples);
        }
    }

    report.device.push_back ({ anyFound,
                               anyFound ? "Main-mix return (USB " + profile.getMainLabel() + ") is receiving"
                                        : "Main-mix return (USB " + profile.getMainLabel() + ") received nothing. Put the channels in PC mode, raise their faders and check Main." });

    for (int t = 0; t < profile.mainTrackIndex(); ++t)   // Main has no output, so it is not tested
    {
        const auto& layout = profile.getTrack (t);

        TrackResult tr;
        tr.label = layout.label;
        tr.status = Status::ok;
        tr.peakDb = 0.0f;
        bool first = true;

        for (int c = 0; c < layout.numChannels; ++c)
        {
            const int out = layout.firstUsbOut + c;
            const PulseResult r = juce::isPositiveAndBelow (out, (int) perOutput.size()) ? perOutput[(size_t) out] : PulseResult();
            const auto status = classify (r);

            if (first || r.peakDb < tr.peakDb)
                tr.peakDb = r.peakDb;

            first = false;

            if (status == Status::noSignal || (status == Status::lowLevel && tr.status == Status::ok))
                tr.status = status;
        }

        if (tr.status == Status::noSignal)
            tr.fix = "Set channel " + tr.label + " MODE to PC";
        else if (tr.status == Status::lowLevel)
            tr.fix = "Check channel " + tr.label + " fader and pan";

        if (tr.status == Status::ok)
            ++report.tracksPassed;
        else
            ++report.issues;

        report.tracks.push_back (tr);
    }

    for (const auto& d : report.device)
        if (! d.ok)
            ++report.issues;

    if (! lags.empty())
    {
        std::sort (lags.begin(), lags.end());
        const int median = lags[lags.size() / 2];
        report.latencyKnown = info.sampleRate > 0.0;
        report.latencyMs = report.latencyKnown ? 1000.0 * (double) median / info.sampleRate : 0.0;
    }

    return report;
}

juce::String reportToText (const Report& report)
{
    juce::String text;
    text << "Aravel setup check\n";
    text << (report.issues == 0 ? "No issues found" : juce::String (report.issues) + (report.issues == 1 ? " issue found" : " issues found"))
         << " - " << report.tracksPassed << " of " << (int) report.tracks.size() << " tracks passed the pulse test\n\n";

    text << "Device\n";
    for (const auto& d : report.device)
        text << (d.ok ? "  OK    " : "  FAIL  ") << d.text << "\n";

    text << "\nTrack pulse test\n";
    for (const auto& t : report.tracks)
    {
        const char* result = t.status == Status::ok ? "OK" : (t.status == Status::lowLevel ? "Low level" : "No signal");
        text << "  " << t.label.paddedRight (' ', 6) << juce::String (result).paddedRight (' ', 11)
             << (t.status == Status::noSignal ? juce::String ("None") : juce::String (t.peakDb, 0) + " dB").paddedRight (' ', 9)
             << t.fix << "\n";
    }

    text << "\nLatency\n  ";
    text << (report.latencyKnown ? "Round trip " + juce::String (report.latencyMs, 1) + " ms" : juce::String ("Not measured"));
    text << "\n";
    return text;
}
} // namespace ts9::setupcheck
