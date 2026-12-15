#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <vector>
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "engine/AppPaths.h"
#include "engine/AppSettings.h"
#include "engine/ClipRender.h"
#include "engine/DeviceProfile.h"
#include "engine/MixdownExport.h"
#include "engine/RecordSafety.h"
#include "engine/SetupCheck.h"
#include "engine/WavWriter.h"
#include "engine/CaptureEngine.h"
#include "engine/PlaybackEngine.h"
#include "engine/MonitorLink.h"
#include "project/Project.h"
#include "project/ProjectFile.h"
#include "project/StripPreset.h"
#include "project/SongTemplate.h"
#include "project/ClipEdit.h"
#include "project/ClipFade.h"
#include "project/EditHistory.h"
#include "project/LivePeaks.h"
#include "project/WaveformPeaks.h"
#include "project/Tempo.h"
#include "project/ViewMath.h"
#include "dsp/ChannelStrip.h"
#include "dsp/Compressor.h"
#include "dsp/FiveBandEq.h"
#include "dsp/GateExpander.h"
#include "dsp/Limiter.h"
#include "dsp/TapeSaturation.h"
#include "transport/InternalTransport.h"

using namespace ts9;

struct DeviceProfileTests : public juce::UnitTest
{
    DeviceProfileTests() : juce::UnitTest ("DeviceProfile", "ts9") {}

    void runTest() override
    {
        const auto& m12 = DeviceProfile::get (Model::model12);
        const auto& m16 = DeviceProfile::get (Model::model16);
        const auto& m24 = DeviceProfile::get (Model::model24);

        beginTest ("USB channel counts and track counts of the three models");
        expectEquals (m12.usbInputs, 12);
        expectEquals (m12.usbOutputs, 10);
        expectEquals (m12.numTracks, 9);
        expectEquals (m16.usbInputs, 16);
        expectEquals (m16.usbOutputs, 14);
        expectEquals (m16.numTracks, 12);
        expectEquals (m24.usbInputs, 24);
        expectEquals (m24.usbOutputs, 22);
        expectEquals (m24.numTracks, 18);
        expect (m24.usbInputs <= DeviceProfile::maxUsbInputs && m24.usbOutputs <= DeviceProfile::maxUsbOutputs);
        expect (m24.getMonitorChannel (1) + 2 <= DeviceProfile::maxDeviceOutputs);   // the app opens a monitor pair on every model
        expect (m24.numTracks <= DeviceProfile::maxTracks);

        beginTest ("Model 12: tracks 1 to 6 are mono and use the matching USB channel in and out");
        for (int i = 0; i < 6; ++i)
        {
            const auto& t = m12.getTrack (i);
            expectEquals (t.numChannels, 1);
            expectEquals (t.firstUsbIn, i);
            expectEquals (t.firstUsbOut, i);
            expect (! t.isMain);
        }

        beginTest ("Model 12: 7/8 and 9/10 are stereo pairs");
        expectEquals (m12.getTrack (6).numChannels, 2);
        expectEquals (m12.getTrack (6).firstUsbIn, 6);
        expectEquals (m12.getTrack (6).firstUsbOut, 6);
        expectEquals (m12.getTrack (7).numChannels, 2);
        expectEquals (m12.getTrack (7).firstUsbIn, 8);
        expectEquals (m12.getTrack (7).firstUsbOut, 8);

        beginTest ("every model: Main is the last track, a stereo mix on the last two USB inputs, with no output");
        for (const auto* profile : { &m12, &m16, &m24 })
        {
            const auto& m = profile->getTrack (profile->mainTrackIndex());
            expect (m.isMain);
            expectEquals (m.numChannels, 2);
            expectEquals (m.firstUsbIn, profile->usbInputs - 2);
            expectEquals (m.firstUsbOut, -1);
            expectEquals (profile->mainTrackIndex(), profile->numTracks - 1);
            expectEquals (profile->numPlayableTracks(), profile->mainTrackIndex());
        }

        beginTest ("every model: the tracks use every USB input and output channel exactly once");
        for (const auto* profile : { &m12, &m16, &m24 })
        {
            int ins = 0, outs = 0, next = 0;

            for (int i = 0; i < profile->numTracks; ++i)
            {
                const auto& t = profile->getTrack (i);
                expectEquals (t.firstUsbIn, next);   // no gaps, no overlaps
                next += t.numChannels;
                ins += t.numChannels;

                if (t.firstUsbOut >= 0)
                {
                    expectEquals (t.firstUsbOut, t.firstUsbIn);   // the return is on the same number as the input
                    outs += t.numChannels;
                }
            }

            expectEquals (ins, profile->usbInputs);
            expectEquals (outs, profile->usbOutputs);
        }

        beginTest ("Model 16: 1-8 mono, 9/10, 11/12 and 13/14 stereo, Main 15/16");
        for (int i = 0; i < 8; ++i)
            expectEquals (m16.getTrack (i).numChannels, 1);
        for (int i = 8; i < 11; ++i)
            expectEquals (m16.getTrack (i).numChannels, 2);
        expectEquals (juce::String (m16.getTrack (8).label), juce::String ("9/10"));
        expectEquals (m16.getTrack (10).firstUsbIn, 12);
        expectEquals (juce::String (m16.getTrack (11).label), juce::String ("Main"));
        expectEquals (juce::String (m16.getTrack (11).fileStem), juce::String ("main-15-16"));
        expectEquals (m16.getMainLabel(), juce::String ("15/16"));

        beginTest ("Model 24: 1-12 mono, 13/14 to 21/22 stereo, Main 23/24");
        for (int i = 0; i < 12; ++i)
            expectEquals (m24.getTrack (i).numChannels, 1);
        for (int i = 12; i < 17; ++i)
            expectEquals (m24.getTrack (i).numChannels, 2);
        expectEquals (juce::String (m24.getTrack (12).label), juce::String ("13/14"));
        expectEquals (m24.getTrack (16).firstUsbIn, 20);
        expectEquals (juce::String (m24.getTrack (17).fileStem), juce::String ("main-23-24"));
        expectEquals (m24.getMainLabel(), juce::String ("23/24"));
        expectEquals (m12.getMainLabel(), juce::String ("11/12"));

        beginTest ("labels, file names and default names");
        expectEquals (juce::String (m12.getTrack (0).label), juce::String ("1"));
        expectEquals (juce::String (m12.getTrack (6).label), juce::String ("7/8"));
        expectEquals (juce::String (m12.getTrack (7).label), juce::String ("9/10"));
        expectEquals (juce::String (m12.getTrack (8).label), juce::String ("Main"));
        expectEquals (juce::String (m12.getTrack (0).fileStem), juce::String ("track-01"));
        expectEquals (juce::String (m12.getTrack (6).fileStem), juce::String ("track-07-08"));
        expectEquals (juce::String (m12.getTrack (8).fileStem), juce::String ("main-11-12"));
        expectEquals (m12.getDefaultTrackName (2), juce::String ("Track 3"));
        expectEquals (m12.getDefaultTrackName (7), juce::String ("Track 9/10"));
        expectEquals (m12.getDefaultTrackName (8), juce::String ("Main"));
        expectEquals (m24.getDefaultTrackName (11), juce::String ("Track 12"));

        beginTest ("the Main output choices are none plus every stereo pair of the model's USB outputs");
        expectEquals (m12.getNumMainOutputChoices(), 6);                    // none, 1/2, 3/4, 5/6, 7/8, 9/10
        expectEquals (m16.getNumMainOutputChoices(), 8);
        expectEquals (m24.getNumMainOutputChoices(), 12);
        expectEquals (m24.getNumMainOutputChoices(), DeviceProfile::maxMainOutputChoices);
        expectEquals (m12.getMainOutputChannel (0), -1);
        expectEquals (m12.getMainOutputChannel (1), 0);
        expectEquals (m12.getMainOutputChannel (2), 2);
        expectEquals (m12.getMainOutputChannel (4), 6);
        expectEquals (m12.getMainOutputChannel (5), 8);
        expectEquals (m12.getMainOutputChannel (6), -1);                    // there is no such pair
        expectEquals (m16.getMainOutputChannel (1), 0);
        expectEquals (m16.getMainOutputChannel (7), 12);
        expectEquals (m24.getMainOutputChannel (11), 20);
        expectEquals (m24.getMainOutputChannel (12), -1);
        expectEquals (m12.getMainOutputLabel (0), juce::String ("None"));
        expectEquals (m12.getMainOutputLabel (1), juce::String ("USB 1/2"));
        expectEquals (m12.getMainOutputLabel (5), juce::String ("USB 9/10"));
        expectEquals (m24.getMainOutputLabel (7), juce::String ("USB 13/14"));
        expectEquals (m24.getMainOutputLabel (11), juce::String ("USB 21/22"));
        expectEquals (m12.clampMainOutputChoice (9), 5);
        expectEquals (m16.clampMainOutputChoice (-1), 0);

        beginTest ("the tracks that use a channel of Main's listening pair are the ones switched off");
        expect (! mainPairUsesOutputs (-1, 0, 1));                          // Main has no listening pair
        expect (! mainPairUsesOutputs (0, -1, 2));                          // a track without a USB output
        expect (mainPairUsesOutputs (0, 0, 1));                             // mono tracks 1 and 2 are on USB 1/2
        expect (mainPairUsesOutputs (0, 1, 1));
        expect (! mainPairUsesOutputs (0, 2, 1));
        expect (mainPairUsesOutputs (6, 6, 2));                             // the stereo track 7/8 is on USB 7/8
        expect (! mainPairUsesOutputs (6, 5, 1));
        expect (mainPairUsesOutputs (6, 7, 1));
        expect (! mainPairUsesOutputs (6, 8, 2));
        expect (mainPairUsesOutputs (8, 8, 2));

        beginTest ("an audio interface with fewer channels: the first tracks work, the rest are off");
        {
            // 8 in / 8 out on a Model 12: tracks 1 to 6 and 7/8.
            for (int i = 0; i < 7; ++i)
                expect (m12.isTrackAvailable (i, 8, 8));
            expect (! m12.isTrackAvailable (7, 8, 8));   // 9/10
            expect (! m12.isTrackAvailable (8, 8, 8));   // Main (inputs 11/12)

            // The full Model 12 interface (12 in / 10 out) has everything.
            for (int i = 0; i < m12.numTracks; ++i)
                expect (m12.isTrackAvailable (i, 12, 10));

            // Inputs are enough for Main, but a stereo pair also needs its outputs.
            expect (m12.isTrackAvailable (8, 12, 4));
            expect (! m12.isTrackAvailable (6, 12, 6));   // 7/8 needs outputs 7/8
            expect (m12.isTrackAvailable (5, 12, 6));     // track 6 only needs output 6

            // A Model 24 on a 16 in / 16 out device: tracks 1 to 12 and 13/14, 15/16.
            int usable = 0;
            for (int i = 0; i < m24.numTracks; ++i)
                if (m24.isTrackAvailable (i, 16, 16))
                    ++usable;
            expectEquals (usable, 14);
        }

        beginTest ("a project switches off the tracks the audio device cannot reach");
        {
            Project p;
            p.getTrack (7).recordArmed = true;
            p.getTrack (1).recordArmed = true;

            expect (p.applyDeviceChannels (8, 8));
            expect (p.getTrack (1).available && p.getTrack (1).recordArmed);
            expect (! p.getTrack (7).available);
            expect (! p.getTrack (7).recordArmed);     // disarmed
            expect (! p.getTrack (8).available);
            expectEquals (p.getNumUnavailableTracks(), 2);
            expect (! p.applyDeviceChannels (8, 8));   // nothing changed

            expect (p.applyDeviceChannels (1000, 1000));   // no device open, or a full one
            expectEquals (p.getNumUnavailableTracks(), 0);
        }

        beginTest ("model keys");
        {
            Model m = Model::model12;
            expect (DeviceProfile::fromKey ("model16", m));
            expect (m == Model::model16);
            expect (DeviceProfile::fromKey ("model24", m));
            expect (m == Model::model24);
            expect (! DeviceProfile::fromKey ("model99", m));
            expect (! DeviceProfile::fromKey ("", m));
        }
    }
};

struct RecordSafetyTests : public juce::UnitTest
{
    RecordSafetyTests() : juce::UnitTest ("RecordSafety", "ts9") {}

    void runTest() override
    {
        using namespace recordsafety;

        beginTest ("24-bit WAV needs 3 bytes per sample and channel");
        expectWithinAbsoluteError (bytesPerSecond (1, 48000.0), 144000.0, 1.0e-9);
        expectWithinAbsoluteError (bytesPerSecond (2, 48000.0), 288000.0, 1.0e-9);
        expectWithinAbsoluteError (bytesPerSecond (0, 48000.0), 0.0, 1.0e-9);

        beginTest ("time left from the free space");
        expectWithinAbsoluteError (secondsLeft ((juce::int64) 288000 * 60, 2, 48000.0), 60.0, 1.0e-6);
        expectWithinAbsoluteError (secondsLeft ((juce::int64) 144000 * 600, 8, 48000.0), 75.0, 1.0e-6);
        expect (secondsLeft (1000000, 0, 48000.0) < 0.0);          // nothing armed: no time to show
        expectWithinAbsoluteError (secondsLeft (-5, 2, 48000.0), 0.0, 1.0e-9);

        beginTest ("warning levels");
        expect (classify (-1.0) == DiskLevel::ok);
        expect (classify (3600.0) == DiskLevel::ok);
        expect (classify (599.0) == DiskLevel::low);
        expect (classify (119.0) == DiskLevel::critical);
        expect (classify (0.0) == DiskLevel::critical);

        beginTest ("durations and sizes read well");
        expectEquals (formatDuration (45.4), juce::String ("45 s"));
        expectEquals (formatDuration (14 * 60 + 30), juce::String ("14 min"));
        expectEquals (formatDuration (2 * 3600 + 14 * 60 + 5), juce::String ("2 h 14 min"));
        expectEquals (formatDuration (200 * 3600), juce::String ("more than 99 h"));
        expectEquals (formatBytes ((juce::int64) 850 * 1024 * 1024), juce::String ("850 MB"));
        expectEquals (formatBytes ((juce::int64) (12.34 * 1024.0 * 1024.0 * 1024.0)), juce::String ("12.3 GB"));
    }
};

struct SetupCheckTests : public juce::UnitTest
{
    SetupCheckTests() : juce::UnitTest ("SetupCheck", "ts9") {}

    /** A recording of Main: silence, then the pulse (scaled) starting at `delay`. */
    static std::vector<float> recordingOf (const std::vector<float>& pulse, int length, int delay, float scale)
    {
        std::vector<float> rec ((size_t) length, 0.0f);
        for (size_t i = 0; i < pulse.size(); ++i)
            rec[(size_t) delay + i] = pulse[i] * scale;
        return rec;
    }

    void runTest() override
    {
        const auto pulse = setupcheck::makePulse (48000.0);

        beginTest ("the pulse is a 20 ms sweep at -12 dBFS");
        expectEquals ((int) pulse.size(), 960);
        float peak = 0.0f;
        for (float v : pulse)
            peak = juce::jmax (peak, std::abs (v));
        expect (peak <= setupcheck::pulseAmplitude + 1.0e-6f);
        expect (peak > 0.2f);
        expectWithinAbsoluteError (pulse.front(), 0.0f, 0.01f);   // fades in and out, so no clicks
        expectWithinAbsoluteError (pulse.back(), 0.0f, 0.01f);

        beginTest ("the delay of the pulse is found to the sample");
        {
            const auto left = recordingOf (pulse, 24000, 150, 0.1f);
            const std::vector<float> silence (24000, 0.0f);
            const auto r = setupcheck::analysePulse (pulse, left, silence);
            expect (r.found);
            expectEquals (r.lagSamples, 150);
            expect (r.correlation > 0.9f);
            expectWithinAbsoluteError (r.peakDb, 20.0f * std::log10 (peak * 0.1f), 0.2f);
            expect (setupcheck::classify (r) == setupcheck::Status::ok);
        }

        beginTest ("the right channel counts too");
        {
            const std::vector<float> silence (24000, 0.0f);
            const auto right = recordingOf (pulse, 24000, 700, 0.1f);
            const auto r = setupcheck::analysePulse (pulse, silence, right);
            expect (r.found);
            expectEquals (r.lagSamples, 700);
        }

        beginTest ("a faint pulse is low level, no pulse is no signal");
        {
            const std::vector<float> silence (24000, 0.0f);

            const auto faint = recordingOf (pulse, 24000, 300, 0.004f);   // about -60 dBFS
            const auto low = setupcheck::analysePulse (pulse, faint, silence);
            expect (low.found);
            expect (setupcheck::classify (low) == setupcheck::Status::lowLevel);

            juce::Random random (42);
            std::vector<float> noise (24000);
            for (auto& v : noise)
                v = (random.nextFloat() - 0.5f) * 0.0004f;                 // far below the detection level

            const auto none = setupcheck::analysePulse (pulse, noise, silence);
            expect (! none.found);
            expect (setupcheck::classify (none) == setupcheck::Status::noSignal);
            expect (! setupcheck::analysePulse (pulse, silence, silence).found);
        }

        beginTest ("device checks: a good Model 12");
        {
            DeviceInfo info;
            info.open = true;
            info.name = "Model 12";
            info.typeName = "ASIO";
            info.activeInputs = 12;
            info.activeOutputs = 10;
            info.sampleRate = 48000.0;
            info.bitDepth = 24;

            for (const auto& c : setupcheck::checkDevice (info))
                expect (c.ok);
        }

        beginTest ("device checks: any device name is accepted; missing channels and an odd sample rate are not");
        {
            DeviceInfo info;
            info.open = true;
            info.name = "Model Mixer ASIO";   // the driver of every Model mixer, whichever model is connected
            info.typeName = "ASIO";
            info.activeInputs = 12;
            info.activeOutputs = 10;
            info.sampleRate = 48000.0;
            info.bitDepth = 24;

            for (const auto& c : setupcheck::checkDevice (info))
                expect (c.ok);

            info.name = "Speakers";
            info.typeName = "ALSA";
            info.activeInputs = 2;
            info.activeOutputs = 2;
            info.sampleRate = 96000.0;

            const auto checks = setupcheck::checkDevice (info);
            expectEquals ((int) checks.size(), 3);
            expect (checks[0].ok);   // the name is not checked
            expect (! checks[1].ok);
            expect (! checks[2].ok);

            expectEquals ((int) setupcheck::checkDevice (DeviceInfo()).size(), 1);
            expect (! setupcheck::checkDevice (DeviceInfo()).front().ok);
        }

        beginTest ("channels hint: enable them in Settings, or fix the device's own format");
        {
            DeviceInfo info;
            info.open = true;
            info.name = "Model 12";
            info.typeName = "CoreAudio";
            info.activeInputs = 12;
            info.activeOutputs = 10;
            info.deviceInputs = 12;
            info.deviceOutputs = 10;
            expect (setupcheck::channelsHint (info).isEmpty());

            info.activeInputs = 2;          // the device has them, they are just not enabled
            info.activeOutputs = 2;
            expect (setupcheck::channelsHint (info).contains ("Enable all channels in Settings"));

            info.deviceInputs = 2;          // macOS sees a 2-channel device: Audio MIDI Setup format
            info.deviceOutputs = 2;
            expect (setupcheck::channelsHint (info).contains ("Audio MIDI Setup"));
            expect (! setupcheck::checkDevice (info)[1].ok);
            expect (setupcheck::checkDevice (info)[1].text.contains ("Audio MIDI Setup"));

            info.typeName = "ASIO";         // not macOS: no Audio MIDI Setup, point at the mixer mode
            expect (! setupcheck::channelsHint (info).contains ("Audio MIDI Setup"));
            expect (setupcheck::channelsHint (info).contains ("DAW mode"));

            info.deviceInputs = -1;         // unknown device channels: the old advice
            info.deviceOutputs = -1;
            expect (setupcheck::channelsHint (info).contains ("Enable all channels in Settings"));
        }

        beginTest ("the report names the track to fix and measures the latency");
        {
            DeviceInfo info;
            info.open = true;
            info.name = "Model 12";
            info.activeInputs = 12;
            info.activeOutputs = 10;
            info.sampleRate = 48000.0;
            info.bitDepth = 24;

            std::vector<setupcheck::PulseResult> results (10);

            for (auto& r : results)
            {
                r.found = true;
                r.lagSamples = 150;            // 3.125 ms at 48 kHz
                r.peakDb = -18.0f;
                r.correlation = 0.95f;
            }

            results[3] = {};                   // USB output 4: nothing arrives (the channel is not in PC mode)
            results[7].peakDb = -49.0f;        // USB output 8 is the right half of the 7/8 pair: very quiet

            const auto report = setupcheck::buildReport (info, results);

            expectEquals ((int) report.tracks.size(), 8);          // Main has no output, so it is not tested
            expectEquals (report.tracksPassed, 6);
            expectEquals (report.issues, 2);

            expectEquals (report.tracks[3].label, juce::String ("4"));
            expect (report.tracks[3].status == setupcheck::Status::noSignal);
            expectEquals (report.tracks[3].fix, juce::String ("Set channel 4 MODE to PC"));

            expectEquals (report.tracks[6].label, juce::String ("7/8"));
            expect (report.tracks[6].status == setupcheck::Status::lowLevel);
            expectEquals (report.tracks[6].fix, juce::String ("Check channel 7/8 fader and pan"));
            expectWithinAbsoluteError (report.tracks[6].peakDb, -49.0f, 0.01f);   // the worse of its two channels

            expect (report.tracks[7].status == setupcheck::Status::ok);

            expect (report.latencyKnown);
            expectWithinAbsoluteError (report.latencyMs, 3.125, 1.0e-6);

            const auto text = setupcheck::reportToText (report);
            expect (text.contains ("2 issues found"));
            expect (text.contains ("Set channel 4 MODE to PC"));
            expect (text.contains ("3.1 ms"));
        }

        beginTest ("nothing received on Main is reported once, with no latency");
        {
            DeviceInfo info;
            info.open = true;
            info.name = "Model 12";
            info.activeInputs = 12;
            info.activeOutputs = 10;
            info.sampleRate = 48000.0;
            info.bitDepth = 24;

            const auto report = setupcheck::buildReport (info, std::vector<setupcheck::PulseResult> (10));
            expect (! report.latencyKnown);
            expectEquals (report.tracksPassed, 0);
            expect (! report.device.back().ok);   // "Main-mix return received nothing"
            expectEquals (report.issues, 8 + 1);
        }
    }
};

struct MonitorLinkTests : public juce::UnitTest
{
    MonitorLinkTests() : juce::UnitTest ("MonitorLink", "ts9") {}

    struct Setup
    {
        double sourceRate = 48000.0, sinkRate = 48000.0;
        double drift = 0.0;                  // the source's clock runs this much faster than the sink's
        int sourceBlock = 512, sinkBlock = 512;
        double jitter = 0.0;                 // seconds: each callback is late by up to this much
        double seconds = 60.0;
        double stallAt = -1.0, stallFor = 0.0;   // the source stands still
    };

    struct Result
    {
        std::vector<float> left, right;
        int underruns = 0;
        double ppm = 0.0, latencyMs = 0.0;
    };

    /** Two simulated devices with their own clocks. Left: a 1 kHz sine (amplitude 0.5), right: a constant 0.25. */
    static Result simulate (MonitorLink& link, const Setup& s)
    {
        Result r;
        link.prepare (s.sourceRate, s.sinkRate);

        juce::Random random (1234);
        std::vector<float> inL ((size_t) s.sourceBlock), inR ((size_t) s.sourceBlock, 0.25f);
        std::vector<float> outL ((size_t) s.sinkBlock), outR ((size_t) s.sinkBlock);
        juce::int64 produced = 0, consumed = 0;
        double offset = 0.0;
        const double start = 5000.0;         // a computer that has been on for a while

        for (;;)
        {
            const double sourceDue = (double) (produced + s.sourceBlock) / (s.sourceRate * (1.0 + s.drift)) + offset;
            const double sinkDue = (double) consumed / s.sinkRate + 0.0037;

            if (juce::jmin (sourceDue, sinkDue) > s.seconds)
                break;

            if (sourceDue <= sinkDue)
            {
                for (int i = 0; i < s.sourceBlock; ++i)
                    inL[(size_t) i] = (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0
                                                                 * std::fmod ((double) (produced + i) / s.sourceRate, 1.0)));

                link.push (inL.data(), inR.data(), s.sourceBlock, start + sourceDue + s.jitter * random.nextDouble());
                produced += s.sourceBlock;

                if (s.stallAt >= 0.0 && offset == 0.0 && sourceDue >= s.stallAt)
                    offset = s.stallFor;
            }
            else
            {
                link.pull (outL.data(), outR.data(), s.sinkBlock, start + sinkDue + s.jitter * random.nextDouble());
                r.left.insert (r.left.end(), outL.begin(), outL.end());
                r.right.insert (r.right.end(), outR.begin(), outR.end());
                consumed += s.sinkBlock;
            }
        }

        r.underruns = link.getUnderrunCount();
        r.ppm = link.getCorrectionPpm();
        r.latencyMs = link.getLatencyMs();
        return r;
    }

    /** How far the signal is from a pure sine (noise and distortion, dB below the sine), over 0.1 s. */
    static double residualDb (const std::vector<float>& v, int from, double rate, double expectedHz)
    {
        const int n = (int) (rate * 0.1);
        double best = 0.0;

        for (int step = -40; step <= 40; ++step)     // the pitch follows the correction: find it
        {
            const double w = juce::MathConstants<double>::twoPi * expectedHz * (1.0 + step * 10.0e-6) / rate;
            double ss = 0, cc = 0, sc = 0, sx = 0, cx = 0, xx = 0;

            for (int i = 0; i < n; ++i)
            {
                const double s = std::sin (w * i), c = std::cos (w * i), x = v[(size_t) (from + i)];
                ss += s * s; cc += c * c; sc += s * c; sx += s * x; cx += c * x; xx += x * x;
            }

            const double det = ss * cc - sc * sc;
            const double a = (sx * cc - cx * sc) / det, b = (cx * ss - sx * sc) / det;
            const double residual = juce::jmax (1.0e-20, xx - a * sx - b * cx);
            best = juce::jmax (best, 10.0 * std::log10 (xx / residual));
        }

        return best;
    }

    void expectClean (const Result& r, const Setup& s, double minimumDb = 60.0)
    {
        const int from = (int) (s.sinkRate * 1.0);   // playing steadily after a second

        expectEquals (r.underruns, 0);

        // The constant on the right shows every gap and every click; the sine on the left shows every jump in time.
        float low = 1.0f, high = -1.0f, largestStep = 0.0f;

        for (size_t i = (size_t) from; i < r.right.size(); ++i)
        {
            low = juce::jmin (low, r.right[i]);
            high = juce::jmax (high, r.right[i]);
            largestStep = juce::jmax (largestStep, std::abs (r.left[i] - r.left[i - 1]));
        }

        expectWithinAbsoluteError (low, 0.25f, 1.0e-5f);
        expectWithinAbsoluteError (high, 0.25f, 1.0e-5f);
        expect (largestStep <= (float) (0.5 * juce::MathConstants<double>::twoPi * 1000.0 / s.sinkRate) * 1.01f);

        const double last = (double) r.left.size() - s.sinkRate * 0.2;
        expectGreaterThan (residualDb (r.left, (int) last, s.sinkRate, 1000.0), minimumDb);
    }

    void runTest() override
    {
        auto link = std::make_unique<MonitorLink>();

        beginTest ("equal clocks: the signal comes through clean, a short moment later");
        {
            Setup s;
            const auto r = simulate (*link, s);
            expectClean (r, s, 90.0);
            expectLessThan (std::abs (r.ppm), 1.0);
            expectGreaterThan (r.latencyMs, 20.0);
            expectLessThan (r.latencyMs, 30.0);                        // 512 + 512 samples and 5 ms
        }

        beginTest ("clocks that drift apart for 20 minutes: no gap, and the correction finds the difference");
        {
            for (const double drift : { 200.0e-6, -200.0e-6 })         // far more than real devices: 14 000 samples in all
            {
                Setup s;
                s.drift = drift;
                s.seconds = 1200.0;
                s.sinkBlock = 480;
                const auto r = simulate (*link, s);
                expectClean (r, s);
                expectWithinAbsoluteError (r.ppm, drift * 1.0e6, 10.0);
            }
        }

        beginTest ("different sample rates and block sizes, callbacks up to 2 ms late");
        {
            for (const double source : { 44100.0, 48000.0 })
                for (const double sink : { 44100.0, 48000.0, 96000.0 })
                    for (const int block : { 64, 441, 1024 })
                    {
                        Setup s;
                        s.sourceRate = source;
                        s.sinkRate = sink;
                        s.sourceBlock = 256;
                        s.sinkBlock = block;
                        s.drift = 50.0e-6;
                        s.jitter = 0.002;
                        s.seconds = 60.0;
                        expectClean (simulate (*link, s), s, 50.0);
                    }
        }

        beginTest ("the source stops and comes back: silence without a click, then sound again");
        {
            Setup s;
            s.seconds = 20.0;
            s.stallAt = 8.0;
            s.stallFor = 3.0;
            const auto r = simulate (*link, s);

            expectEquals (r.right[(size_t) (10.0 * 48000.0)], 0.0f);
            expectWithinAbsoluteError (r.right[(size_t) (7.5 * 48000.0)], 0.25f, 1.0e-5f);
            expectWithinAbsoluteError (r.right[(size_t) (12.0 * 48000.0)], 0.25f, 1.0e-5f);

            float largestStep = 0.0f;
            for (size_t i = 1; i < r.right.size(); ++i)
                largestStep = juce::jmax (largestStep, std::abs (r.right[i] - r.right[i - 1]));

            expectLessThan (largestStep, 0.25f / 200.0f);              // faded over about 5 ms
        }

        beginTest ("nobody pulls for a long time: the first sound afterwards is new, not old");
        {
            link->prepare (48000.0, 48000.0);
            std::vector<float> oldSound (512, 0.9f), newSound (512, 0.1f), l (512), r (512);
            double now = 100.0;

            for (int i = 0; i < 1000; ++i, now += 512.0 / 48000.0)     // 10 s: far more than the buffer holds
                link->push (oldSound.data(), oldSound.data(), 512, now);

            float peak = 0.0f;
            for (int i = 0; i < 100; ++i, now += 512.0 / 48000.0)
            {
                link->pull (l.data(), r.data(), 512, now);
                link->push (newSound.data(), newSound.data(), 512, now + 0.001);
                for (const float v : l) peak = juce::jmax (peak, v);
            }

            expectWithinAbsoluteError (l[511], 0.1f, 1.0e-5f);
            expectLessThan (peak, 0.11f);
        }
    }
};

static MonitorLinkTests monitorLinkTests;

struct AppSettingsTests : public juce::UnitTest
{
    AppSettingsTests() : juce::UnitTest ("AppSettings", "ts9") {}

    void runTest() override
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("ts9_settings_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        dir.createDirectory();
        const auto file = dir.getChildFile ("settings.xml");

        beginTest ("defaults");
        {
            AppSettings s (file);
            expect (s.getShowMainTrack());
            expectEquals (s.getMainOutput (Model::model12), 0);
            expect (s.getLastModel() == Model::model12);
            expect (s.getLatencyAuto());
            expect (s.getShowMeters());
            expect (s.getShowClipIndicators());
            expectEquals (s.getPreRollBars(), 2);                      // 2 bars by default
            expectWithinAbsoluteError (s.getLatencyMs(), 0.0, 1.0e-9);
            expect (s.getAudioDeviceState() == nullptr);
            expectEquals (s.getMonitorOutput(), 0);
            expect (s.getMonitorDevice().isEmpty());
            expectWithinAbsoluteError (s.getMonitorLevelDb(), -6.0, 1.0e-9);
        }

        beginTest ("the monitor output and level are kept");
        {
            const auto monitorFile = dir.getChildFile ("monitor.xml");
            {
                AppSettings s (monitorFile);
                s.setMonitorOutput (1);
                s.setMonitorDevice (juce::String::fromUTF8 ("Haut-parleurs \xc3\xa9"));
                s.setMonitorLevelDb (-12.5);
                s.save();
            }

            AppSettings s (monitorFile);
            expectEquals (s.getMonitorOutput(), 1);
            expectEquals (s.getMonitorDevice(), juce::String::fromUTF8 ("Haut-parleurs \xc3\xa9"));
            expectWithinAbsoluteError (s.getMonitorLevelDb(), -12.5, 1.0e-9);
        }

        beginTest ("values are kept between runs");
        {
            {
                AppSettings s (file);
                s.setShowMainTrack (false);
                s.setMainOutput (Model::model12, 2);
                s.setMainOutput (Model::model24, 4);
                s.setLastModel (Model::model16);
                s.setMeasuredLatencyMs (3.1);
                s.setManualLatencyMs (7.5);
                s.setShowMeters (false);
                s.setShowClipIndicators (false);
                s.setPreRollBars (8);

                juce::XmlElement device ("DEVICESETUP");
                device.setAttribute ("deviceType", "ASIO");
                device.setAttribute ("audioOutputDeviceName", "Model 12");
                s.setAudioDeviceState (&device);
                s.save();
            }

            AppSettings s (file);
            expect (! s.getShowMainTrack());
            expect (! s.getShowMeters());
            expect (! s.getShowClipIndicators());
            expectEquals (s.getPreRollBars(), 8);
            expectEquals (s.getMainOutput (Model::model12), 2);
            expectEquals (s.getMainOutput (Model::model24), 4);
            expectEquals (s.getMainOutput (Model::model16), 0);   // each model keeps its own choice
            expect (s.getLastModel() == Model::model16);
            expectWithinAbsoluteError (s.getMeasuredLatencyMs(), 3.1, 1.0e-9);
            expectWithinAbsoluteError (s.getLatencyMs(), 3.1, 1.0e-9);       // auto: the measured value

            s.setLatencyAuto (false);
            expectWithinAbsoluteError (s.getLatencyMs(), 7.5, 1.0e-9);       // manual: the typed value

            const auto state = s.getAudioDeviceState();
            expect (state != nullptr);
            if (state != nullptr)
                expectEquals (state->getStringAttribute ("audioOutputDeviceName"), juce::String ("Model 12"));
        }

        beginTest ("values are limited to a sensible range");
        {
            AppSettings s (file);
            s.setPreRollBars (3);                       // not one of None / 1 / 2 / 4 / 8 bars: ignored
            expectEquals (s.getPreRollBars(), 8);
            for (int bars : { 0, 1, 2, 4, 8 })
            {
                s.setPreRollBars (bars);
                expectEquals (s.getPreRollBars(), bars);
            }

            s.setMainOutput (Model::model12, 9);
            expectEquals (s.getMainOutput (Model::model12), 5);
            s.setMainOutput (Model::model16, 9);
            expectEquals (s.getMainOutput (Model::model16), 7);
            s.setManualLatencyMs (-4.0);
            expectWithinAbsoluteError (s.getManualLatencyMs(), 0.0, 1.0e-9);
            s.setManualLatencyMs (5000.0);
            expectWithinAbsoluteError (s.getManualLatencyMs(), AppSettings::maxLatencyMs, 1.0e-9);
        }

        beginTest ("a last project path from the old folder layout is dropped once");
        {
            const auto oldFile = dir.getChildFile ("layout").getChildFile ("settings.xml");
            expect (oldFile.getParentDirectory().createDirectory().wasOk());
            expect (oldFile.replaceWithText ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<PROPERTIES>\n"
                                              "  <VALUE name=\"lastProjectFolder\" val=\"/old/Aravel-12/Projects/x\"/>\n"
                                              "  <VALUE name=\"autosaveMinutes\" val=\"5\"/>\n</PROPERTIES>\n"));
            {
                AppSettings s (oldFile);
                expectEquals (s.getLastProjectFolder(), juce::String());   // the old path is gone
                expectEquals (s.getAutosaveMinutes(), 5);                  // everything else is kept
                s.setLastProjectFolder ("/new/Aravel/Song/y");
            }
            {
                AppSettings s (oldFile);
                expectEquals (s.getLastProjectFolder(), juce::String ("/new/Aravel/Song/y"));   // a new path stays
            }
        }

        beginTest ("autosave interval");
        {
            {
                AppSettings s (file);
                expectEquals (s.getAutosaveMinutes(), 2);   // every 2 minutes by default
                s.setAutosaveMinutes (7);                   // not one of Off / 1 / 2 / 5 / 10: ignored
                expectEquals (s.getAutosaveMinutes(), 2);

                for (int minutes : { 0, 1, 5, 10, 2 })
                {
                    s.setAutosaveMinutes (minutes);
                    expectEquals (s.getAutosaveMinutes(), minutes);
                }

                s.setAutosaveMinutes (0);                   // off
            }
            {
                AppSettings s (file);
                expectEquals (s.getAutosaveMinutes(), 0);   // kept between runs
            }
        }

        dir.deleteRecursively();
    }
};

struct ViewMathTests : public juce::UnitTest
{
    ViewMathTests() : juce::UnitTest ("ViewMath", "ts9") {}

    void runTest() override
    {
        using namespace viewmath;

        beginTest ("zoom is limited and shown as a percentage of the default");
        expectWithinAbsoluteError (clampZoom (0.1), minPixelsPerSecond, 1.0e-9);
        expectWithinAbsoluteError (clampZoom (9999.0), maxPixelsPerSecond, 1.0e-9);
        expectWithinAbsoluteError (clampZoom (60.0), 60.0, 1.0e-9);
        expectWithinAbsoluteError (zoomPercent (defaultPixelsPerSecond), 100.0, 1.0e-9);
        expectWithinAbsoluteError (zoomPercent (60.0), 200.0, 1.0e-9);

        beginTest ("zooming keeps the time under the anchor where it is");
        {
            // 30 px/s, scrolled 300 px, anchor 200 px from the left edge: the time under it is (300 + 200) / 30 s.
            const double oldPps = 30.0, newPps = 90.0, scroll = 300.0, anchor = 200.0;
            const double seconds = (scroll + anchor) / oldPps;
            const double newScroll = scrollAfterZoom (scroll, anchor, oldPps, newPps);
            expectWithinAbsoluteError (newScroll + anchor, seconds * newPps, 1.0e-9);     // still under the anchor

            expectWithinAbsoluteError (scrollAfterZoom (0.0, 0.0, 30.0, 60.0), 0.0, 1.0e-9);   // the start stays at the start
            expectWithinAbsoluteError (scrollAfterZoom (0.0, 100.0, 60.0, 30.0), 0.0, 1.0e-9); // zooming out never scrolls before 0
        }

        beginTest ("bar marks are at least 40 pixels apart, and zoomed in every bar is marked");
        {
            expectEquals (barStep (2.0, 30.0), 1);        // 60 px per bar
            expectEquals (barStep (2.0, 400.0), 1);
            expectEquals (barStep (2.0, 10.0), 2);        // 20 px per bar: every 2nd bar (40 px)
            expectEquals (barStep (2.0, 2.0), 16);        // 4 px per bar: every 16th bar (64 px)
            expectEquals (barStep (0.0, 30.0), 1);        // no bar length: no loop

            // beat divisions: 1/2 beat lines from 80 px per beat, 1/4 beat lines from 160 px per beat (40 px apart)
            expectEquals (beatDivisions (0.5, 100.0), 1);   // 50 px per beat
            expectEquals (beatDivisions (0.5, 159.0), 1);   // 79.5 px
            expectEquals (beatDivisions (0.5, 160.0), 2);   // 80 px: 1/2 beats are 40 px apart
            expectEquals (beatDivisions (0.5, 300.0), 2);   // 150 px
            expectEquals (beatDivisions (0.5, 320.0), 4);   // 160 px: 1/4 beats are 40 px apart
            expectEquals (beatDivisions (0.5, 400.0), 4);   // the most zoomed in at 120 BPM
            expectEquals (beatDivisions (0.0, 400.0), 1);   // no beat length
        }

        beginTest ("ruler time stamps: HH:mm.ss zoomed out, mm.ss.mmm zoomed in");
        {
            expectEquals (formatTimestamp (0.0, false), juce::String ("00:00.00"));
            expectEquals (formatTimestamp (65.9, false), juce::String ("00:01.05"));
            expectEquals (formatTimestamp (3930.0, false), juce::String ("01:05.30"));
            expectEquals (formatTimestamp (-3.0, false), juce::String ("00:00.00"));   // never negative
            expectEquals (formatTimestamp (65.9, true), juce::String ("01.05.900"));
            expectEquals (formatTimestamp (0.0, true), juce::String ("00.00.000"));
            expectEquals (formatTimestamp (2.0, true), juce::String ("00.02.000"));
            expectEquals (formatTimestamp (4500.0, true), juce::String ("75.00.000"));  // the minutes keep counting without the hours

            expect (! useCompactTime (29.0));
            expect (useCompactTime (defaultPixelsPerSecond));   // 100% and more is zoomed in
            expect (useCompactTime (maxPixelsPerSecond));
        }

        beginTest ("fit zooms to the range");
        {
            const double pps = fitZoom (10.0, 70.0, 960.0);         // 60 s in 960 px, with a margin
            expectWithinAbsoluteError (pps, 960.0 * 0.96 / 60.0, 1.0e-9);
            expectWithinAbsoluteError (fitZoom (0.0, 0.0, 960.0), clampZoom (960.0 * 0.96), 1.0e-9);   // an empty range: at most 1 s
            expectWithinAbsoluteError (fitZoom (0.0, 100000.0, 960.0), minPixelsPerSecond, 1.0e-9);
        }
    }
};

struct TempoTests : public juce::UnitTest
{
    TempoTests() : juce::UnitTest ("Tempo", "ts9") {}

    void runTest() override
    {
        Tempo t;   // 120 BPM, 4/4

        beginTest ("seconds per beat and bar");
        expectWithinAbsoluteError (t.secondsPerBeat(), 0.5, 1.0e-9);
        expectWithinAbsoluteError (t.secondsPerBar(), 2.0, 1.0e-9);

        beginTest ("10 seconds is bar 6 beat 1");
        auto bb = t.toBarsBeats (10.0);
        expectEquals (bb.bar, 6);
        expectEquals (bb.beat, 1);
        expectEquals (bb.tick, 0);

        beginTest ("round trip");
        expectWithinAbsoluteError (t.toSeconds (t.toBarsBeats (7.3)), 7.3, 0.002);

        beginTest ("3/4 at 90 BPM");
        t.bpm = 90.0;
        t.signature = { 3, 4 };
        expectWithinAbsoluteError (t.secondsPerBar(), 2.0, 1.0e-9);

        beginTest ("6/8 uses eighth-note beats");
        t.bpm = 120.0;
        t.signature = { 6, 8 };
        expectWithinAbsoluteError (t.secondsPerBeat(), 0.25, 1.0e-9);

        beginTest ("snap");
        t.signature = { 4, 4 };
        expectWithinAbsoluteError (t.snap (1.1, SnapValue::bar), 2.0, 1.0e-9);
        expectWithinAbsoluteError (t.snap (0.8, SnapValue::beat), 1.0, 1.0e-9);
        expectWithinAbsoluteError (t.snap (0.8, SnapValue::off), 0.8, 1.0e-9);

        beginTest ("bars to samples");
        {
            Tempo q;   // 120 BPM, 4/4: a bar is 2 s
            expectEquals ((int) q.barsToSamples (2.0, 48000.0), 192000);
            expectEquals ((int) q.barsToSamples (0.0, 48000.0), 0);
            q.bpm = 90.0;
            q.signature = { 3, 4 };    // a bar is 2 s again
            expectEquals ((int) q.barsToSamples (1.0, 48000.0), 96000);
        }

        beginTest ("time signature range");
        expect (Tempo::isValidSignature (4, 4));
        expect (Tempo::isValidSignature (6, 8));
        expect (Tempo::isValidSignature (7, 16));
        expect (Tempo::isValidSignature (3, 2));
        expect (! Tempo::isValidSignature (0, 4));
        expect (! Tempo::isValidSignature (17, 4));
        expect (! Tempo::isValidSignature (4, 3));
        expect (! Tempo::isValidSignature (4, 1));

        beginTest ("BPM range");
        expect (Tempo::isValidBpm (120.0));
        expect (! Tempo::isValidBpm (10.0));
    }
};

struct ProjectTests : public juce::UnitTest
{
    ProjectTests() : juce::UnitTest ("Project", "ts9") {}

    void runTest() override
    {
        beginTest ("nine tracks in the Model 12 format");
        Project p;
        expectEquals (p.activeTrackCount(), 9);
        expect (p.isMainShown());
        expectEquals (p.getTrack (0).numChannels, 1);
        expectEquals (p.getTrack (6).numChannels, 2);
        expectEquals (p.getTrack (6).firstUsbIn, 6);
        expectEquals (p.getTrack (7).firstUsbIn, 8);
        expect (p.getTrack (8).isMain);
        expectEquals (p.getTrack (8).firstUsbOut, -1);
        expectEquals (p.getTrack (8).name, juce::String ("Main"));
        expectEquals (p.getTrack (3).index, 3);

        beginTest ("punch in/out starts unset and off");
        expectEquals ((int) p.punchIn, -1);
        expectEquals ((int) p.punchOut, -1);
        expect (! p.punchEnabled);

        beginTest ("the song starts at 0 and has no end marker");
        expectEquals ((int) p.songStart, 0);
        expect (p.songEnd < 0);

        beginTest ("Main has no USB output unless one is chosen");
        expectEquals (p.mainOutput, 0);
        expectEquals (p.profile().getMainOutputChannel (p.mainOutput), -1);

        beginTest ("a Model 16 and a Model 24 project have their own tracks");
        {
            Project p16 (Model::model16), p24 (Model::model24);
            expect (p16.getModel() == Model::model16);
            expectEquals (p16.getNumTracks(), 12);
            expectEquals (p16.activeTrackCount(), 12);
            expectEquals (p24.getNumTracks(), 18);
            expectEquals (p24.getTrack (12).numChannels, 2);
            expectEquals (p24.getTrack (12).firstUsbIn, 12);
            expect (p24.getTrack (17).isMain);
            expectEquals (p24.getTrack (17).firstUsbIn, 22);
            expectEquals (p24.getTrack (11).name, juce::String ("Track 12"));
            p24.setMainShown (false);
            expectEquals (p24.activeTrackCount(), 17);
        }

        beginTest ("no track is armed at the start, Main included");
        for (int i = 0; i < 9; ++i)
            expect (! p.getTrack (i).recordArmed);

        beginTest ("hiding Main leaves eight tracks and keeps its settings and clips");
        p.getTrack (8).recordArmed = true;
        p.getTrack (8).clips.push_back (Clip());
        p.setMainShown (false);
        expectEquals (p.activeTrackCount(), 8);
        expect (p.getTrack (8).isMain);            // a hidden Main can still be reached (undo, for example)
        p.setMainShown (true);
        expectEquals (p.activeTrackCount(), 9);
        expect (p.getTrack (8).recordArmed);
        expectEquals ((int) p.getTrack (8).clips.size(), 1);
    }
};

struct StripAndTransportTests : public juce::UnitTest
{
    StripAndTransportTests() : juce::UnitTest ("Strip and transport", "ts9") {}

    void runTest() override
    {
        beginTest ("clip gain is applied unless bypassed");
        ChannelStrip strip;
        ChannelStripSettings s;
        s.enabled[(size_t) StripModule::tapeSaturation] = false;   // on by default since 0.0.32
        s.clipGainDb = -6.0206f;
        strip.setSettings (s);

        juce::AudioBuffer<float> buf (1, 4);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        strip.process (buf);
        expectWithinAbsoluteError (buf.getSample (0, 0), 0.5f, 0.001f);

        s.bypassAll = true;
        strip.setSettings (s);
        buf.setSample (0, 0, 1.0f);
        strip.process (buf);
        expectWithinAbsoluteError (buf.getSample (0, 0), 1.0f, 0.0001f);

        beginTest ("the transport stops at the song end marker");
        {
            InternalTransport t;
            expect (t.getSongEnd() < 0);                         // no marker by default

            t.setSongEnd (1000);
            expectEquals ((int) t.getSongEnd(), 1000);

            t.play();
            t.advance (512);
            expectEquals ((int) t.getPositionSamples(), 512);
            expect (t.getState() == TransportState::playing);

            t.advance (512);                                     // 512 + 512 passes 1000
            expectEquals ((int) t.getPositionSamples(), 1000);   // the playhead sits exactly on the marker
            expect (t.getState() == TransportState::stopped);

            t.play();                                            // starting at the marker plays on
            t.advance (512);
            expectEquals ((int) t.getPositionSamples(), 1512);
            expect (t.getState() == TransportState::playing);

            t.record();                                          // recording stops there too
            t.locate (800);
            t.advance (512);
            expectEquals ((int) t.getPositionSamples(), 1000);
            expect (t.getState() == TransportState::stopped);

            t.setSongEnd (-1);                                   // marker removed: it runs on
            t.play();
            t.locate (0);
            t.advance (4096);
            expectEquals ((int) t.getPositionSamples(), 4096);
            expect (t.getState() == TransportState::playing);
        }

        beginTest ("internal transport only advances while running");
        InternalTransport tr;
        tr.advance (512);
        expectEquals ((int) tr.getPositionSamples(), 0);
        tr.play();
        tr.advance (512);
        expectEquals ((int) tr.getPositionSamples(), 512);
        tr.stop();
        tr.advance (512);
        expectEquals ((int) tr.getPositionSamples(), 512);
        tr.locate (-5);
        expectEquals ((int) tr.getPositionSamples(), 0);
        expect (! tr.isPlayheadLocked());
    }
};


// ---------------------------------------------------------------- Capture
static juce::uint32 readU32 (const juce::MemoryBlock& m, int pos)
{
    auto* p = (const juce::uint8*) m.getData() + pos;
    return (juce::uint32) p[0] | ((juce::uint32) p[1] << 8) | ((juce::uint32) p[2] << 16) | ((juce::uint32) p[3] << 24);
}

static juce::uint32 readU16 (const juce::MemoryBlock& m, int pos)
{
    auto* p = (const juce::uint8*) m.getData() + pos;
    return (juce::uint32) p[0] | ((juce::uint32) p[1] << 8);
}

/** Reads the n-th 24-bit value of the data chunk (for a stereo file the values alternate left, right). */
static int readS24 (const juce::MemoryBlock& m, int sampleIndex)
{
    auto* p = (const juce::uint8*) m.getData() + WavWriter::headerBytes + sampleIndex * 3;
    int v = p[0] | (p[1] << 8) | (p[2] << 16);
    if (v & 0x800000)
        v |= ~0xFFFFFF;
    return v;
}

struct CaptureTests : public juce::UnitTest
{
    CaptureTests() : juce::UnitTest ("Capture", "ts9") {}

    void runTest() override
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("ts9_test_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        dir.createDirectory();

        beginTest ("WAV writer: header and 24-bit samples");
        {
            auto file = dir.getChildFile ("a.wav");
            WavWriter w;
            expect (w.open (file, 48000));

            const float samples[3] = { 1.0f, -1.0f, 0.25f };
            expect (w.write (samples, 3));
            w.close();

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) data.getSize(), WavWriter::headerBytes + 9);
            expect (std::memcmp (data.getData(), "RIFF", 4) == 0);
            expectEquals ((int) readU32 (data, 4), 36 + 9);
            expectEquals ((int) readU32 (data, 24), 48000);
            expectEquals ((int) readU32 (data, 40), 9);
            expectEquals (readS24 (data, 0), 8388607);
            expectEquals (readS24 (data, 1), -8388607);
            expectWithinAbsoluteError ((double) readS24 (data, 2) / 8388607.0, 0.25, 1.0e-6);
        }

        beginTest ("WAV writer: header is valid before close (crash safety)");
        {
            auto file = dir.getChildFile ("b.wav");
            WavWriter w;
            expect (w.open (file, 44100));

            juce::Array<float> block;
            block.insertMultiple (0, 0.5f, 100);
            expect (w.write (block.getRawDataPointer(), 100));
            w.updateHeader();

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) data.getSize(), WavWriter::headerBytes + 300);
            expectEquals ((int) readU32 (data, 40), 300);

            expect (w.write (block.getRawDataPointer(), 100));   // keeps working after the patch
            w.close();

            data.setSize (0);   // loadFileAsData appends to the block, it does not replace its content
            expect (file.loadFileAsData (data));
            expectEquals ((int) readU32 (data, 40), 600);
        }

        beginTest ("capture records only the requested channels, sample-exact");
        {
            CaptureEngine capture;
            capture.prepare (2, 48000.0);

            auto file = dir.getChildFile ("c.wav");
            expect (capture.start ({ { 1, file } }, 0));
            expect (capture.isRecording());

            constexpr int blockSize = 480, numBlocks = 10;
            std::vector<float> ch0 (blockSize, 0.9f), ch1 (blockSize, 0.25f);
            const float* inputs[2] = { ch0.data(), ch1.data() };

            for (int i = 0; i < numBlocks; ++i)
                capture.process (inputs, 2, blockSize);

            capture.stop();
            expect (! capture.isRecording());

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) readU32 (data, 40), blockSize * numBlocks * 3);
            expectWithinAbsoluteError ((double) readS24 (data, 0) / 8388607.0, 0.25, 1.0e-6);
            expectWithinAbsoluteError ((double) readS24 (data, blockSize * numBlocks - 1) / 8388607.0, 0.25, 1.0e-6);
            expect (! dir.getChildFile ("track-1.wav").existsAsFile());
        }

        beginTest ("capture writes silence when the device has fewer channels");
        {
            CaptureEngine capture;
            capture.prepare (2, 48000.0);

            auto file = dir.getChildFile ("d.wav");
            expect (capture.start ({ { 1, file } }, 0));

            std::vector<float> ch0 (256, 0.5f);
            const float* inputs[1] = { ch0.data() };

            capture.process (inputs, 1, 256);
            capture.stop();

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) readU32 (data, 40), 256 * 3);
            expectEquals (readS24 (data, 0), 0);
            expectEquals (readS24 (data, 255), 0);
        }

        beginTest ("capture reports clipping and rejects bad requests");
        {
            CaptureEngine capture;
            capture.prepare (2, 48000.0);

            expect (! capture.start ({ { 5, dir.getChildFile ("e.wav") } }, 0));
            expect (capture.getLastError().isNotEmpty());
            expect (! capture.start ({}, 0));

            expect (capture.start ({ { 0, dir.getChildFile ("f.wav") } }, 480));
            expectEquals ((int) capture.getStartSample(), 480);

            std::vector<float> loud (128, 1.0f), quiet (128, 0.0f);
            const float* inputs[2] = { loud.data(), quiet.data() };
            capture.process (inputs, 2, 128);
            capture.stop();

            const auto s = capture.pollStatus (0);
            expect (s.clipped);
            expect (! s.overrun);
            expectEquals ((int) s.samplesWritten, 128);
        }

        beginTest ("WAV writer: stereo header and interleaved samples");
        {
            auto file = dir.getChildFile ("st.wav");
            WavWriter w;
            expect (w.open (file, 48000, 2));
            expectEquals (w.getNumChannels(), 2);

            const float left[3] = { 1.0f, 0.5f, -0.5f };
            const float right[3] = { -1.0f, 0.25f, 0.0f };
            const float* planar[2] = { left, right };
            expect (w.write (planar, 3));
            expect (! w.write (left, 3));      // the mono call is refused on a stereo file
            expectEquals ((int) w.getNumSamplesWritten(), 3);
            w.close();

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) data.getSize(), WavWriter::headerBytes + 18);
            expectEquals ((int) readU16 (data, 22), 2);                 // channels
            expectEquals ((int) readU32 (data, 28), 48000 * 6);         // byte rate
            expectEquals ((int) readU16 (data, 32), 6);                 // block align
            expectEquals ((int) readU32 (data, 40), 18);                // data bytes
            expectEquals (readS24 (data, 0), 8388607);                  // L0
            expectEquals (readS24 (data, 1), -8388607);                 // R0
            expectWithinAbsoluteError ((double) readS24 (data, 2) / 8388607.0, 0.5, 1.0e-6);    // L1
            expectWithinAbsoluteError ((double) readS24 (data, 3) / 8388607.0, 0.25, 1.0e-6);   // R1
            expectWithinAbsoluteError ((double) readS24 (data, 4) / 8388607.0, -0.5, 1.0e-6);   // L2
            expectEquals (readS24 (data, 5), 0);                                                // R2
        }

        beginTest ("capture records a stereo stream as one interleaved stereo file");
        {
            CaptureEngine capture;
            capture.prepare (4, 48000.0);

            auto file = dir.getChildFile ("stereo.wav");
            expect (capture.start ({ { 2, file, 2 } }, 0));
            expect (capture.isChannelActive (2));
            expect (capture.isChannelActive (3));
            expect (! capture.isChannelActive (1));
            expect (! capture.isChannelActive (0));

            constexpr int blockSize = 480, numBlocks = 10;
            std::vector<float> in0 (blockSize, 0.1f), in1 (blockSize, 0.2f), in2 (blockSize, 0.5f), in3 (blockSize, -0.25f);
            const float* inputs[4] = { in0.data(), in1.data(), in2.data(), in3.data() };

            for (int i = 0; i < numBlocks; ++i)
                capture.process (inputs, 4, blockSize);

            capture.stop();

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) readU16 (data, 22), 2);
            expectEquals ((int) readU32 (data, 40), blockSize * numBlocks * 6);
            expectWithinAbsoluteError ((double) readS24 (data, 0) / 8388607.0, 0.5, 1.0e-6);
            expectWithinAbsoluteError ((double) readS24 (data, 1) / 8388607.0, -0.25, 1.0e-6);
            expectWithinAbsoluteError ((double) readS24 (data, blockSize * numBlocks * 2 - 2) / 8388607.0, 0.5, 1.0e-6);
            expectWithinAbsoluteError ((double) readS24 (data, blockSize * numBlocks * 2 - 1) / 8388607.0, -0.25, 1.0e-6);

            const auto s = capture.pollStatus (3);
            expectEquals ((int) s.samplesWritten, blockSize * numBlocks);
            expect (! s.overrun);

            const auto peaks = capture.getLivePeaksSnapshot (2);
            expect (peaks != nullptr);
            expectEquals (peaks->numChannels, 2);
            expectEquals ((int) peaks->numSamples, blockSize * numBlocks);
            expectWithinAbsoluteError (peaks->getMax (0, 0), 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (peaks->getMin (0, 1), -0.25f, 1.0e-6f);
        }

        beginTest ("a stereo stream keeps both channels aligned when the device has only one of them");
        {
            CaptureEngine capture;
            capture.prepare (3, 48000.0);

            auto file = dir.getChildFile ("half.wav");
            expect (capture.start ({ { 1, file, 2 } }, 0));

            std::vector<float> in0 (256, 0.0f), in1 (256, 0.5f);
            const float* inputs[2] = { in0.data(), in1.data() };   // channel 2 (the right one) is missing
            capture.process (inputs, 2, 256);
            capture.stop();

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) readU32 (data, 40), 256 * 6);
            expectWithinAbsoluteError ((double) readS24 (data, 0) / 8388607.0, 0.5, 1.0e-6);
            expectEquals (readS24 (data, 1), 0);
            expectEquals (readS24 (data, 511), 0);
        }

        beginTest ("a punch window records exactly the samples between punch-in and punch-out");
        {
            CaptureEngine capture;
            capture.prepare (2, 48000.0);

            const auto file = dir.getChildFile ("punch.wav");
            expect (capture.start ({ { 0, file, 1 } }, 1000, 1000, 1960));   // 960 samples, from timeline position 1000
            expect (capture.isChannelActive (0));
            expect (! capture.isChannelCapturing (0));                       // nothing is written before the punch-in
            expect (! capture.isWindowFinished());

            // Blocks of 480 at positions 0, 480, 960, 1440, 1920, 2400; the value of a sample is its timeline position / 100000.
            std::vector<float> in0 (480), in1 (480);
            const float* inputs[2] = { in0.data(), in1.data() };
            bool capturingInside = false;

            for (juce::int64 position = 0; position < 2880; position += 480)
            {
                for (int i = 0; i < 480; ++i)
                    in0[(size_t) i] = (float) (position + i) / 100000.0f;

                capture.process (inputs, 2, 480, position, true);

                if (position == 1440)
                    capturingInside = capture.isChannelCapturing (0);
            }

            capture.stop();

            expect (capturingInside);
            expect (capture.isWindowFinished());
            expect (! capture.isChannelCapturing (0));
            expectEquals ((int) capture.getStartSample(), 1000);

            juce::MemoryBlock data;
            expect (file.loadFileAsData (data));
            expectEquals ((int) readU32 (data, 40), 960 * 3);
            expectWithinAbsoluteError ((double) readS24 (data, 0) / 8388607.0, 1000.0 / 100000.0, 1.0e-6);       // the punch-in sample
            expectWithinAbsoluteError ((double) readS24 (data, 959) / 8388607.0, 1959.0 / 100000.0, 1.0e-6);     // the last one before the punch-out
            expectWithinAbsoluteError ((double) readS24 (data, 440) / 8388607.0, 1440.0 / 100000.0, 1.0e-6);     // across the block boundary
        }

        beginTest ("nothing is recorded while the transport is stopped, and the start position is exact");
        {
            CaptureEngine capture;
            capture.prepare (1, 48000.0);

            const auto file = dir.getChildFile ("running.wav");
            expect (capture.start ({ { 0, file, 1 } }, 5));

            std::vector<float> in (256, 0.5f);
            const float* inputs[1] = { in.data() };

            capture.process (inputs, 1, 256, 900, false);   // stopped: ignored
            capture.process (inputs, 1, 256, 900, false);
            capture.process (inputs, 1, 256, 900, true);    // the transport starts here
            capture.process (inputs, 1, 256, 1156, true);
            capture.stop();

            expectEquals ((int) capture.getStartSample(), 900);   // the position of the first block that was recorded
            expectEquals ((int) capture.pollStatus (0).samplesWritten, 512);
        }

        beginTest ("a punch range must be valid");
        {
            CaptureEngine capture;
            capture.prepare (1, 48000.0);
            expect (! capture.start ({ { 0, dir.getChildFile ("bad.wav"), 1 } }, 0, 500, 500));
            expect (! capture.start ({ { 0, dir.getChildFile ("bad.wav"), 1 } }, 0, -1, 500));
            expect (capture.getLastError().isNotEmpty());
        }

        beginTest ("input meters run without recording, and the clip indicator stays lit until cleared");
        {
            CaptureEngine capture;
            capture.prepare (2, 48000.0);
            expect (! capture.isRecording());

            std::vector<float> quiet (256, 0.25f), loud (256, 0.5f);
            const float* inputs[2] = { quiet.data(), loud.data() };
            capture.process (inputs, 2, 256);

            expectWithinAbsoluteError (capture.pollMeter (0), 0.25f, 1.0e-6f);
            expectWithinAbsoluteError (capture.pollMeter (1), 0.5f, 1.0e-6f);
            expectEquals (capture.pollMeter (0), 0.0f);                  // polling resets the peak
            expect (! capture.isMeterClipped (0));

            std::vector<float> hot (256, 1.0f);
            const float* clipping[2] = { hot.data(), quiet.data() };
            capture.process (clipping, 2, 256);
            capture.process (inputs, 2, 256);                            // later quiet blocks do not clear it
            expect (capture.isMeterClipped (0));
            expect (! capture.isMeterClipped (1));

            capture.clearMeterClip (0);
            expect (! capture.isMeterClipped (0));
            expectEquals (capture.pollMeter (7), 0.0f);                  // a channel that does not exist
        }

        beginTest ("streams may not overlap or run past the last channel");
        {
            CaptureEngine capture;
            capture.prepare (4, 48000.0);

            expect (! capture.start ({ { 0, dir.getChildFile ("o1.wav"), 2 }, { 1, dir.getChildFile ("o2.wav"), 1 } }, 0));
            expect (capture.getLastError().isNotEmpty());
            expect (! capture.start ({ { 3, dir.getChildFile ("o3.wav"), 2 } }, 0));     // would need channel 5
            expect (! capture.start ({ { 0, dir.getChildFile ("o4.wav"), 3 } }, 0));     // only 1 or 2 channels
            expect (! capture.isRecording());

            expect (capture.start ({ { 0, dir.getChildFile ("o5.wav"), 2 }, { 2, dir.getChildFile ("o6.wav"), 2 } }, 0));
            capture.stop();
        }

        dir.deleteRecursively();
    }
};


// --------------------------------------------------------------- Playback
struct PlaybackTests : public juce::UnitTest
{
    PlaybackTests() : juce::UnitTest ("Playback", "ts9") {}

    static bool waitUntil (const std::function<bool()>& condition, int timeoutMs = 4000)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

        while (! condition())
        {
            if (juce::Time::getMillisecondCounter() > end)
                return false;

            juce::Thread::sleep (5);
        }
        return true;
    }

    static float maxAbs (const std::vector<float>& v, int from, int to)
    {
        float m = 0.0f;
        for (int i = from; i < to; ++i)
            m = juce::jmax (m, std::abs (v[(size_t) i]));
        return m;
    }

    static void writeConstantWav (const juce::File& f, float value, int numSamples)
    {
        WavWriter w;
        w.open (f, 48000);
        std::vector<float> samples ((size_t) numSamples, value);
        w.write (samples.data(), numSamples);
        w.close();
    }

    void runTest() override
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("ts9_play_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        dir.createDirectory();

        {
            const auto fileA = dir.getChildFile ("a.wav");
            const auto fileB = dir.getChildFile ("b.wav");
            writeConstantWav (fileA, 0.5f, 48000);
            writeConstantWav (fileB, 0.25f, 480000);

            InternalTransport transport;
            CaptureEngine capture;
            PlaybackEngine playback (transport);
            playback.prepare (2, 48000.0, 512);

            std::vector<float> out0 (512), out1 (512);
            float* outs[2] = { out0.data(), out1.data() };

            auto run = [&] (juce::int64 position, bool playing = true)
            {
                std::fill (out0.begin(), out0.end(), 0.0f);
                std::fill (out1.begin(), out1.end(), 0.0f);
                playback.process (outs, 2, 512, position, playing, capture);
            };

            beginTest ("a clip plays at its timeline position");
            {
                Clip clip;
                clip.file = fileA;
                clip.timelineStart = 1000;
                clip.length = 48000;
                playback.setClips (0, { clip });

                expect (waitUntil ([&] { return playback.getBufferedUntil (0) >= 4000; }));

                run (0);
                expectEquals (maxAbs (out0, 0, 512), 0.0f);          // before the clip

                run (1000);
                expectWithinAbsoluteError (out0[0], 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (out0[511], 0.5f, 1.0e-5f);

                run (900);                                            // clip starts mid-block
                expectEquals (maxAbs (out0, 0, 100), 0.0f);
                expectWithinAbsoluteError (out0[100], 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (out0[511], 0.5f, 1.0e-5f);

                expectEquals (maxAbs (out1, 0, 512), 0.0f);          // other track untouched
                expectEquals (playback.getUnderrunCount(), 0);
            }

            beginTest ("mute, solo and stopped transport silence a track");
            {
                playback.setMuted (0, true);
                run (1000);
                expectEquals (maxAbs (out0, 0, 512), 0.0f);
                playback.setMuted (0, false);

                playback.setSoloed (1, true);
                run (1000);
                expectEquals (maxAbs (out0, 0, 512), 0.0f);
                playback.setSoloed (1, false);

                run (1000, false);
                expectEquals (maxAbs (out0, 0, 512), 0.0f);

                run (1000);
                expectWithinAbsoluteError (out0[0], 0.5f, 1.0e-5f);
            }

            beginTest ("a locate refills the ring, including across the ring wrap");
            {
                Clip clip;
                clip.file = fileB;
                clip.timelineStart = 0;
                clip.length = 480000;
                playback.setClips (1, { clip });

                transport.locate (380000);   // the ring holds 4 s = 192000 samples, so this wraps at 384000
                expect (waitUntil ([&] { return playback.getBufferedUntil (1) >= 385000; }));

                run (383800);                // crosses the wrap point
                expectWithinAbsoluteError (out1[0], 0.25f, 1.0e-5f);
                expectWithinAbsoluteError (out1[300], 0.25f, 1.0e-5f);
                expectWithinAbsoluteError (out1[511], 0.25f, 1.0e-5f);
            }

            beginTest ("a track being recorded stays silent");
            {
                auto recFile = dir.getChildFile ("rec.wav");
                capture.prepare (2, 48000.0);
                expect (capture.start ({ { 1, recFile } }, 0));
                expect (capture.isChannelActive (1));

                run (383800);
                expectEquals (maxAbs (out1, 0, 512), 0.0f);

                capture.stop();
            }

            beginTest ("a later clip crossfades in and out over the earlier one (at least 10 ms)");
            {
                Clip under;
                under.file = fileA;                 // 0.5, 48000 samples
                under.timelineStart = 0;
                under.length = 48000;

                Clip over;
                over.file = fileB;                  // 0.25
                over.timelineStart = 10000;
                over.length = 20000;                // ends at 30000, inside the clip underneath

                playback.setClips (0, { under, over });
                transport.locate (9000);
                expect (waitUntil ([&]
                {
                    const auto v = playback.getBufferedUntil (0);
                    return v >= 31000 && v <= 100000;   // fresh data, not what an earlier test left in the ring
                }));

                constexpr float halfPi = juce::MathConstants<float>::halfPi;

                run (9900);                                           // the clip starts at index 100
                expectWithinAbsoluteError (out0[99], 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (out0[100], 0.5f, 0.01f);   // the very start of the crossfade

                run (10240);                                          // 240 samples into the 480-sample ramp
                {
                    const float m = 240.5f / 480.0f;
                    const float expected = 0.5f * std::cos (m * halfPi) + 0.25f * std::sin (m * halfPi);
                    expectWithinAbsoluteError (out0[0], expected, 1.0e-3f);
                }

                run (10600);                                          // past the ramp: the later clip only
                expectWithinAbsoluteError (out0[0], 0.25f, 1.0e-5f);
                expectWithinAbsoluteError (out0[511], 0.25f, 1.0e-5f);

                run (29000);
                expectWithinAbsoluteError (out0[0], 0.25f, 1.0e-5f);
                expectWithinAbsoluteError (out0[511], 0.25f, 1.0e-5f);

                run (29760);                                          // 240 samples before the end of the later clip
                {
                    const float m = 239.5f / 480.0f;
                    const float expected = 0.5f * std::cos (m * halfPi) + 0.25f * std::sin (m * halfPi);
                    expectWithinAbsoluteError (out0[0], expected, 1.0e-3f);
                }

                run (30100);                                          // the earlier clip carries on alone
                expectWithinAbsoluteError (out0[0], 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (out0[511], 0.5f, 1.0e-5f);
            }

            beginTest ("a clip's own fade-in and fade-out are applied");
            {
                Clip c;
                c.file = fileA;
                c.timelineStart = 200000;
                c.length = 48000;
                c.fadeInSamples = 1000;
                c.fadeOutSamples = 1000;

                playback.setClips (0, { c });
                transport.locate (200000);
                expect (waitUntil ([&]
                {
                    const auto v = playback.getBufferedUntil (0);
                    return v >= 248500 && v <= 280000;
                }));

                run (200000);
                expect (out0[0] < 0.001f);                           // starts (almost) silent
                expect (out0[500] > 0.2f && out0[500] < 0.3f);        // halfway up

                run (201000);
                expectWithinAbsoluteError (out0[0], 0.5f, 1.0e-5f);   // fade finished

                run (246000);
                expectWithinAbsoluteError (out0[511], 0.5f, 1.0e-5f);

                run (247488);
                expect (out0[511] < 0.001f);                          // the last sample is (almost) silent
            }

            beginTest ("a stereo track plays its left and right channels to its USB output pair");
            {
                const auto stereoFile = dir.getChildFile ("stereo-play.wav");
                {
                    WavWriter w;
                    expect (w.open (stereoFile, 48000, 2));
                    std::vector<float> left (48000, 0.5f), right (48000, -0.25f);
                    const float* planar[2] = { left.data(), right.data() };
                    w.write (planar, 48000);
                    w.close();
                }

                InternalTransport stereoTransport;
                PlaybackEngine stereoPlayback (stereoTransport);
                stereoPlayback.prepare (9, 48000.0, 512);      // all nine tracks
                expectEquals (stereoPlayback.getNumTracks(), 9);

                Clip c;
                c.file = stereoFile;
                c.timelineStart = 0;
                c.length = 48000;
                c.numChannels = 2;

                stereoPlayback.setClips (6, { c });            // track 7/8: USB outputs 7 and 8
                stereoPlayback.setClips (8, { c });            // Main has no USB output yet: it plays nowhere

                Clip mono;
                mono.file = fileA;
                mono.length = 48000;
                stereoPlayback.setClips (7, { mono });         // a mono clip on a stereo track plays on both channels

                expect (waitUntil ([&] { return stereoPlayback.getBufferedUntil (6) >= 4000; }));
                expect (waitUntil ([&] { return stereoPlayback.getBufferedUntil (7) >= 4000; }));

                std::vector<std::vector<float>> bufs (10, std::vector<float> (512, 0.0f));
                float* o[10];
                for (size_t i = 0; i < 10; ++i)
                    o[i] = bufs[i].data();

                stereoPlayback.process (o, 10, 512, 100, true, capture);

                expectWithinAbsoluteError (bufs[6][0], 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (bufs[7][0], -0.25f, 1.0e-5f);
                expectWithinAbsoluteError (bufs[6][511], 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (bufs[7][511], -0.25f, 1.0e-5f);
                expectEquals (maxAbs (bufs[5], 0, 512), 0.0f);   // the neighbour stays silent
                expectWithinAbsoluteError (bufs[8][0], 0.5f, 1.0e-5f);   // dual mono: 9/10 plays the mono clip on both
                expectWithinAbsoluteError (bufs[9][0], 0.5f, 1.0e-5f);

                // The output meters show the level after the strip: left 0.5, right 0.25 on track 7/8.
                expectWithinAbsoluteError (stereoPlayback.pollOutputMeter (6, 0), 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (stereoPlayback.pollOutputMeter (6, 1), 0.25f, 1.0e-5f);
                expectEquals (stereoPlayback.pollOutputMeter (6, 0), 0.0f);          // polling resets the peak
                expect (! stereoPlayback.isOutputClipped (6, 0));
                expectEquals (stereoPlayback.pollOutputMeter (3, 0), 0.0f);          // a track that plays nothing

                stereoPlayback.setMuted (6, true);
                for (auto& b : bufs)
                    std::fill (b.begin(), b.end(), 0.0f);
                stereoPlayback.process (o, 10, 512, 100, true, capture);
                expectEquals (maxAbs (bufs[6], 0, 512), 0.0f);
                expectEquals (maxAbs (bufs[7], 0, 512), 0.0f);
                stereoPlayback.setMuted (6, false);

                // A stereo file on a mono track plays as the mix of its two channels: (0.5 + -0.25) / 2.
                stereoPlayback.setClips (0, { c });
                expect (waitUntil ([&] { return stereoPlayback.getBufferedUntil (0) >= 4000; }));
                for (auto& b : bufs)
                    std::fill (b.begin(), b.end(), 0.0f);
                stereoPlayback.process (o, 10, 512, 100, true, capture);
                expectWithinAbsoluteError (bufs[0][0], 0.125f, 1.0e-5f);
                expectWithinAbsoluteError (bufs[0][511], 0.125f, 1.0e-5f);

                // Main to USB 7/8: Main plays there (after its strip) and track 7/8 is switched off.
                stereoPlayback.setMainOutput (6);
                expect (waitUntil ([&] { return stereoPlayback.getBufferedUntil (8) >= 4000; }));
                for (auto& b : bufs)
                    std::fill (b.begin(), b.end(), 0.0f);
                stereoPlayback.process (o, 10, 512, 100, true, capture);
                expectWithinAbsoluteError (bufs[6][0], 0.5f, 1.0e-5f);    // Main alone, not Main + track 7/8
                expectWithinAbsoluteError (bufs[7][0], -0.25f, 1.0e-5f);

                stereoPlayback.setMuted (8, true);                        // Main can be muted like any track
                for (auto& b : bufs)
                    std::fill (b.begin(), b.end(), 0.0f);
                stereoPlayback.process (o, 10, 512, 100, true, capture);
                expectEquals (maxAbs (bufs[6], 0, 512), 0.0f);
                expectEquals (maxAbs (bufs[7], 0, 512), 0.0f);
                stereoPlayback.setMuted (8, false);

                // Main to USB 9/10 instead: track 7/8 is back, track 9/10 is off.
                stereoPlayback.setMainOutput (8);
                expect (waitUntil ([&] { return stereoPlayback.getBufferedUntil (6) >= 4000; }));
                for (auto& b : bufs)
                    std::fill (b.begin(), b.end(), 0.0f);
                stereoPlayback.process (o, 10, 512, 100, true, capture);
                expectWithinAbsoluteError (bufs[6][0], 0.5f, 1.0e-5f);    // track 7/8 again
                expectWithinAbsoluteError (bufs[7][0], -0.25f, 1.0e-5f);
                expectWithinAbsoluteError (bufs[8][0], 0.5f, 1.0e-5f);    // Main only (track 9/10 is off)
                expectWithinAbsoluteError (bufs[9][0], -0.25f, 1.0e-5f);

                stereoPlayback.shutdown();
            }

            playback.shutdown();
        }

        beginTest ("input monitoring: idle passes the USB input through the strip to the track's output");
        {
            InternalTransport tm;
            CaptureEngine cap;
            PlaybackEngine pb (tm);
            pb.prepare (2, 48000.0, 512);

            std::vector<float> in0 (512, 0.5f), in1 (512, -0.25f), o0 (512), o1 (512);
            const float* ins[2] = { in0.data(), in1.data() };
            float* outs[2] = { o0.data(), o1.data() };

            auto run = [&] (bool playing, bool monitoring)
            {
                std::fill (o0.begin(), o0.end(), 0.0f);
                std::fill (o1.begin(), o1.end(), 0.0f);
                pb.process (ins, 2, outs, 2, 512, 0, playing, monitoring, cap);
            };

            run (false, false);                                   // monitoring off: silent
            expectEquals (o0[511], 0.0f);
            expect (pb.getRoute (0) == PlaybackEngine::Route::idle);

            run (false, true);                                    // on: fades in over about 5 ms
            expect (o0[0] < 0.05f);
            expectWithinAbsoluteError (o0[511], 0.5f, 0.0001f);
            expectWithinAbsoluteError (o1[511], -0.25f, 0.0001f);

            run (false, true);                                    // steady: the input as it is
            expectWithinAbsoluteError (o0[0], 0.5f, 0.0001f);
            expectWithinAbsoluteError (o1[0], -0.25f, 0.0001f);

            run (false, false);                                   // off again: at once
            expectEquals (o0[0], 0.0f);
            expectEquals (o1[0], 0.0f);

            run (false, true);
            run (false, true);
            pb.setMuted (0, true);                                // a muted track is silent, the other one is not
            run (false, true);
            expectEquals (o0[0], 0.0f);
            expectWithinAbsoluteError (o1[0], -0.25f, 0.0001f);
            pb.setMuted (0, false);

            pb.setSoloed (1, true);                               // solo: the other tracks are silent
            run (false, true);
            expectEquals (o0[0], 0.0f);
            pb.setSoloed (1, false);

            run (false, true);
            run (true, true);                                     // Play route, no clips: the input fades out, nothing is played
            expect (pb.getRoute (0) == PlaybackEngine::Route::play);
            expectWithinAbsoluteError (o0[511], 0.0f, 0.00001f);

            run (false, true);                                    // stopped again: monitoring returns
            run (false, true);
            expectWithinAbsoluteError (o0[0], 0.5f, 0.0001f);

            // A track that is being recorded is monitored (Rec route), and it is still the Rec route that the meter follows.
            const auto recFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9-monitor-test.wav");
            cap.prepare (2, 48000.0);
            expect (cap.start ({ { 0, recFile } }, 0));

            if (cap.isChannelCapturing (0))
            {
                run (true, true);
                run (true, true);
                expect (pb.getRoute (0) == PlaybackEngine::Route::rec);
                expect (pb.getRoute (1) == PlaybackEngine::Route::play);
                expectWithinAbsoluteError (o0[0], 0.5f, 0.0001f);       // the armed track is monitored
                expectEquals (o1[0], 0.0f);                              // the other one only plays (nothing here)
            }

            cap.stop();
            recFile.deleteFile();
            pb.shutdown();
        }

        beginTest ("Main can play to a pair of mono tracks: both are switched off, the others keep playing");
        {
            InternalTransport tm;
            CaptureEngine cap;
            PlaybackEngine pb (tm);                               // Model 12
            pb.prepare (9, 48000.0, 512);
            pb.setMainOutput (0);                                 // Main plays to USB 1/2: tracks 1 and 2 are off

            std::vector<std::vector<float>> in (12, std::vector<float> (512, 0.5f)), out (10, std::vector<float> (512, 0.0f));
            const float* ins[12];
            float* outs[10];
            for (int i = 0; i < 12; ++i) ins[i] = in[(size_t) i].data();
            for (int i = 0; i < 10; ++i) outs[i] = out[(size_t) i].data();

            for (int k = 0; k < 2; ++k)
            {
                for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                pb.process (ins, 12, outs, 10, 512, 0, false, true, cap);
            }

            expectEquals (out[0][0], 0.0f);                          // track 1: off
            expectEquals (out[1][0], 0.0f);                          // track 2: off
            expectWithinAbsoluteError (out[2][0], 0.5f, 0.0001f);   // track 3 is not on the pair
            expectWithinAbsoluteError (out[6][0], 0.5f, 0.0001f);   // track 7/8

            pb.setMainOutput (4);                                 // USB 5/6: tracks 5 and 6 are off, tracks 1 and 2 are back
            for (int k = 0; k < 2; ++k)
            {
                for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                pb.process (ins, 12, outs, 10, 512, 0, false, true, cap);
            }

            expectWithinAbsoluteError (out[0][0], 0.5f, 0.0001f);
            expectWithinAbsoluteError (out[1][0], 0.5f, 0.0001f);
            expectEquals (out[4][0], 0.0f);
            expectEquals (out[5][0], 0.0f);

            pb.shutdown();
        }

        beginTest ("input monitoring: Main is never monitored; a Main pair that plays Main has no monitor");
        {
            InternalTransport tm;
            CaptureEngine cap;
            PlaybackEngine pb (tm);                               // Model 12: 9 tracks, Main is the last
            pb.prepare (9, 48000.0, 512);
            pb.setMainOutput (6);                                 // Main plays to USB 7/8 (track 7/8 is off)

            std::vector<std::vector<float>> in (12, std::vector<float> (512, 0.5f)), out (10, std::vector<float> (512, 0.0f));
            const float* ins[12];
            float* outs[10];
            for (int i = 0; i < 12; ++i) ins[i] = in[(size_t) i].data();
            for (int i = 0; i < 10; ++i) outs[i] = out[(size_t) i].data();

            for (int k = 0; k < 2; ++k)
            {
                for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                pb.process (ins, 12, outs, 10, 512, 0, false, true, cap);
            }

            expectWithinAbsoluteError (out[0][0], 0.5f, 0.0001f);   // track 1
            expectWithinAbsoluteError (out[5][0], 0.5f, 0.0001f);   // track 6
            expectEquals (out[6][0], 0.0f);                          // Main's output: not monitored
            expectEquals (out[7][0], 0.0f);
            expectWithinAbsoluteError (out[8][0], 0.5f, 0.0001f);   // track 9/10
            expectWithinAbsoluteError (out[9][0], 0.5f, 0.0001f);

            // An interface with fewer inputs: tracks without their inputs are silent, the others work.
            for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
            pb.process (ins, 8, outs, 10, 512, 0, false, true, cap);
            expectWithinAbsoluteError (out[0][0], 0.5f, 0.0001f);
            expectEquals (out[8][0], 0.0f);                          // 9/10 has no inputs on this interface: silent
            pb.shutdown();
        }

        beginTest ("monitor output: the tracks also go to a pair after the mixer's outputs, at the monitor level");
        {
            const auto& m12 = DeviceProfile::get (Model::model12);
            expectEquals (m12.getMonitorChannel (0), -1);
            expectEquals (m12.getMonitorChannel (1), 10);                // outputs 11/12
            expectEquals (m12.getMonitorChannel (2), 12);
            expectEquals (m12.getNumMonitorChoices (10), 1);             // the mixer alone: off only
            expectEquals (m12.getNumMonitorChoices (12), 2);             // + the Mac's speakers in an Aggregate Device
            expectEquals (m12.getNumMonitorChoices (13), 2);             // only whole pairs
            expectEquals (m12.getMonitorLabel (0), juce::String ("Off"));
            expectEquals (m12.getMonitorLabel (1), juce::String ("Out 11/12"));
            expectEquals (DeviceProfile::get (Model::model24).getMonitorChannel (1), 22);

            InternalTransport tm;
            CaptureEngine cap;
            PlaybackEngine pb (tm);                               // Model 12: 1-6 mono, 7/8 and 9/10 stereo, Main
            pb.prepare (9, 48000.0, 512);

            std::vector<std::vector<float>> in (12), out (12, std::vector<float> (512, 0.0f));
            const float* ins[12];
            float* outs[12];
            for (int i = 0; i < 12; ++i)
            {
                in[(size_t) i].assign (512, 0.01f * (float) (i + 1));   // input n plays n/100
                ins[i] = in[(size_t) i].data();
                outs[i] = out[(size_t) i].data();
            }

            auto run = [&] (int numOutputs)
            {
                for (int k = 0; k < 2; ++k)                       // the second block is settled (monitoring fades in)
                {
                    for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                    pb.process (ins, 12, outs, numOutputs, 512, 0, false, true, cap);
                }
            };

            const float mono = PlaybackEngine::monoMonitorGain;   // a mono track: -3 dB on each side of the monitor
            expectWithinAbsoluteError (juce::Decibels::gainToDecibels (mono), -3.0103f, 0.001f);

            run (12);                                             // monitor off: 11/12 silent
            expectEquals (out[10][0], 0.0f);
            expectEquals (out[11][0], 0.0f);

            pb.setMonitor (10, 1.0f);
            run (12);
            expectEquals (out[10][0], 0.0f);                      // no track chosen: silence, and the mixer as usual
            expectEquals (out[11][0], 0.0f);
            expectWithinAbsoluteError (out[0][0], 0.01f, 0.0001f);

            pb.setSoloed (2, true);                               // solo does not choose a track for the monitor
            run (12);
            expectEquals (out[10][0], 0.0f);
            pb.setSoloed (2, false);

            pb.setMonitorTracks (0xffu);                          // all tracks but Main
            run (12);
            // Left: mono 1-6 (dual mono) + 7 + 9; right: mono 1-6 + 8 + 10.
            expectWithinAbsoluteError (out[10][0], 0.21f * mono + 0.07f + 0.09f, 0.0001f);
            expectWithinAbsoluteError (out[11][0], 0.21f * mono + 0.08f + 0.10f, 0.0001f);
            expectWithinAbsoluteError (out[0][0], 0.01f, 0.0001f);       // the mixer gets what it always got
            expectWithinAbsoluteError (out[9][0], 0.10f, 0.0001f);

            pb.setMonitor (10, 0.5f);                             // the level: ramped in the first block, then steady
            run (12);
            expectWithinAbsoluteError (out[10][511], 0.5f * (0.21f * mono + 0.16f), 0.0001f);
            expectWithinAbsoluteError (out[0][0], 0.01f, 0.0001f);       // the mixer outputs do not follow the monitor level

            pb.setMonitor (10, 1.0f);
            // One track on the monitor: only that one, and the mixer still gets everything.
            pb.setMonitorTracks (1u << 2);
            run (12);
            expectWithinAbsoluteError (out[10][0], 0.03f * mono, 0.0001f);
            expectWithinAbsoluteError (out[11][0], 0.03f * mono, 0.0001f);
            for (int i = 0; i < 10; ++i)
                expectWithinAbsoluteError (out[(size_t) i][0], 0.01f * (float) (i + 1), 0.0001f);

            pb.setMonitorTracks ((1u << 2) | (1u << 6));          // two tracks: their sum, the mixer unchanged
            run (12);
            expectWithinAbsoluteError (out[10][0], 0.03f * mono + 0.07f, 0.0001f);
            expectWithinAbsoluteError (out[11][0], 0.03f * mono + 0.08f, 0.0001f);
            expectWithinAbsoluteError (out[0][0], 0.01f, 0.0001f);
            expectWithinAbsoluteError (out[2][0], 0.03f, 0.0001f);

            pb.setMonitorTracks (1u << 6);                        // a stereo track (7/8) keeps its sides
            run (12);
            expectWithinAbsoluteError (out[10][0], 0.07f, 0.0001f);
            expectWithinAbsoluteError (out[11][0], 0.08f, 0.0001f);

            pb.setMonitorTracks (1u << 2);                        // muted on the mixer: still on the monitor
            pb.setMuted (2, true);
            run (12);
            expectEquals (out[2][0], 0.0f);
            expectWithinAbsoluteError (out[10][0], 0.03f * mono, 0.0001f);
            pb.setMuted (2, false);

            pb.setSoloed (0, true);                               // another track soloed: the same
            run (12);
            expectWithinAbsoluteError (out[0][0], 0.01f, 0.0001f);
            expectEquals (out[2][0], 0.0f);
            expectWithinAbsoluteError (out[10][0], 0.03f * mono, 0.0001f);
            pb.setSoloed (0, false);

            pb.setMonitor (-1, 1.0f);                             // off: the chosen track's mute works as ever
            pb.setMuted (2, true);
            run (12);
            expectEquals (out[2][0], 0.0f);
            expectEquals (out[10][0], 0.0f);
            pb.setMuted (2, false);

            // A separate device: the signal goes to its own buffer, and no output of the mixer's device changes.
            pb.setMonitorTracks ((1u << 2) | (1u << 6));
            pb.setMonitor (PlaybackEngine::separateDevice, 0.5f);
            std::vector<float> sepL (512), sepR (512);
            float* const separate[2] = { sepL.data(), sepR.data() };

            for (int k = 0; k < 3; ++k)
            {
                for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                std::fill (sepL.begin(), sepL.end(), 0.0f);
                std::fill (sepR.begin(), sepR.end(), 0.0f);
                pb.process (ins, 12, outs, 12, 512, 0, false, true, cap, true, separate);
            }

            expectWithinAbsoluteError (sepL[0], 0.5f * (0.03f * mono + 0.07f), 0.0001f);
            expectWithinAbsoluteError (sepR[511], 0.5f * (0.03f * mono + 0.08f), 0.0001f);
            for (int i = 0; i < 10; ++i)
                expectWithinAbsoluteError (out[(size_t) i][0], 0.01f * (float) (i + 1), 0.0001f);
            expectEquals (out[10][0], 0.0f);
            run (12);                                             // the device is not there now: nothing happens
            expectEquals (out[10][0], 0.0f);

            for (const char* name : { "Model 12", "TASCAM Model 24", "Model Mixer ASIO", "Line (Model Mixer)" })
                expect (DeviceProfile::isMixerName (name));
            for (const char* name : { "MacBook Pro Speakers", "MiniFuse 2", "Headset (WH-1000XM4)" })
                expect (! DeviceProfile::isMixerName (name));

            pb.setMonitorTracks (0xffu);
            pb.setMonitor (8, 1.0f);                              // a pair of the mixer's own outputs: refused, 9/10 as usual
            run (12);
            expectWithinAbsoluteError (out[8][0], 0.09f, 0.0001f);
            expectEquals (out[10][0], 0.0f);

            pb.setMonitor (10, 1.0f);                             // the device has no 11/12 (the mixer alone): no harm
            run (10);
            expectWithinAbsoluteError (out[0][0], 0.01f, 0.0001f);
            expectEquals (out[10][0], 0.0f);

            pb.shutdown();
        }

        beginTest ("monitor output: Main's recording and live input play there, and the live input never reaches the mixer");
        {
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("ts9_monitor_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)) + ".wav");
            writeConstantWav (file, 0.5f, 48000);

            {
                InternalTransport tm;
                CaptureEngine cap;
                PlaybackEngine pb (tm);
                pb.prepare (9, 48000.0, 512);
                const int mainTrack = 8;

                Clip clip;
                clip.file = file;
                clip.timelineStart = 0;
                clip.length = 48000;
                pb.setClips (mainTrack, { clip });

                std::vector<std::vector<float>> out (12, std::vector<float> (512, 0.0f));
                float* outs[12];
                for (int i = 0; i < 12; ++i) outs[i] = out[(size_t) i].data();

                auto run = [&]
                {
                    for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                    pb.process (outs, 12, 512, 1000, true, cap);
                };

                pb.setMonitor (10, 1.0f);                         // nothing chosen: silence
                run();                                            // (the first block also settles the level)
                run();
                expectEquals (out[10][0], 0.0f);

                pb.setMonitorTracks (1u << mainTrack);
                expect (waitUntil ([&] { return pb.getBufferedUntil (mainTrack) >= 4000; }));
                run();
                expectWithinAbsoluteError (out[10][0], 0.5f, 1.0e-5f);
                expectWithinAbsoluteError (out[11][511], 0.5f, 1.0e-5f);
                for (int i = 0; i < 10; ++i)
                    expectEquals (maxAbs (out[(size_t) i], 0, 512), 0.0f);   // never to the mixer

                // The live input of Main (the mixer's mix): only on the monitor, only when nothing recorded is playing.
                std::vector<std::vector<float>> in (12, std::vector<float> (512, 0.0f));
                const float* ins[12];
                for (int i = 0; i < 12; ++i) ins[i] = in[(size_t) i].data();
                std::fill (in[10].begin(), in[10].end(), 0.2f);
                std::fill (in[11].begin(), in[11].end(), 0.3f);

                float mixerPeak = 0.0f;                           // the loudest sample on any mixer output so far
                auto runLive = [&] (bool playing, bool monitoring, bool liveMain = true)
                {
                    for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                    pb.process (ins, 12, outs, 12, 512, 1000, playing, monitoring, cap, liveMain);
                    for (int i = 0; i < 10; ++i)
                        mixerPeak = juce::jmax (mixerPeak, maxAbs (out[(size_t) i], 0, 512));
                };

                for (const bool inputMonitoring : { false, true })   // it does not depend on the input monitoring setting
                {
                    runLive (false, inputMonitoring);             // stopped: the live mix
                    expectWithinAbsoluteError (out[10][511], 0.2f, 1.0e-5f);
                    expectWithinAbsoluteError (out[11][511], 0.3f, 1.0e-5f);

                    runLive (true, inputMonitoring);              // playing: the recording, at once and without the live mix
                    expectWithinAbsoluteError (out[10][0], 0.5f, 1.0e-5f);
                    expectWithinAbsoluteError (out[11][0], 0.5f, 1.0e-5f);
                }

                runLive (false, true, false);                     // the setup check switches it off (the recording
                runLive (false, true, false);                     // fades out over 5 ms in the first block)
                expectEquals (maxAbs (out[10], 0, 512), 0.0f);
                expectEquals (mixerPeak, 0.0f);                   // nothing ever reached the mixer

                // Main also plays to USB 9/10: that pair gets the recording, never the live mix (a loop).
                pb.setMainOutput (8);
                for (int k = 0; k < 3; ++k)
                {
                    runLive (false, true);
                    expectEquals (maxAbs (out[8], 0, 512), 0.0f);
                    expectEquals (maxAbs (out[9], 0, 512), 0.0f);
                    expectWithinAbsoluteError (out[10][511], 0.2f, 1.0e-5f);

                    runLive (true, true);
                    expectWithinAbsoluteError (out[8][0], 0.5f, 1.0e-5f);
                    expectWithinAbsoluteError (out[8][511], 0.5f, 1.0e-5f);
                    expectWithinAbsoluteError (out[10][0], 0.5f, 1.0e-5f);
                }

                pb.setClips (mainTrack, {});                      // nothing recorded on Main: live while playing too
                runLive (true, true);
                expectEquals (maxAbs (out[8], 0, 512), 0.0f);
                runLive (true, true);
                expectEquals (maxAbs (out[8], 0, 512), 0.0f);
                expectWithinAbsoluteError (out[10][0], 0.2f, 1.0e-5f);

                pb.setMonitorTracks (0);                          // not chosen: no live mix anywhere
                runLive (false, true);
                expectEquals (maxAbs (out[10], 0, 512), 0.0f);
                pb.setMonitorTracks (1u << mainTrack);
                pb.setMainOutput (-1);
                pb.setClips (mainTrack, { clip });
                expect (waitUntil ([&] { run(); return std::abs (out[10][0] - 0.5f) < 1.0e-5f && std::abs (out[10][511] - 0.5f) < 1.0e-5f; }));

                pb.setMuted (mainTrack, true);                    // a hidden Main is muted: still on the monitor
                run();
                expectWithinAbsoluteError (out[10][0], 0.5f, 1.0e-5f);
                pb.setMuted (mainTrack, false);

                pb.setMonitorTracks (0);                          // nothing chosen, Main soloed: silence
                pb.setSoloed (mainTrack, true);
                run();
                run();
                expectEquals (maxAbs (out[10], 0, 512), 0.0f);

                pb.shutdown();
            }

            file.deleteFile();
        }

        beginTest ("the tracks follow the model's profile (Model 24: 18 tracks, Main to 21/22)");
        {
            InternalTransport t24;
            PlaybackEngine playback24 (t24);
            playback24.setProfile (DeviceProfile::get (Model::model24));
            playback24.prepare (DeviceProfile::get (Model::model24).numTracks, 48000.0, 512);
            expectEquals (playback24.getNumTracks(), 18);

            playback24.setMainOutput (DeviceProfile::get (Model::model24).getMainOutputChannel (11));   // USB 21/22

            // Rings are allocated lazily: only a track that has clips takes the memory.
            expectEquals (playback24.getNumTracksWithRing(), 0);

            Clip c;
            c.file = juce::File ("/nonexistent/ring-test.wav");   // the reader allocates the ring even if the file is missing
            c.timelineStart = 0;
            c.length = 48000;
            c.sourceLength = 48000;
            c.numChannels = 1;
            playback24.setClips (2, { c });

            for (int i = 0; i < 200 && playback24.getNumTracksWithRing() == 0; ++i)
                juce::Thread::sleep (10);

            expectEquals (playback24.getNumTracksWithRing(), 1);   // one track of eighteen
            playback24.shutdown();

            PlaybackEngine playback16 (t24);
            playback16.setProfile (DeviceProfile::get (Model::model16));
            playback16.prepare (DeviceProfile::get (Model::model16).numTracks, 48000.0, 512);
            expectEquals (playback16.getNumTracks(), 12);
            playback16.shutdown();
        }

        dir.deleteRecursively();
    }
};

struct WaveformPeaksTests : public juce::UnitTest
{
    WaveformPeaksTests() : juce::UnitTest ("WaveformPeaks", "ts9") {}

    void runTest() override
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("ts9_peaks_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        dir.createDirectory();

        beginTest ("min/max per 256-sample bucket");
        {
            const auto file = dir.getChildFile ("p.wav");
            {
                WavWriter w;
                expect (w.open (file, 48000));
                std::vector<float> samples;
                samples.insert (samples.end(), 256, 0.5f);
                samples.insert (samples.end(), 256, -0.25f);
                samples.insert (samples.end(), 100, 0.1f);
                samples[300] = 0.75f;   // a single peak inside the second bucket
                w.write (samples.data(), (int) samples.size());
                w.close();
            }

            const auto peaks = WaveformPeaks::build (file);
            expectEquals ((int) peaks->numSamples, 612);
            expectEquals (peaks->getNumPeaks(), 3);
            expectWithinAbsoluteError (peaks->getMin (0), 0.5f, 1.0e-5f);
            expectWithinAbsoluteError (peaks->getMax (0), 0.5f, 1.0e-5f);
            expectWithinAbsoluteError (peaks->getMin (1), -0.25f, 1.0e-5f);
            expectWithinAbsoluteError (peaks->getMax (1), 0.75f, 1.0e-5f);
            expectWithinAbsoluteError (peaks->getMax (2), 0.1f, 1.0e-5f);
        }

        beginTest ("a stereo file gives a pair per channel");
        {
            const auto file = dir.getChildFile ("stereo.wav");
            {
                WavWriter w;
                expect (w.open (file, 48000, 2));
                std::vector<float> left (300, 0.5f), right (300, -0.25f);
                right[10] = -0.75f;
                const float* planar[2] = { left.data(), right.data() };
                w.write (planar, 300);
                w.close();
            }

            const auto peaks = WaveformPeaks::build (file);
            expectEquals (peaks->numChannels, 2);
            expectEquals ((int) peaks->numSamples, 300);
            expectEquals (peaks->getNumPeaks(), 2);
            expectWithinAbsoluteError (peaks->getMax (0, 0), 0.5f, 1.0e-5f);
            expectWithinAbsoluteError (peaks->getMin (0, 1), -0.75f, 1.0e-5f);
            expectWithinAbsoluteError (peaks->getMax (0, 1), -0.25f, 1.0e-5f);
            expectWithinAbsoluteError (peaks->getMin (1, 1), -0.25f, 1.0e-5f);
        }

        beginTest ("an unreadable file gives empty peaks");
        {
            const auto peaks = WaveformPeaks::build (dir.getChildFile ("missing.wav"));
            expectEquals (peaks->getNumPeaks(), 0);
            expectEquals ((int) peaks->numSamples, 0);
        }

        dir.deleteRecursively();
    }
};

struct ClipEditTests : public juce::UnitTest
{
    ClipEditTests() : juce::UnitTest ("ClipEdit", "ts9") {}

    void runTest() override
    {
        Tempo t;   // 120 BPM, 4/4: a beat is 0.5 s, a bar 2 s

        beginTest ("dragging snaps the clip start to the grid");
        expectEquals ((int) movedClipStart (12345, 0.6, 48000.0, t, SnapValue::beat), 48000);
        expectEquals ((int) movedClipStart (12345, 1.0, 48000.0, t, SnapValue::bar), 96000);

        beginTest ("no snap moves by the exact distance");
        expectEquals ((int) movedClipStart (12345, 0.6, 48000.0, t, SnapValue::off), 12345 + 28800);

        beginTest ("a clip never moves before the start of the timeline");
        expectEquals ((int) movedClipStart (1000, -5.0, 48000.0, t, SnapValue::beat), 0);
        expectEquals ((int) movedClipStart (1000, -5.0, 48000.0, t, SnapValue::off), 0);

        beginTest ("split gives two clips that play the same audio");
        {
            Clip c;
            c.timelineStart = 1000;
            c.sourceOffset = 200;
            c.length = 4800;

            Clip a, b;
            expect (splitClip (c, 3000, a, b));
            expectEquals ((int) a.timelineStart, 1000);
            expectEquals ((int) a.sourceOffset, 200);
            expectEquals ((int) a.length, 2000);
            expectEquals ((int) b.timelineStart, 3000);
            expectEquals ((int) b.sourceOffset, 2200);
            expectEquals ((int) b.length, 2800);
            expectEquals ((int) b.timelineEnd(), (int) c.timelineEnd());

            expect (! splitClip (c, 1010, a, b));      // too close to the start
            expect (! splitClip (c, 5790, a, b));      // too close to the end
            expect (! splitClip (c, 99999, a, b));     // outside the clip
        }

        beginTest ("trimming the start keeps the audio in place");
        {
            Clip c;
            c.timelineStart = 1000;
            c.sourceOffset = 200;
            c.length = 1000;

            auto inward = trimClipStart (c, 1500);
            expectEquals ((int) inward.timelineStart, 1500);
            expectEquals ((int) inward.sourceOffset, 700);
            expectEquals ((int) inward.timelineEnd(), 2000);

            auto outward = trimClipStart (c, 500);     // cannot go past the start of the file
            expectEquals ((int) outward.timelineStart, 800);
            expectEquals ((int) outward.sourceOffset, 0);
            expectEquals ((int) outward.timelineEnd(), 2000);

            auto tooFar = trimClipStart (c, 5000);     // always keeps a minimum length
            expectEquals ((int) tooFar.length, (int) minClipSamples);
        }

        beginTest ("trimming the end is limited by the file length");
        {
            Clip c;
            c.timelineStart = 0;
            c.sourceOffset = 100;
            c.length = 1000;
            c.sourceLength = 1500;

            expectEquals ((int) trimClipEnd (c, 700).length, 700);
            expectEquals ((int) trimClipEnd (c, 5000).length, 1400);
            expectEquals ((int) trimClipEnd (c, 10).length, (int) minClipSamples);

            c.sourceLength = 0;                        // unknown file length: no upper limit
            expectEquals ((int) trimClipEnd (c, 5000).length, 5000);
        }

        beginTest ("paste puts a copy at the position, keeping the audio");
        {
            Clip c;
            c.file = juce::File ("/tmp/x.wav");
            c.timelineStart = 1000;
            c.sourceOffset = 200;
            c.length = 4800;
            c.sourceLength = 9000;

            const auto p = pastedClip (c, 20000);
            expectEquals ((int) p.timelineStart, 20000);
            expectEquals ((int) p.sourceOffset, 200);
            expectEquals ((int) p.length, 4800);
            expectEquals ((int) p.sourceLength, 9000);
            expect (p.file == c.file);

            expectEquals ((int) pastedClip (c, -50).timelineStart, 0);

            // A copy of a locked clip is not locked (paste, duplicate and the Ctrl-drag copy all start from this).
            c.locked = true;
            expect (! pastedClip (c, 20000).locked);
            expect (! duplicatedClip (c).locked);

            auto unlocked = c;
            unlocked.locked = false;
            expect (c != unlocked);   // locking is a change of the clip, so Undo and the changed-song mark see it
        }

        beginTest ("duplicate lands directly after the clip");
        {
            Clip c;
            c.timelineStart = 1000;
            c.sourceOffset = 200;
            c.length = 4800;

            const auto d = duplicatedClip (c);
            expectEquals ((int) d.timelineStart, 5800);
            expectEquals ((int) d.sourceOffset, 200);
            expectEquals ((int) d.length, 4800);
            expect (d != c);
        }

        beginTest ("a mono file on a stereo track is dual mono, a stereo file on a mono track is mixed");
        {
            expect (getChannelConversion (1, 1) == ChannelConversion::none);
            expect (getChannelConversion (2, 2) == ChannelConversion::none);
            expect (getChannelConversion (1, 2) == ChannelConversion::dualMono);
            expect (getChannelConversion (2, 1) == ChannelConversion::mixToMono);

            Clip mono, stereo;
            stereo.numChannels = 2;
            expect (mono != stereo);
        }

        beginTest ("a punch plays in from where the playhead is before the punch-in, otherwise from the pre-roll");
        {
            const juce::int64 punchIn = 400000, preRoll = 192000;   // 2 bars at 120 BPM, 48 kHz

            expectEquals ((int) punchPreRollPosition (punchIn, preRoll), 208000);
            expectEquals ((int) punchPreRollPosition (100000, preRoll), 0);           // never before the start
            expectEquals ((int) punchPreRollPosition (punchIn, 0), 400000);           // no pre-roll

            expectEquals ((int) punchPlayStart (0, punchIn, preRoll), 0);             // placed earlier than the pre-roll: longer lead-in
            expectEquals ((int) punchPlayStart (300000, punchIn, preRoll), 300000);   // between the pre-roll position and the punch-in
            expectEquals ((int) punchPlayStart (399999, punchIn, preRoll), 399999);
            expectEquals ((int) punchPlayStart (punchIn, punchIn, preRoll), 208000);  // at or after the punch-in: the pre-roll position
            expectEquals ((int) punchPlayStart (900000, punchIn, preRoll), 208000);
            expectEquals ((int) punchPlayStart (100000, 100000, preRoll), 0);
        }

        beginTest ("snapToSamples");
        expectEquals ((int) snapToSamples (30000, 48000.0, t, SnapValue::beat), 24000);
        expectEquals ((int) snapToSamples (-500, 48000.0, t, SnapValue::off), 0);
    }
};

struct ClipFadeTests : public juce::UnitTest
{
    ClipFadeTests() : juce::UnitTest ("ClipFade", "ts9") {}

    void runTest() override
    {
        beginTest ("the minimum crossfade is 10 ms");
        expectEquals ((int) minCrossfadeSamples (48000.0), 480);
        expectEquals ((int) minCrossfadeSamples (44100.0), 441);

        beginTest ("fades stay inside the clip");
        {
            Clip c;
            c.length = 1000;
            c.fadeInSamples = 300;
            c.fadeOutSamples = 200;

            expectEquals ((int) withFadeIn (c, 5000).fadeInSamples, 800);    // leaves room for the fade-out
            expectEquals ((int) withFadeOut (c, 5000).fadeOutSamples, 700);
            expectEquals ((int) withFadeIn (c, -5).fadeInSamples, 0);
            expectEquals ((int) withFadeOut (c, -5).fadeOutSamples, 0);

            c.fadeInSamples = 900;
            c.fadeOutSamples = 900;
            const auto k = clampFades (c);
            expectEquals ((int) k.fadeInSamples, 900);
            expectEquals ((int) k.fadeOutSamples, 100);
        }

        beginTest ("a fade changes the clip, so it counts as an edit");
        {
            Clip c;
            c.length = 1000;
            expect (c != withFadeIn (c, 10));
            expect (c != withFadeOut (c, 10));
        }

        beginTest ("linear fades on an edge that does not crossfade");
        {
            Clip c;
            c.timelineStart = 100;
            c.length = 1000;
            c.fadeInSamples = 100;
            c.fadeOutSamples = 200;

            std::vector<float> g (1200), m (1200);
            computeClipGains (c, false, false, 480, 0, 1200, g.data(), m.data());

            expectEquals (g[50], 0.0f);                        // before the clip
            expectEquals (m[50], 0.0f);
            expectWithinAbsoluteError (g[100], 0.5f / 100.0f, 1.0e-6f);
            expectWithinAbsoluteError (g[199], 99.5f / 100.0f, 1.0e-6f);
            expectEquals (g[200], 1.0f);
            expectEquals (g[600], 1.0f);
            expectWithinAbsoluteError (g[1099], 0.5f / 200.0f, 1.0e-6f);   // the last sample
            expectEquals (g[1100], 0.0f);                      // after the clip

            for (int i = 100; i < 1100; ++i)
                expectEquals (m[(size_t) i], 1.0f);            // no crossfade: the clip just replaces
        }

        beginTest ("a crossfading edge ramps the mask, not the gain, and is at least 10 ms");
        {
            Clip c;
            c.timelineStart = 0;
            c.length = 2000;

            std::vector<float> g (2000), m (2000);
            computeClipGains (c, true, true, 480, 0, 2000, g.data(), m.data());

            expectEquals (g[0], 1.0f);
            expectWithinAbsoluteError (m[0], 0.5f / 480.0f, 1.0e-6f);
            expectEquals (m[480], 1.0f);
            expectEquals (m[1519], 1.0f);
            expectWithinAbsoluteError (m[1999], 0.5f / 480.0f, 1.0e-6f);
        }

        beginTest ("a longer user fade-in becomes the crossfade length");
        {
            Clip c;
            c.length = 5000;
            c.fadeInSamples = 1000;
            const auto e = effectiveEdgeLengths (c, true, true, 480);
            expectEquals ((int) e.in, 1000);
            expectEquals ((int) e.out, 480);
        }

        beginTest ("ramps that would overlap are shortened in proportion");
        {
            Clip c;
            c.length = 600;
            const auto e = effectiveEdgeLengths (c, true, true, 480);
            expectEquals ((int) e.in, 300);
            expectEquals ((int) e.out, 300);
        }

        beginTest ("only an edge with an earlier clip underneath crossfades");
        {
            auto make = [] (juce::int64 start, juce::int64 length)
            {
                Clip c;
                c.timelineStart = start;
                c.length = length;
                return c;
            };

            const std::vector<Clip> overlapping { make (0, 3000), make (500, 1000) };   // 2nd lies inside the 1st
            expect (! needsCrossfadeIn (overlapping, 0));
            expect (needsCrossfadeIn (overlapping, 1));
            expect (needsCrossfadeOut (overlapping, 1));

            const std::vector<Clip> adjacent { make (0, 1000), make (1000, 1000) };     // touching, not overlapping
            expect (! needsCrossfadeIn (adjacent, 1));
            expect (! needsCrossfadeOut (adjacent, 0));

            const std::vector<Clip> sameEnd { make (0, 1000), make (500, 500) };        // both end at 1000
            expect (needsCrossfadeIn (sameEnd, 1));
            expect (! needsCrossfadeOut (sameEnd, 1));
        }

        beginTest ("mixing: mask 0 keeps what is underneath, mask 1 replaces it, in between is equal power");
        {
            const float clip[3] = { 0.5f, 0.5f, 0.5f };
            const float gain[3] = { 1.0f, 1.0f, 1.0f };
            const float mask[3] = { 0.0f, 1.0f, 0.5f };
            float dest[3] = { 1.0f, 1.0f, 1.0f };

            mixClip (dest, clip, gain, mask, 3);
            expectWithinAbsoluteError (dest[0], 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (dest[1], 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (dest[2], 0.70710678f * 1.5f, 1.0e-4f);
        }

        beginTest ("a split keeps the fade-in on the left half and the fade-out on the right half");
        {
            Clip c;
            c.timelineStart = 0;
            c.length = 4800;
            c.fadeInSamples = 100;
            c.fadeOutSamples = 200;

            Clip a, b;
            expect (splitClip (c, 3000, a, b));
            expectEquals ((int) a.fadeInSamples, 100);
            expectEquals ((int) a.fadeOutSamples, 0);
            expectEquals ((int) b.fadeInSamples, 0);
            expectEquals ((int) b.fadeOutSamples, 200);
        }

        beginTest ("trimming shortens the fades that no longer fit");
        {
            Clip c;
            c.timelineStart = 0;
            c.length = 1000;
            c.sourceLength = 1000;
            c.fadeInSamples = 600;
            c.fadeOutSamples = 300;

            const auto t = trimClipEnd (c, 700);
            expectEquals ((int) t.length, 700);
            expectEquals ((int) t.fadeInSamples, 600);
            expectEquals ((int) t.fadeOutSamples, 100);

            const auto s = trimClipStart (c, 800);
            expectEquals ((int) s.length, 200);
            expectEquals ((int) s.fadeInSamples, 200);
            expectEquals ((int) s.fadeOutSamples, 0);
        }

        beginTest ("paste and duplicate keep the fades");
        {
            Clip c;
            c.length = 1000;
            c.fadeInSamples = 50;
            c.fadeOutSamples = 70;
            expectEquals ((int) pastedClip (c, 5000).fadeInSamples, 50);
            expectEquals ((int) duplicatedClip (c).fadeOutSamples, 70);
        }
    }
};

struct MergeClipsTests : public juce::UnitTest
{
    MergeClipsTests() : juce::UnitTest ("MergeClips", "ts9") {}

    static void writeConstant (const juce::File& f, float value, int numSamples, int channels)
    {
        WavWriter w;
        w.open (f, 48000, channels);
        std::vector<float> samples ((size_t) numSamples, value);
        const float* planar[2] = { samples.data(), samples.data() };
        w.write (planar, numSamples);
        w.close();
    }

    static juce::AudioBuffer<float> readAll (const juce::File& f, int& channels, juce::int64& length)
    {
        juce::AudioFormatManager formats;
        formats.registerFormat (new juce::WavAudioFormat(), true);
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));

        juce::AudioBuffer<float> buffer;

        if (reader == nullptr)
        {
            channels = 0;
            length = 0;
            return buffer;
        }

        channels = (int) reader->numChannels;
        length = reader->lengthInSamples;
        buffer.setSize (channels, (int) length);
        reader->read (&buffer, 0, (int) length, 0, true, true);
        return buffer;
    }

    void runTest() override
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("ts9_merge_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        dir.createDirectory();

        const auto fileA = dir.getChildFile ("a.wav");
        const auto fileB = dir.getChildFile ("b.wav");
        writeConstant (fileA, 0.5f, 4800, 1);
        writeConstant (fileB, 0.25f, 4800, 1);

        Clip a, b;
        a.file = fileA;
        a.timelineStart = 0;
        a.length = 4800;
        b.file = fileB;
        b.timelineStart = 4000;      // overlaps a by 800 samples: b is on top and crossfades in
        b.length = 4800;

        beginTest ("merging renders the clips as they play into one new mono file");
        {
            const auto out = dir.getChildFile ("merged-mono.wav");
            const auto result = mergeClipsToFile ({ a, b }, 1, 48000.0, out);

            expect (result.ok);
            expectEquals (result.missingClips, 0);
            expect (result.clip.file == out);
            expectEquals ((int) result.clip.timelineStart, 0);
            expectEquals ((int) result.clip.length, 8800);        // first start to last end
            expectEquals ((int) result.clip.sourceLength, 8800);
            expectEquals ((int) result.clip.sourceOffset, 0);
            expectEquals (result.clip.numChannels, 1);

            int channels = 0;
            juce::int64 length = 0;
            const auto audio = readAll (out, channels, length);
            expectEquals (channels, 1);
            expectEquals ((int) length, 8800);

            expectWithinAbsoluteError (audio.getSample (0, 100), 0.5f, 1.0e-5f);     // only a
            expectWithinAbsoluteError (audio.getSample (0, 3900), 0.5f, 1.0e-5f);
            expectWithinAbsoluteError (audio.getSample (0, 4600), 0.25f, 1.0e-5f);   // b, after the 10 ms crossfade (480 samples)
            expectWithinAbsoluteError (audio.getSample (0, 8000), 0.25f, 1.0e-5f);   // only b
            expectWithinAbsoluteError (audio.getSample (0, 8799), 0.25f, 1.0e-5f);

            const float mid = audio.getSample (0, 4000 + 240);                       // half way through the crossfade
            const float m = 240.5f / 480.0f;
            const float expected = 0.5f * std::cos (m * juce::MathConstants<float>::halfPi)
                                 + 0.25f * std::sin (m * juce::MathConstants<float>::halfPi);
            expectWithinAbsoluteError (mid, expected, 1.0e-3f);
        }

        beginTest ("merging on a stereo track makes a stereo file, with mono clips as dual mono");
        {
            const auto out = dir.getChildFile ("merged-stereo.wav");
            const auto result = mergeClipsToFile ({ a }, 2, 48000.0, out);
            expect (result.ok);
            expectEquals (result.clip.numChannels, 2);

            int channels = 0;
            juce::int64 length = 0;
            const auto audio = readAll (out, channels, length);
            expectEquals (channels, 2);
            expectEquals ((int) length, 4800);
            expectWithinAbsoluteError (audio.getSample (0, 1000), 0.5f, 1.0e-5f);
            expectWithinAbsoluteError (audio.getSample (1, 1000), 0.5f, 1.0e-5f);
        }

        beginTest ("a stereo clip merged on a mono track is mixed down");
        {
            const auto stereo = dir.getChildFile ("s.wav");
            {
                WavWriter w;
                w.open (stereo, 48000, 2);
                std::vector<float> l (2000, 0.5f), r (2000, -0.25f);
                const float* planar[2] = { l.data(), r.data() };
                w.write (planar, 2000);
                w.close();
            }

            Clip s;
            s.file = stereo;
            s.length = 2000;
            s.numChannels = 2;

            const auto out = dir.getChildFile ("merged-down.wav");
            expect (mergeClipsToFile ({ s }, 1, 48000.0, out).ok);

            int channels = 0;
            juce::int64 length = 0;
            const auto audio = readAll (out, channels, length);
            expectEquals (channels, 1);
            expectWithinAbsoluteError (audio.getSample (0, 500), 0.125f, 1.0e-5f);
        }

        beginTest ("the merged clip starts where the earliest clip starts, gaps stay silent");
        {
            Clip late = b;
            late.timelineStart = 10000;
            Clip early = a;
            early.timelineStart = 2000;

            const auto out = dir.getChildFile ("merged-gap.wav");
            const auto result = mergeClipsToFile ({ late, early }, 1, 48000.0, out);   // not in time order
            expect (result.ok);
            expectEquals ((int) result.clip.timelineStart, 2000);
            expectEquals ((int) result.clip.timelineEnd(), 14800);

            int channels = 0;
            juce::int64 length = 0;
            const auto audio = readAll (out, channels, length);
            expectEquals ((int) length, 12800);
            expectWithinAbsoluteError (audio.getSample (0, 100), 0.5f, 1.0e-5f);     // early
            expectEquals (audio.getSample (0, 6000), 0.0f);                          // the gap, 2000 + 6000 = 8000 on the timeline
            expectWithinAbsoluteError (audio.getSample (0, 10000), 0.25f, 1.0e-5f);  // late
        }

        beginTest ("a clip whose file is missing comes out silent and is reported");
        {
            Clip gone = b;
            gone.file = dir.getChildFile ("missing.wav");

            const auto out = dir.getChildFile ("merged-missing.wav");
            const auto result = mergeClipsToFile ({ a, gone }, 1, 48000.0, out);
            expect (result.ok);
            expectEquals (result.missingClips, 1);
        }

        beginTest ("nothing to merge is an error and leaves no file");
        {
            const auto out = dir.getChildFile ("none.wav");
            expect (! mergeClipsToFile ({}, 1, 48000.0, out).ok);
            expect (! out.existsAsFile());
            expect (! mergeClipsToFile ({ a }, 3, 48000.0, out).ok);   // not a Model 12 channel count
        }

        dir.deleteRecursively();
    }
};

struct TakesTests : public juce::UnitTest
{
    TakesTests() : juce::UnitTest ("Takes", "ts9") {}

    static Clip make (juce::int64 start, juce::int64 length, juce::int64 sourceOffset = 0)
    {
        Clip c;
        c.file = juce::File ("/tmp/take.wav");
        c.timelineStart = start;
        c.length = length;
        c.sourceOffset = sourceOffset;
        c.sourceLength = sourceOffset + length;
        return c;
    }

    void runTest() override
    {
        beginTest ("a segment of a take keeps the audio in place");
        {
            const Clip take = make (1000, 5000, 200);       // timeline 1000..6000, file samples 200..5200

            Clip seg;
            expect (takeSegment (take, 2000, 3000, seg));
            expectEquals ((int) seg.timelineStart, 2000);
            expectEquals ((int) seg.sourceOffset, 1200);    // 200 + (2000 - 1000)
            expectEquals ((int) seg.length, 1000);
            expect (seg.file == take.file);

            expect (takeSegment (take, 0, 1500, seg));      // limited to the take: starts where the take starts
            expectEquals ((int) seg.timelineStart, 1000);
            expectEquals ((int) seg.sourceOffset, 200);
            expectEquals ((int) seg.length, 500);

            expect (takeSegment (take, 5500, 99999, seg));  // and ends where it ends
            expectEquals ((int) seg.timelineEnd(), 6000);

            expect (! takeSegment (take, 7000, 8000, seg)); // outside the take
            expect (! takeSegment (take, 2000, 2030, seg)); // shorter than the minimum clip
            expect (! takeSegment (take, 3000, 2000, seg)); // backwards
        }

        beginTest ("a take segment has no fades of its own");
        {
            Clip take = make (0, 5000);
            take.fadeInSamples = 100;
            take.fadeOutSamples = 100;

            Clip seg;
            expect (takeSegment (take, 1000, 2000, seg));
            expectEquals ((int) seg.fadeInSamples, 0);
            expectEquals ((int) seg.fadeOutSamples, 0);
        }

        beginTest ("comping into the middle of a clip splits it and leaves a crossfade overlap");
        {
            Clip base = make (0, 10000);
            base.fadeInSamples = 50;
            base.fadeOutSamples = 60;

            const Clip segment = make (2000, 2000, 2000);
            const auto result = insertCompSegment ({ base }, segment, 100);

            expectEquals ((int) result.size(), 3);
            expectEquals ((int) result[0].timelineStart, 0);
            expectEquals ((int) result[0].length, 2100);            // runs 100 samples under the start of the segment
            expectEquals ((int) result[0].fadeInSamples, 50);       // keeps its own fade-in
            expectEquals ((int) result[0].fadeOutSamples, 0);       // the cut end is covered by the crossfade

            expectEquals ((int) result[1].timelineStart, 3900);     // starts 100 samples under the end of the segment
            expectEquals ((int) result[1].sourceOffset, 3900);      // still the same audio in the same place
            expectEquals ((int) result[1].timelineEnd(), 10000);
            expectEquals ((int) result[1].fadeInSamples, 0);
            expectEquals ((int) result[1].fadeOutSamples, 60);

            expect (result[2] == segment);                          // the segment is on top

            expect (needsCrossfadeIn (result, 2));                  // so it crossfades in and out
            expect (needsCrossfadeOut (result, 2));
        }

        beginTest ("comping over the edge of a clip trims it, and clips inside the range disappear");
        {
            const Clip a = make (0, 1000), inside = make (1500, 300), b = make (2500, 3000);
            const Clip segment = make (500, 3000, 500);             // 500..3500
            const auto result = insertCompSegment ({ a, inside, b }, segment, 100);

            expectEquals ((int) result.size(), 3);                  // a (cut), b (cut), segment
            expectEquals ((int) result[0].timelineEnd(), 600);
            expectEquals ((int) result[1].timelineStart, 3400);
            expectEquals ((int) result[1].timelineEnd(), 5500);
            expect (result[2] == segment);
        }

        beginTest ("a clip clear of the segment is left alone, and a very short segment cuts nothing");
        {
            const Clip far = make (20000, 1000);
            auto result = insertCompSegment ({ far }, make (0, 1000), 100);
            expectEquals ((int) result.size(), 2);
            expect (result[0] == far);

            const Clip under = make (0, 10000);
            result = insertCompSegment ({ under }, make (4000, 150, 4000), 100);   // shorter than two crossfades
            expectEquals ((int) result.size(), 2);
            expect (result[0] == under);
        }

        beginTest ("a track starts without takes and takes are numbered");
        {
            Project p;
            for (int i = 0; i < 9; ++i)
            {
                expect (p.getTrack (i).takes.empty());
                expect (! p.getTrack (i).takesExpanded);
                expectEquals (p.getTrack (i).nextTakeNumber, 1);
            }

            expectEquals (maxTakesPerTrack, 16);
        }

        beginTest ("undo and redo restore the takes with the clips");
        {
            Project p;
            EditHistory h;
            auto& t = p.getTrack (2);

            const auto clipsBefore = t.clips;
            const auto takesBefore = t.takes;

            Take take;
            take.number = 1;
            take.name = "Take 1";
            take.clip = make (0, 1000);
            t.takes.push_back (take);
            t.clips.push_back (take.clip);
            h.record (2, clipsBefore, t.clips, takesBefore, t.takes, "Record take");

            // deleting the take: the comp clip stays
            const auto clipsMid = t.clips;
            const auto takesMid = t.takes;
            t.takes.clear();
            h.record (2, clipsMid, t.clips, takesMid, t.takes, "Delete Take 1");   // only the takes changed

            expect (h.canUndo());
            h.undo (p);
            expectEquals ((int) t.takes.size(), 1);
            expectEquals ((int) t.clips.size(), 1);

            h.undo (p);
            expectEquals ((int) t.takes.size(), 0);
            expectEquals ((int) t.clips.size(), 0);

            h.redo (p);
            expectEquals ((int) t.takes.size(), 1);
            expectEquals (t.takes[0].name, juce::String ("Take 1"));
            expectEquals ((int) t.clips.size(), 1);

            h.redo (p);
            expectEquals ((int) t.takes.size(), 0);
            expectEquals ((int) t.clips.size(), 1);                 // the comp clip survives the deleted take
        }

        beginTest ("an edit that changed neither clips nor takes is not recorded");
        {
            Project p;
            EditHistory h;
            h.record (0, p.getTrack (0).clips, p.getTrack (0).clips, p.getTrack (0).takes, p.getTrack (0).takes, "Nothing");
            expect (! h.canUndo());
        }
    }
};

struct EditHistoryTests : public juce::UnitTest
{
    EditHistoryTests() : juce::UnitTest ("EditHistory", "ts9") {}

    static Clip makeClip (juce::int64 start)
    {
        Clip c;
        c.timelineStart = start;
        c.length = 1000;
        return c;
    }

    void runTest() override
    {
        Project p;
        EditHistory h;
        auto& clips = p.getTrack (0).clips;

        beginTest ("undo and redo walk through the edits");
        {
            auto before = clips;
            clips.push_back (makeClip (0));
            h.record (0, before, clips, "Add A");

            before = clips;
            clips.push_back (makeClip (5000));
            h.record (0, before, clips, "Add B");

            expect (h.canUndo());
            expect (! h.canRedo());
            expectEquals (h.getUndoName(), juce::String ("Add B"));

            const auto changed = h.undo (p);
            expectEquals ((int) changed.size(), 1);
            expectEquals ((int) p.getTrack (0).clips.size(), 1);
            expectEquals (h.getRedoName(), juce::String ("Add B"));

            h.undo (p);
            expectEquals ((int) p.getTrack (0).clips.size(), 0);
            expect (! h.canUndo());
            expect (h.undo (p).empty());

            h.redo (p);
            h.redo (p);
            expectEquals ((int) p.getTrack (0).clips.size(), 2);
            expect (! h.canRedo());
        }

        beginTest ("a new edit clears the redo list");
        {
            h.undo (p);
            expect (h.canRedo());

            const auto before = p.getTrack (0).clips;
            p.getTrack (0).clips.clear();
            h.record (0, before, p.getTrack (0).clips, "Delete");
            expect (! h.canRedo());
        }

        beginTest ("an edit that changed nothing is not recorded");
        {
            EditHistory empty;
            empty.record (0, p.getTrack (0).clips, p.getTrack (0).clips, "Nothing");
            expect (! empty.canUndo());
        }

        beginTest ("grouped edits are undone together");
        {
            Project q;
            EditHistory g;

            g.beginGroup();
            for (int track = 0; track < 3; ++track)
            {
                auto& c = q.getTrack (track).clips;
                const auto before = c;
                c.push_back (makeClip (100));
                g.record (track, before, c, "Record take");
            }
            g.endGroup();

            const auto changed = g.undo (q);
            expectEquals ((int) changed.size(), 3);
            for (int track = 0; track < 3; ++track)
                expect (q.getTrack (track).clips.empty());

            expect (! g.canUndo());
            expectEquals ((int) g.redo (q).size(), 3);
            expectEquals ((int) q.getTrack (2).clips.size(), 1);
        }
    }
};

struct LivePeaksTests : public juce::UnitTest
{
    LivePeaksTests() : juce::UnitTest ("LivePeaks", "ts9") {}

    void runTest() override
    {
        beginTest ("buckets fill across several add() calls");
        LivePeaks live;
        std::vector<float> a (100, 0.5f), b (200, -1.0f);
        live.add (a.data(), 100);
        live.add (b.data(), 200);

        live.read ([this] (const WaveformPeaks& p)
        {
            expectEquals ((int) p.numSamples, 300);
            expectEquals (p.getNumPeaks(), 1);   // 256 samples are complete, 44 are still pending
            expectEquals (p.getMin (0), -1.0f);
            expectEquals (p.getMax (0), 0.5f);
        });

        beginTest ("the snapshot includes the unfinished bucket");
        const auto snap = live.snapshot();
        expectEquals (snap->getNumPeaks(), 2);
        expectEquals (snap->getMin (1), -1.0f);
        expectEquals (snap->getMax (1), -1.0f);

        beginTest ("reset starts from nothing");
        live.reset();
        expectEquals ((int) live.snapshot()->numSamples, 0);
        expectEquals (live.snapshot()->getNumPeaks(), 0);

        beginTest ("stereo peaks keep a min/max pair per channel");
        {
            LivePeaks stereo;
            stereo.reset (2);

            std::vector<float> left (300, 0.5f), right (300, -1.0f);
            const float* planar[2] = { left.data(), right.data() };
            stereo.add (planar, 300);

            stereo.read ([this] (const WaveformPeaks& p)
            {
                expectEquals (p.numChannels, 2);
                expectEquals (p.getNumPeaks(), 1);
                expectEquals (p.getMax (0, 0), 0.5f);
                expectEquals (p.getMin (0, 1), -1.0f);
            });

            const auto snap2 = stereo.snapshot();
            expectEquals (snap2->getNumPeaks(), 2);
            expectEquals (snap2->getMax (1, 0), 0.5f);
            expectEquals (snap2->getMin (1, 1), -1.0f);
        }
    }
};

struct AppPathsTests : public juce::UnitTest
{
    AppPathsTests() : juce::UnitTest ("AppPaths", "ts9") {}

    void runTest() override
    {
        auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("ts9_paths_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        const auto appData = root.getChildFile ("appdata");
        appData.createDirectory();

        beginTest ("names and locations");
        {
            expectEquals (juce::String (apppaths::productName), juce::String ("Aravel"));
            expectEquals (apppaths::getSettingsFile().getFileName(), juce::String ("settings.xml"));
            expectEquals (apppaths::getSettingsFolder().getFileName(), juce::String ("Aravel"));
            expectEquals (apppaths::getSongsFolder().getFileName(), juce::String ("Song"));
            expectEquals (apppaths::getSongsFolder().getParentDirectory().getFileName(), juce::String ("Aravel"));
            expectEquals (apppaths::getPresetsFolder().getFileName(), juce::String ("Presets"));
            expectEquals (juce::String (apppaths::presetFileExtension), juce::String (".preset"));
            expectEquals (apppaths::getTemplatesFolder().getFileName(), juce::String ("Templates"));
            expectEquals (juce::String (apppaths::templateFileExtension), juce::String (".template"));
            expect (apppaths::getPresetsFolder().getParentDirectory() == apppaths::getSongsFolder().getParentDirectory());
            expect (apppaths::getTemplatesFolder().getParentDirectory() == apppaths::getSongsFolder().getParentDirectory());
            expectEquals (apppaths::getScratchProjectFolder().getFileName(), juce::String ("Untitled"));
            expect (apppaths::getScratchProjectFolder().getParentDirectory() == apppaths::getSongsFolder());
        }

        beginTest ("nothing to migrate");
        {
            const auto r = apppaths::migrateLegacyData (appData);
            expect (! r.settingsCopied);
            expect (! appData.getChildFile ("Aravel").exists());
        }

        beginTest ("settings are copied from the newest earlier name");
        {
            appData.getChildFile ("TapeStudio9").createDirectory();
            appData.getChildFile ("Aravel-12").createDirectory();
            expect (appData.getChildFile ("TapeStudio9").getChildFile ("settings.xml").replaceWithText ("<ts9/>"));
            expect (appData.getChildFile ("Aravel-12").getChildFile ("settings.xml").replaceWithText ("<a12/>"));

            const auto r = apppaths::migrateLegacyData (appData);
            expect (r.settingsCopied);

            expectEquals (appData.getChildFile ("Aravel").getChildFile ("settings.xml").loadFileAsString(), juce::String ("<a12/>"));   // Aravel-12 wins
            expect (appData.getChildFile ("Aravel-12").getChildFile ("settings.xml").existsAsFile());       // copied, not moved
            expect (appData.getChildFile ("TapeStudio9").getChildFile ("settings.xml").existsAsFile());
        }

        beginTest ("a second run changes nothing and nothing is overwritten");
        {
            expect (appData.getChildFile ("Aravel").getChildFile ("settings.xml").replaceWithText ("<new/>"));
            const auto r = apppaths::migrateLegacyData (appData);
            expect (! r.settingsCopied);
            expectEquals (appData.getChildFile ("Aravel").getChildFile ("settings.xml").loadFileAsString(), juce::String ("<new/>"));
        }

        beginTest ("TapeStudio9 settings are used when it is the only earlier name");
        {
            const auto otherAppData = root.getChildFile ("appdata2");
            otherAppData.getChildFile ("TapeStudio9").createDirectory();
            expect (otherAppData.getChildFile ("TapeStudio9").getChildFile ("settings.xml").replaceWithText ("<ts9/>"));

            const auto r = apppaths::migrateLegacyData (otherAppData);
            expect (r.settingsCopied);
            expectEquals (otherAppData.getChildFile ("Aravel").getChildFile ("settings.xml").loadFileAsString(), juce::String ("<ts9/>"));
        }

        root.deleteRecursively();
    }
};

struct ProjectFileTests : public juce::UnitTest
{
    ProjectFileTests() : juce::UnitTest ("ProjectFile", "ts9") {}

    static Clip makeClip (const juce::File& file, juce::int64 start, juce::int64 length, int channels)
    {
        Clip c;
        c.file = file;
        c.timelineStart = start;
        c.sourceOffset = 100;
        c.length = length;
        c.sourceLength = length + 150;
        c.fadeInSamples = 10;
        c.fadeOutSamples = 20;
        c.numChannels = channels;
        return c;
    }

    static void touch (const juce::File& f)
    {
        f.getParentDirectory().createDirectory();
        f.replaceWithText ("x");
    }

    void runTest() override
    {
        auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("ts9_project_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        root.createDirectory();

        const auto folder = root.getChildFile ("My Song");
        const auto audio = projectfile::getAudioFolder (folder);
        const auto existing = audio.getChildFile ("take-1").getChildFile ("track-01.wav");
        const auto missing = audio.getChildFile ("take-1").getChildFile ("track-02.wav");
        const auto elsewhere = root.getChildFile ("elsewhere").getChildFile ("x.wav");
        touch (existing);

        Project p;
        p.tempo.bpm = 97.5;
        p.tempo.signature = { 3, 8 };
        p.songStart = 48000;
        p.songEnd = 480000;
        p.punchIn = 96000;
        p.punchOut = 192000;
        p.punchEnabled = true;
        {
            auto& t = p.getTrack (0);
            t.name = "Kick";
            t.recordArmed = true;
            t.muted = true;
            t.heightMultiplier = 2;
            t.takesExpanded = true;
            t.clips.push_back (makeClip (existing, 0, 1000, 1));
            t.clips.push_back (makeClip (missing, 2000, 500, 1));

            Take take;
            take.number = 3;
            take.name = "Take 3";
            take.clip = makeClip (existing, 0, 1000, 1);
            take.clip.fadeInSamples = 0;
            take.clip.fadeOutSamples = 0;
            t.takes.push_back (take);
            t.nextTakeNumber = 4;
        }
        {
            auto& t = p.getTrack (6);   // the stereo pair 7/8
            t.soloed = true;
            t.monitored = true;
            t.clips.push_back (makeClip (elsewhere, 100, 300, 2));
        }

        const auto text = projectfile::toJsonString (p, folder, 48000.0);

        beginTest ("round trip");
        {
            Project q;
            const auto r = projectfile::fromJsonString (text, folder, q);
            expect (r.ok);
            expect (r.sampleRate == 48000.0);
            expect (q.tempo.bpm == 97.5);
            expectEquals (q.tempo.signature.numerator, 3);
            expectEquals (q.tempo.signature.denominator, 8);
            expect (q.songStart == p.songStart);
            expect (q.songEnd == p.songEnd);
            expect (q.punchIn == p.punchIn);
            expect (q.punchOut == p.punchOut);
            expect (q.punchEnabled);
            expectEquals (q.name, juce::String ("My Song"));

            for (const auto model : { Model::model12, Model::model16, Model::model24 })   // the headphones: Main by default
            {
                const Project fresh (model);

                for (int i = 0; i < fresh.getNumTracks(); ++i)
                    expect (fresh.getTrack (i).monitored == fresh.getTrack (i).isMain);
            }

            {
                // A song from before the monitor output has no "listen": Main is on. A saved "off" stays off.
                Project old, off;
                const auto without = text.replace ("\"listen\"", "\"unknownToOldSongs\"");
                expect (without != text);
                expect (projectfile::fromJsonString (without, folder, old).ok);
                expect (old.getTrack (8).monitored);
                expect (! old.getTrack (6).monitored);

                Project silent;
                silent.getTrack (8).monitored = false;
                expect (projectfile::fromJsonString (projectfile::toJsonString (silent, folder, 48000.0), folder, off).ok);
                expect (! off.getTrack (8).monitored);
            }

            for (int i = 0; i < p.getNumTracks(); ++i)
            {
                const auto& a = p.getTrack (i);
                const auto& b = q.getTrack (i);
                expectEquals (b.name, a.name);
                expect (b.recordArmed == a.recordArmed);
                expect (b.muted == a.muted);
                expect (b.soloed == a.soloed);
                expect (b.monitored == a.monitored);
                expectEquals (b.heightMultiplier, a.heightMultiplier);
                expect (b.takesExpanded == a.takesExpanded);
                expectEquals (b.nextTakeNumber, a.nextTakeNumber);
                expect (b.clips == a.clips);
                expect (b.takes == a.takes);
            }

            expectEquals (projectfile::fingerprint (q, folder) == projectfile::fingerprint (p, folder) ? 1 : 0, 1);
        }

        beginTest ("clip paths inside the project are relative");
        expect (text.contains ("audio/take-1/track-01.wav"));
        expect (! text.contains (audio.getFullPathName().replace ("\\", "\\\\")));

        beginTest ("missing files are reported, the clips are kept");
        {
            Project q;
            const auto r = projectfile::fromJsonString (text, folder, q);
            expectEquals ((int) r.missingFiles.size(), 2);
            expect (std::find (r.missingFiles.begin(), r.missingFiles.end(), missing) != r.missingFiles.end());
            expect (std::find (r.missingFiles.begin(), r.missingFiles.end(), elsewhere) != r.missingFiles.end());
            expectEquals ((int) q.getTrack (0).clips.size(), 2);
        }

        beginTest ("damaged or foreign files are refused with a message");
        {
            Project q;
            expect (! projectfile::fromJsonString ({}, folder, q).ok);
            expect (! projectfile::fromJsonString ("{ not json", folder, q).ok);
            expect (! projectfile::fromJsonString ("[1,2,3]", folder, q).ok);

            const auto foreign = projectfile::fromJsonString ("{\"hello\": 1}", folder, q);
            expect (! foreign.ok);
            expect (foreign.error.isNotEmpty());

            const auto newer = projectfile::fromJsonString ("{\"formatVersion\": 99}", folder, q);
            expect (! newer.ok);
            expect (newer.error.contains ("newer"));
        }

        beginTest ("a minimal file gives the defaults");
        {
            Project q, defaults;
            const auto r = projectfile::fromJsonString ("{\"formatVersion\": 1}", folder, q);
            expect (r.ok);
            expect (q.tempo.bpm == 120.0);
            expectEquals (q.tempo.signature.numerator, 4);
            expect (q.songEnd < 0);
            expect (! q.punchEnabled);
            expectEquals (q.getTrack (0).name, defaults.getTrack (0).name);
            expect (q.getTrack (0).clips.empty());
        }

        beginTest ("invalid values are replaced by safe ones");
        {
            const juce::String bad = R"json({
  "formatVersion": 1,
  "tempo": { "bpm": 5000, "numerator": 99, "denominator": 3 },
  "markers": { "songStart": 10, "songEnd": 5, "punchIn": 100, "punchOut": 50, "punchEnabled": true },
  "tracks": [ { "name": "  Lead  ", "height": 7, "nextTakeNumber": 1,
      "clips": [ { "file": "audio/a.wav", "length": 0 },
                 { "file": "audio/b.wav", "length": 500, "channels": 5, "fadeIn": 9999, "timelineStart": -5 } ],
      "takes": [ { "number": 0, "name": "bad", "clip": { "file": "audio/c.wav", "length": 10 } },
                 { "number": 7, "clip": { "file": "audio/d.wav", "length": 10 } } ] } ]
})json";

            Project q;
            const auto r = projectfile::fromJsonString (bad, folder, q);
            expect (r.ok);
            expect (q.tempo.bpm == 120.0);
            expectEquals (q.tempo.signature.numerator, 4);
            expectEquals (q.tempo.signature.denominator, 4);
            expect (q.songEnd < 0);
            expect (q.punchIn < 0 && q.punchOut < 0);
            expect (! q.punchEnabled);

            const auto& t = q.getTrack (0);
            expectEquals (t.name, juce::String ("Lead"));
            expectEquals (t.heightMultiplier, 1);
            expectEquals ((int) t.clips.size(), 1);
            expectEquals (t.clips[0].numChannels, 2);
            expect (t.clips[0].fadeInSamples == 500);
            expect (t.clips[0].timelineStart == 0);
            expectEquals ((int) t.takes.size(), 1);
            expectEquals (t.takes[0].number, 7);
            expectEquals (t.takes[0].name, juce::String ("Take 7"));
            expectEquals (t.nextTakeNumber, 8);
            expectEquals (r.skippedClips, 2);
        }

        beginTest ("saving and loading a project folder");
        {
            const auto proj = root.getChildFile ("disk");
            juce::String err;
            expect (projectfile::createEmptyProject (proj, Model::model12, err));
            expect (projectfile::isProjectFolder (proj));
            expect (projectfile::getAudioFolder (proj).isDirectory());
            expect (! projectfile::isProjectFolder (root));
            expect (projectfile::getProjectFile (proj).getFileName() == "disk.aravel");   // named like the folder
            expect (! proj.getChildFile ("disk.aravel.bak").exists());

            Project d;
            d.tempo.bpm = 90.0;
            d.getTrack (1).name = "Snare";
            expect (projectfile::save (d, proj, 44100.0, err));
            expect (proj.getChildFile ("disk.aravel.bak").existsAsFile());   // the previous version is kept

            Project loaded;
            const auto lr = projectfile::load (proj, loaded);
            expect (lr.ok);
            expect (lr.sampleRate == 44100.0);
            expect (loaded.tempo.bpm == 90.0);
            expectEquals (loaded.getTrack (1).name, juce::String ("Snare"));
            expectEquals (loaded.name, juce::String ("disk"));

            Project none;
            const auto missingResult = projectfile::load (root.getChildFile ("nothing"), none);
            expect (! missingResult.ok);
            expect (missingResult.error.isNotEmpty());
        }

        beginTest ("the model is saved, loaded, and decides the tracks");
        {
            const auto dir = folder.getSiblingFile ("model-test");
            dir.deleteRecursively();
            juce::String err;

            Project m24 (Model::model24);
            m24.getTrack (14).name = "Strings";
            const auto text = projectfile::toJsonString (m24, dir, 48000.0);
            expect (text.contains ("\"model\": \"model24\"") || text.contains ("\"model\":\"model24\""));

            Project loaded;   // a Model 12 project until the file says otherwise
            const auto r = projectfile::fromJsonString (text, dir, loaded);
            expect (r.ok);
            expect (loaded.getModel() == Model::model24);
            expectEquals (loaded.getNumTracks(), 18);
            expectEquals (loaded.getTrack (14).name, juce::String ("Strings"));

            Project m16 (Model::model16);
            Project loaded16;
            expect (projectfile::fromJsonString (projectfile::toJsonString (m16, dir, 48000.0), dir, loaded16).ok);
            expect (loaded16.getModel() == Model::model16);
            expectEquals (loaded16.getNumTracks(), 12);

            // A file without the field (all earlier projects) is a Model 12 project.
            auto old = juce::JSON::parse (projectfile::toJsonString (Project(), dir, 48000.0));
            old.getDynamicObject()->removeProperty ("model");
            Project loadedOld (Model::model24);
            expect (projectfile::fromJsonString (juce::JSON::toString (old), dir, loadedOld).ok);
            expect (loadedOld.getModel() == Model::model12);
            expectEquals (loadedOld.getNumTracks(), 9);

            // An unknown model is refused with a message.
            auto unknown = juce::JSON::parse (projectfile::toJsonString (Project(), dir, 48000.0));
            unknown.getDynamicObject()->setProperty ("model", "model99");
            Project loadedUnknown;
            const auto bad = projectfile::fromJsonString (juce::JSON::toString (unknown), dir, loadedUnknown);
            expect (! bad.ok);
            expect (bad.error.contains ("model99"));

            // createEmptyProject makes a project of the chosen model.
            const auto emptyDir = folder.getSiblingFile ("model-empty");
            emptyDir.deleteRecursively();
            expect (projectfile::createEmptyProject (emptyDir, Model::model16, err));
            Project fromDisk;
            expect (projectfile::load (emptyDir, fromDisk).ok);
            expect (fromDisk.getModel() == Model::model16);
            emptyDir.deleteRecursively();
        }

        beginTest ("the fingerprint follows every saved change");
        {
            Project a = p;
            const auto base = projectfile::fingerprint (a, folder);
            expect (projectfile::fingerprint (a, folder) == base);

            a.getTrack (2).name = "Renamed";
            expect (projectfile::fingerprint (a, folder) != base);
            a.getTrack (2).name = p.getTrack (2).name;
            expect (projectfile::fingerprint (a, folder) == base);   // back to the saved state: clean again

            a.getTrack (0).clips[0].length += 1;
            expect (projectfile::fingerprint (a, folder) != base);
            a = p;
            a.tempo.bpm = 98.0;
            expect (projectfile::fingerprint (a, folder) != base);
            a = p;
            a.getTrack (4).muted = true;
            expect (projectfile::fingerprint (a, folder) != base);

            // Every other saved field changes it too.
            const auto changes = [&] (const std::function<void (Project&)>& edit)
            {
                Project b = p;
                edit (b);
                return projectfile::fingerprint (b, folder) != base;
            };

            expect (changes ([] (Project& b) { b.getTrack (3).recordArmed = ! b.getTrack (3).recordArmed; }));
            expect (changes ([] (Project& b) { b.getTrack (3).soloed = ! b.getTrack (3).soloed; }));
            expect (changes ([] (Project& b) { b.getTrack (3).monitored = ! b.getTrack (3).monitored; }));
            expect (changes ([] (Project& b) { b.getTrack (3).heightMultiplier = b.getTrack (3).heightMultiplier == 1 ? 2 : 1; }));
            expect (changes ([] (Project& b) { b.getTrack (3).takesExpanded = ! b.getTrack (3).takesExpanded; }));
            expect (changes ([] (Project& b) { b.getTrack (3).nextTakeNumber += 1; }));
            expect (changes ([] (Project& b) { b.tempo.signature.numerator += 1; }));
            expect (changes ([] (Project& b) { b.tempo.signature.denominator = b.tempo.signature.denominator == 4 ? 8 : 4; }));
            expect (changes ([] (Project& b) { b.songStart += 1; }));
            expect (changes ([] (Project& b) { b.songEnd += 1; }));
            expect (changes ([] (Project& b) { b.punchIn += 1; }));
            expect (changes ([] (Project& b) { b.punchOut += 1; }));
            expect (changes ([] (Project& b) { b.punchEnabled = ! b.punchEnabled; }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips[0].timelineStart += 1; }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips[0].sourceOffset += 1; }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips[0].sourceLength += 1; }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips[0].fadeInSamples += 1; }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips[0].fadeOutSamples += 1; }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips[0].file = b.getTrack (0).clips[0].file.getSiblingFile ("other.wav"); }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips.push_back (b.getTrack (0).clips[0]); }));
            expect (changes ([] (Project& b) { b.getTrack (0).clips.pop_back(); }));
            expect (changes ([] (Project& b) { Take t; t.number = 1; b.getTrack (5).takes.push_back (t); }));

            Project other (Model::model16);
            expect (projectfile::fingerprint (other, folder) != projectfile::fingerprint (Project(), folder));
        }

        beginTest ("files move with the folder");
        {
            const auto oldF = root.getChildFile ("old");
            const auto newF = root.getChildFile ("new");

            Project rp;
            rp.getTrack (0).clips.push_back (makeClip (oldF.getChildFile ("audio/a.wav"), 0, 10, 1));
            rp.getTrack (0).clips.push_back (makeClip (elsewhere, 0, 10, 1));
            Take take;
            take.number = 1;
            take.clip = makeClip (oldF.getChildFile ("audio/b.wav"), 0, 10, 1);
            rp.getTrack (1).takes.push_back (take);

            projectfile::relocateFiles (rp, oldF, newF);
            expect (rp.getTrack (0).clips[0].file == newF.getChildFile ("audio/a.wav"));
            expect (rp.getTrack (0).clips[1].file == elsewhere);
            expect (rp.getTrack (1).takes[0].clip.file == newF.getChildFile ("audio/b.wav"));
        }

        beginTest ("a project folder can be copied or moved");
        {
            const auto a = root.getChildFile ("reloc-a");
            touch (a.getChildFile ("audio/f.wav"));
            expect (a.getChildFile ("reloc-a.aravel").replaceWithText ("{}"));
            const auto b = root.getChildFile ("reloc-b");
            const auto c = root.getChildFile ("reloc-c");
            juce::String err;

            expect (projectfile::relocateFolder (a, b, true, err));   // copy
            expect (a.isDirectory());
            expect (a.getChildFile ("reloc-a.aravel").existsAsFile());
            expect (b.getChildFile ("audio/f.wav").existsAsFile());
            expect (b.getChildFile ("reloc-b.aravel").existsAsFile());     // the song file takes the new folder's name
            expect (! b.getChildFile ("reloc-a.aravel").exists());

            expect (projectfile::relocateFolder (a, c, false, err));  // move
            expect (! a.exists());
            expect (c.getChildFile ("audio/f.wav").existsAsFile());
            expect (c.getChildFile ("reloc-c.aravel").existsAsFile());
            expect (! c.getChildFile ("reloc-a.aravel").exists());

            err = {};
            expect (! projectfile::relocateFolder (c, b, false, err));   // the target exists
            expect (err.isNotEmpty());
            expect (c.isDirectory());

            err = {};
            expect (! projectfile::relocateFolder (c, c.getChildFile ("inside"), true, err));   // into itself
            expect (err.isNotEmpty());
            expect (! projectfile::relocateFolder (root.getChildFile ("nothing"), root.getChildFile ("x"), true, err));
        }

        beginTest ("the last project folder is remembered");
        {
            const auto settingsFile = root.getChildFile ("s").getChildFile ("settings.xml");
            {
                AppSettings s (settingsFile);
                expectEquals (s.getLastProjectFolder(), juce::String());
                s.setLastProjectFolder (folder.getFullPathName());
            }
            {
                AppSettings s (settingsFile);
                expectEquals (s.getLastProjectFolder(), folder.getFullPathName());
            }
        }

        beginTest ("autosave is a separate file and a save deletes it");
        {
            const auto folder = root.getChildFile ("autosave-a");
            juce::String error;
            expect (projectfile::createEmptyProject (folder, Model::model12, error));

            Project defaults, p;
            p.getTrack (0).name = "Changed";
            expect (projectfile::saveAutosave (p, folder, 44100.0, error));
            expect (projectfile::getAutosaveFile (folder).existsAsFile());
            expectEquals (projectfile::getAutosaveFile (folder).getFileName(), juce::String ("autosave-a.autosave.aravel"));

            Project onDisk;
            expect (projectfile::load (folder, onDisk).ok);
            expectEquals (onDisk.getTrack (0).name, defaults.getTrack (0).name);   // the song file is untouched

            Project autosaved;
            const auto r = projectfile::loadAutosave (folder, autosaved);
            expect (r.ok);
            expectEquals (autosaved.getTrack (0).name, juce::String ("Changed"));
            expectWithinAbsoluteError (r.sampleRate, 44100.0, 1.0e-9);

            expect (projectfile::save (p, folder, 44100.0, error));
            expect (! projectfile::getAutosaveFile (folder).exists());
        }

        beginTest ("a recoverable autosave is one that differs from the saved project");
        {
            const auto folder = root.getChildFile ("autosave-b");
            juce::String error;
            expect (projectfile::createEmptyProject (folder, Model::model12, error));
            expect (! projectfile::hasRecoverableAutosave (folder));          // there is none

            Project p;
            expect (projectfile::saveAutosave (p, folder, 44100.0, error));
            expect (! projectfile::hasRecoverableAutosave (folder));          // the same as what is saved

            p.tempo.bpm = 90.0;
            expect (projectfile::saveAutosave (p, folder, 44100.0, error));
            expect (projectfile::hasRecoverableAutosave (folder));

            projectfile::discardAutosave (folder);
            expect (! projectfile::getAutosaveFile (folder).exists());
            expect (! projectfile::hasRecoverableAutosave (folder));
            projectfile::discardAutosave (folder);                            // nothing to delete: no problem
        }

        beginTest ("an unreadable autosave is not offered");
        {
            const auto folder = root.getChildFile ("autosave-c");
            juce::String error;
            expect (projectfile::createEmptyProject (folder, Model::model12, error));
            expect (projectfile::getAutosaveFile (folder).replaceWithText ("this is not json"));

            Project p;
            expect (! projectfile::loadAutosave (folder, p).ok);
            expect (! projectfile::hasRecoverableAutosave (folder));
        }

        beginTest ("the song file is named after its folder");
        {
            const auto song = root.getChildFile ("Song Names").getChildFile ("Let It Be");
            juce::String err;
            expect (projectfile::createEmptyProject (song, Model::model12, err));
            expect (song.getChildFile ("Let It Be.aravel").existsAsFile());
            expectEquals (projectfile::getProjectFile (song).getFileName(), juce::String ("Let It Be.aravel"));
            expect (projectfile::isProjectFolder (song));

            // The folder was renamed outside the app: the one other .aravel file is used, and a save fixes the name.
            expect (song.getChildFile ("Let It Be.aravel").moveFileTo (song.getChildFile ("old name.aravel")));
            expectEquals (projectfile::getProjectFile (song).getFileName(), juce::String ("old name.aravel"));
            expect (projectfile::isProjectFolder (song));

            Project p;
            expect (projectfile::load (song, p).ok);
            expect (projectfile::save (p, song, 44100.0, err));
            expect (song.getChildFile ("Let It Be.aravel").existsAsFile());
            expect (! song.getChildFile ("old name.aravel").exists());
            expect (song.getChildFile ("Let It Be.aravel.bak").existsAsFile());

            // Two other .aravel files and none with the right name: not a song folder.
            const auto unclear = root.getChildFile ("Song Names").getChildFile ("Unclear");
            expect (unclear.createDirectory().wasOk());
            expect (unclear.getChildFile ("a.aravel").replaceWithText ("{}"));
            expect (unclear.getChildFile ("b.aravel").replaceWithText ("{}"));
            expect (! projectfile::isProjectFolder (unclear));

            // An autosave or a damaged copy is not a song file.
            const auto onlyAutosave = root.getChildFile ("Song Names").getChildFile ("OnlyAutosave");
            expect (onlyAutosave.createDirectory().wasOk());
            expect (onlyAutosave.getChildFile ("OnlyAutosave.autosave.aravel").replaceWithText ("{}"));
            expect (onlyAutosave.getChildFile ("OnlyAutosave.damaged.aravel").replaceWithText ("{}"));
            expect (! projectfile::isProjectFolder (onlyAutosave));
        }

        beginTest ("summary of a project: clips, takes and audio files");
        {
            const auto projDir = root.getChildFile ("summary-a");
            Project p;
            p.getTrack (0).clips.push_back (makeClip (projDir.getChildFile ("audio/take-1/track-01.wav"), 0, 1000, 1));
            p.getTrack (0).clips.push_back (makeClip (projDir.getChildFile ("audio/take-1/track-01.wav"), 2000, 500, 1));
            p.getTrack (3).clips.push_back (makeClip (projDir.getChildFile ("audio/take-1/track-04.wav"), 0, 800, 1));

            Take take;
            take.number = 1;
            take.name = "Take 1";
            take.clip = makeClip (projDir.getChildFile ("audio/take-1/track-01.wav"), 0, 1000, 1);
            p.getTrack (0).takes.push_back (take);

            auto s = projectfile::summarize (p, projDir);
            expectEquals (s.clips, 3);
            expectEquals (s.takes, 1);
            expectEquals (s.audioFiles, 0);   // there is no audio projDir yet
            expectEquals ((int) s.audioBytes, 0);

            expect (projectfile::getAudioFolder (projDir).getChildFile ("take-1").createDirectory().wasOk());
            expect (projectfile::getAudioFolder (projDir).getChildFile ("take-1").getChildFile ("track-01.wav").replaceWithText ("12345"));
            expect (projectfile::getAudioFolder (projDir).getChildFile ("take-1").getChildFile ("track-04.wav").replaceWithText ("123"));
            expect (projectfile::getAudioFolder (projDir).getChildFile ("take-1").getChildFile ("notes.txt").replaceWithText ("not audio"));

            s = projectfile::summarize (p, projDir);
            expectEquals (s.audioFiles, 2);   // only .wav files
            expectEquals ((int) s.audioBytes, 8);
        }

        beginTest ("project names are checked");
        {
            const auto parent = root.getChildFile ("names");
            const auto projDir = parent.getChildFile ("Song");
            expect (projDir.createDirectory().wasOk());
            expect (parent.getChildFile ("Other").createDirectory().wasOk());

            expect (projectfile::validateProjectName ("New Song", projDir).isEmpty());
            expect (projectfile::validateProjectName ("  New Song  ", projDir).isEmpty());     // spaces around are ignored
            expect (projectfile::validateProjectName ("Song", projDir).isEmpty());              // its own name
            expect (projectfile::validateProjectName ("", projDir).isNotEmpty());
            expect (projectfile::validateProjectName ("   ", projDir).isNotEmpty());
            expect (projectfile::validateProjectName ("a/b", projDir).isNotEmpty());
            expect (projectfile::validateProjectName ("a\\b", projDir).isNotEmpty());
            expect (projectfile::validateProjectName ("what?", projDir).isNotEmpty());
            expect (projectfile::validateProjectName ("a:b", projDir).isNotEmpty());
            expect (projectfile::validateProjectName (".hidden", projDir).isNotEmpty());
            expect (projectfile::validateProjectName ("dots.", projDir).isNotEmpty());
            expect (projectfile::validateProjectName (juce::String::repeatedString ("x", 101), projDir).isNotEmpty());
            expect (projectfile::validateProjectName ("Other", projDir).isNotEmpty());          // a folder with that name exists
        }

        beginTest ("renaming a project folder");
        {
            const auto parent = root.getChildFile ("rename");
            const auto projDir = parent.getChildFile ("Old Name");
            juce::String error;
            expect (projectfile::createEmptyProject (projDir, Model::model12, error));
            touch (projDir.getChildFile ("audio/take-1/track-01.wav"));
            expect (parent.getChildFile ("Taken").createDirectory().wasOk());

            juce::File renamed;
            expect (! projectfile::renameFolder (projDir, "Taken", renamed, error));            // exists
            expect (error.isNotEmpty());
            expect (projDir.isDirectory());

            expect (! projectfile::renameFolder (projDir, "bad/name", renamed, error));
            expect (projDir.isDirectory());

            expect (projectfile::renameFolder (projDir, "New Name", renamed, error));
            expectEquals (renamed.getFileName(), juce::String ("New Name"));
            expect (! projDir.exists());
            expect (renamed.getChildFile ("New Name.aravel").existsAsFile());   // the song file is renamed with the folder
            expect (! renamed.getChildFile ("Old Name.aravel").exists());
            expect (renamed.getChildFile ("audio/take-1/track-01.wav").existsAsFile());

            Project p;
            expect (projectfile::load (renamed, p).ok);                                        // opens from its new place

            juce::File same;
            expect (projectfile::renameFolder (renamed, "New Name", same, error));             // the same name: nothing to do
            expect (same == renamed);
            expect (renamed.isDirectory());
        }

        beginTest ("unused files are found");
        {
            const auto proj = root.getChildFile ("clean-a");
            const auto audioDir = projectfile::getAudioFolder (proj);
            const auto used1 = audioDir.getChildFile ("take-1/track-01.wav");
            const auto takeOnly = audioDir.getChildFile ("take-1/track-02.wav");
            const auto unusedA = audioDir.getChildFile ("take-2/track-01.wav");
            const auto unusedB = audioDir.getChildFile ("take-3/track-05.wav");
            const auto notAudio = audioDir.getChildFile ("take-3/notes.txt");

            for (const auto& f : { used1, takeOnly, unusedA, unusedB, notAudio })
                expect (f.getParentDirectory().createDirectory().wasOk() && f.replaceWithText ("12345"));

            Project p;
            p.getTrack (0).clips.push_back (makeClip (used1, 0, 1000, 1));

            Take take;
            take.number = 1;
            take.name = "Take 1";
            take.clip = makeClip (takeOnly, 0, 1000, 1);
            p.getTrack (1).takes.push_back (take);

            const auto unused = projectfile::findUnusedFiles (p, proj);
            expectEquals ((int) unused.files.size(), 2);
            expectEquals ((int) unused.bytes, 10);

            if (unused.files.size() == 2)
            {
                expect (unused.files[0] == unusedA);   // sorted by path
                expect (unused.files[1] == unusedB);
            }

            Project empty;
            expectEquals ((int) projectfile::findUnusedFiles (empty, proj).files.size(), 4);   // all four .wav files
            expectEquals ((int) projectfile::findUnusedFiles (p, root.getChildFile ("clean-none")).files.size(), 0);   // no audio folder
        }

        beginTest ("unused files are deleted and empty folders removed");
        {
            const auto proj = root.getChildFile ("clean-b");
            const auto audioDir = projectfile::getAudioFolder (proj);
            const auto used1 = audioDir.getChildFile ("take-1/track-01.wav");
            const auto unusedA = audioDir.getChildFile ("take-2/track-01.wav");
            const auto unusedB = audioDir.getChildFile ("take-3/track-05.wav");
            const auto keepNote = audioDir.getChildFile ("take-3/notes.txt");
            const auto outside = root.getChildFile ("clean-b-outside.wav");

            for (const auto& f : { used1, unusedA, unusedB, keepNote, outside })
                expect (f.getParentDirectory().createDirectory().wasOk() && f.replaceWithText ("12345"));

            Project p;
            p.getTrack (0).clips.push_back (makeClip (used1, 0, 1000, 1));

            const auto unused = projectfile::findUnusedFiles (p, proj);
            expectEquals ((int) unused.files.size(), 2);

            auto list = unused.files;
            list.push_back (outside);                  // never deleted: it is not in the audio folder
            list.push_back (keepNote);                 // never deleted: not a .wav file

            const auto result = projectfile::deleteUnusedFiles (list, proj);
            expectEquals (result.deleted, 2);
            expectEquals (result.failed, 2);
            expectEquals ((int) result.bytesFreed, 10);

            expect (used1.existsAsFile());
            expect (! unusedA.exists());
            expect (! unusedB.exists());
            expect (! audioDir.getChildFile ("take-2").exists());     // empty: removed
            expect (audioDir.getChildFile ("take-3").isDirectory());   // still holds notes.txt
            expect (keepNote.existsAsFile());
            expect (outside.existsAsFile());
            expect (audioDir.isDirectory());
            expectEquals ((int) projectfile::findUnusedFiles (p, proj).files.size(), 0);
        }

        root.deleteRecursively();
    }
};

struct TapeSaturationTests : public juce::UnitTest
{
    TapeSaturationTests() : juce::UnitTest ("Tape saturation", "ts9") {}

    static constexpr double sr = 48000.0;

    static std::vector<float> sine (double freq, double amplitude, int count)
    {
        std::vector<float> v ((size_t) count);
        for (int i = 0; i < count; ++i)
            v[(size_t) i] = (float) (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) i / sr));
        return v;
    }

    /** Amplitude of one frequency (a correlation over whole periods, so skip and count must hold whole periods). */
    static double amplitudeAt (const std::vector<float>& x, double freq, int skip, int count)
    {
        double re = 0.0, im = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double phase = 2.0 * juce::MathConstants<double>::pi * freq * (double) (skip + i) / sr;
            re += (double) x[(size_t) (skip + i)] * std::cos (phase);
            im += (double) x[(size_t) (skip + i)] * std::sin (phase);
        }
        return 2.0 * std::sqrt (re * re + im * im) / (double) count;
    }

    static std::vector<float> runMono (std::vector<float> x, float driveDb, float tone)
    {
        TapeSaturation t;
        t.prepare (sr);
        t.setParameters (driveDb, tone);
        float* channels[1] = { x.data() };
        t.process (channels, 1, (int) x.size());
        return x;
    }

    static float peakOf (const std::vector<float>& x)
    {
        float p = 0.0f;
        for (const float v : x)
            p = std::max (p, std::abs (v));
        return p;
    }

    static float maxDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float d = 0.0f;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
                d = std::max (d, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return d;
    }

    static juce::AudioBuffer<float> makeBuffer (int channels, int samples, double amplitude)
    {
        juce::AudioBuffer<float> b (channels, samples);
        const auto s = sine (1000.0, amplitude, samples);

        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
                b.setSample (c, i, s[(size_t) i]);

        return b;
    }

    void runTest() override
    {
        beginTest ("silence stays silent");
        {
            const auto y = runMono (std::vector<float> (2048, 0.0f), 12.0f, 0.5f);
            expectWithinAbsoluteError (peakOf (y), 0.0f, 1.0e-9f);
        }

        beginTest ("no latency: an impulse comes out at once");
        {
            std::vector<float> x (64, 0.0f);
            x[0] = 0.1f;
            const auto y = runMono (x, 6.0f, 0.75f);

            int peakIndex = 0;
            for (int i = 1; i < (int) y.size(); ++i)
                if (std::abs (y[(size_t) i]) > std::abs (y[(size_t) peakIndex]))
                    peakIndex = i;

            expect (peakIndex <= 1);        // the anti-aliasing adds half a sample at most
            expect (y[0] > 0.02f);
        }

        beginTest ("quiet signals keep their level at any drive");
        {
            const auto x = sine (1000.0, 0.01, 9600);

            for (const float drive : { 0.0f, 12.0f, 24.0f })
            {
                const auto y = runMono (x, drive, 1.0f);
                const double gainDb = 20.0 * std::log10 (amplitudeAt (y, 1000.0, 2400, 7200) / 0.01);
                expect (std::abs (gainDb) < 0.5);
            }
        }

        beginTest ("loud signals are rounded off and get even harmonics");
        {
            const auto x = sine (1500.0, 0.5, 9600);
            const auto y = runMono (x, 12.0f, 1.0f);

            expect (peakOf (y) < 0.4f);     // the input peak is 0.5

            const double h1 = amplitudeAt (y, 1500.0, 2400, 7200);
            const double h2 = amplitudeAt (y, 3000.0, 2400, 7200);
            expect (h2 / h1 > 0.02);        // the asymmetry
            expect (h2 / h1 < 0.3);
        }

        beginTest ("the output stays bounded and finite at full drive");
        {
            std::vector<float> square (9600);
            for (int i = 0; i < 9600; ++i)
                square[(size_t) i] = (i / 240) % 2 == 0 ? 1.0f : -1.0f;

            const auto y = runMono (square, 24.0f, 1.0f);
            bool finite = true;
            for (const float v : y)
                finite = finite && std::isfinite (v);

            expect (finite);
            expect (peakOf (y) <= 1.0f);
        }

        beginTest ("tone: dark rounds off the highs, bright leaves them");
        {
            const auto x = sine (10000.0, 0.01, 9600);
            const double dark = amplitudeAt (runMono (x, 0.0f, 0.0f), 10000.0, 2400, 7200);
            const double bright = amplitudeAt (runMono (x, 0.0f, 1.0f), 10000.0, 2400, 7200);

            expect (dark < 0.6 * bright);
            expect (bright > 0.5 * 0.01);
            expectWithinAbsoluteError (TapeSaturation::toneToFrequency (0.0f), 4000.0, 1.0);
            expectWithinAbsoluteError (TapeSaturation::toneToFrequency (1.0f), 20000.0, 1.0);
        }

        beginTest ("head bump: a gentle boost around 70 Hz");
        {
            const auto low = runMono (sine (75.0, 0.01, 19200), 0.0f, 1.0f);
            const auto mid = runMono (sine (1000.0, 0.01, 9600), 0.0f, 1.0f);
            const double lowGain = amplitudeAt (low, 75.0, 6400, 12800) / 0.01;
            const double midGain = amplitudeAt (mid, 1000.0, 2400, 7200) / 0.01;
            const double bumpDb = 20.0 * std::log10 (lowGain / midGain);

            expect (bumpDb > 0.8);
            expect (bumpDb < 2.2);
        }

        beginTest ("stereo: the channels are processed independently");
        {
            const auto x = sine (1000.0, 0.3, 4800);
            const auto mono = runMono (x, 12.0f, 0.6f);

            std::vector<float> left = x, right (x.size(), 0.0f);
            float* channels[2] = { left.data(), right.data() };
            TapeSaturation t;
            t.prepare (sr);
            t.setParameters (12.0f, 0.6f);
            t.process (channels, 2, (int) left.size());

            float diff = 0.0f;
            for (size_t i = 0; i < x.size(); ++i)
                diff = std::max (diff, std::abs (left[i] - mono[i]));

            expectWithinAbsoluteError (diff, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (peakOf (right), 0.0f, 1.0e-9f);
        }

        beginTest ("a drive change is smoothed and then reaches the new setting");
        {
            const int total = 96000;
            const auto x = sine (1000.0, 0.3, total);

            auto changing = x;
            TapeSaturation t;
            t.prepare (sr);
            t.setParameters (0.0f, 1.0f);
            float* first[1] = { changing.data() };
            t.process (first, 1, 4800);
            t.setParameters (24.0f, 1.0f);
            float* second[1] = { changing.data() + 4800 };
            t.process (second, 1, total - 4800);

            const auto fresh = runMono (x, 24.0f, 1.0f);

            float diff = 0.0f;
            for (int i = total - 1000; i < total; ++i)
                diff = std::max (diff, std::abs (changing[(size_t) i] - fresh[(size_t) i]));

            expectWithinAbsoluteError (diff, 0.0f, 1.0e-4f);
        }

        beginTest ("the strip: transparent until it gets settings, then Tape Saturation, bypass and the module switch");
        {
            const auto original = makeBuffer (1, 512, 0.5);

            ChannelStrip fresh;                                    // never given settings
            auto b = original;
            fresh.process (b);
            expectWithinAbsoluteError (maxDifference (b, original), 0.0f, 0.0f);
            expectEquals (fresh.getLatencySamples(), 0);

            ChannelStrip strip;
            strip.prepare (sr, 512);
            ChannelStripSettings s;                                // Tape Saturation on by default
            strip.setSettings (s);
            expect (strip.getSettings() == s);

            b = original;
            strip.process (b);
            expect (maxDifference (b, original) > 0.001f);

            s.bypassAll = true;
            strip.setSettings (s);
            b = original;
            strip.process (b);
            expectWithinAbsoluteError (maxDifference (b, original), 0.0f, 0.0f);

            s.bypassAll = false;
            s.enabled[(size_t) StripModule::tapeSaturation] = false;
            strip.setSettings (s);
            b = original;
            strip.process (b);
            expectWithinAbsoluteError (maxDifference (b, original), 0.0f, 0.0f);

            // Switched on again: the signal is processed from the first sample (no stale filter memory).
            s.enabled[(size_t) StripModule::tapeSaturation] = true;
            strip.setSettings (s);
            auto stereo = makeBuffer (2, 512, 0.5);
            const auto stereoOriginal = stereo;
            strip.process (stereo);
            expect (maxDifference (stereo, stereoOriginal) > 0.001f);
        }

        beginTest ("the strip settings are saved with each track, with defaults for old files and limits on load");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_strip_song");

            Project p;
            auto& st = p.getTrack (2).strip;
            st.enabled[(size_t) StripModule::tapeSaturation] = false;
            st.bypassAll = true;
            st.clipGainDb = -3.0f;
            st.tapeDriveDb = 13.5f;
            st.tapeTone = 0.3f;

            const auto text = projectfile::toJsonString (p, folder, 48000.0);

            Project q;
            expect (projectfile::fromJsonString (text, folder, q).ok);
            const auto& r = q.getTrack (2).strip;
            expect (! r.enabled[(size_t) StripModule::tapeSaturation]);
            expect (r.enabled[(size_t) StripModule::gain]);
            expect (r.bypassAll);
            expectWithinAbsoluteError (r.clipGainDb, -3.0f, 1.0e-4f);
            expectWithinAbsoluteError (r.tapeDriveDb, 13.5f, 1.0e-4f);
            expectWithinAbsoluteError (r.tapeTone, 0.3f, 1.0e-4f);
            expect (q.getTrack (0).strip == ChannelStripSettings());   // untouched tracks keep the defaults

            // A file from before 0.0.32 has no "strip" object; values outside the ranges are limited.
            auto root = juce::JSON::parse (text);
            auto tracksVar = root.getProperty ("tracks", juce::var());
            auto* tracks = tracksVar.getArray();
            expect (tracks != nullptr);

            if (tracks != nullptr)
            {
                tracks->getReference (0).getDynamicObject()->removeProperty (juce::Identifier ("strip"));

                auto stripVar = tracks->getReference (2).getProperty ("strip", juce::var());
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("tapeDriveDb"), 99.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("tapeTone"), -4.0);

                Project old;
                expect (projectfile::fromJsonString (juce::JSON::toString (root), folder, old).ok);
                expect (old.getTrack (0).strip == ChannelStripSettings());
                expectWithinAbsoluteError (old.getTrack (2).strip.tapeDriveDb, ChannelStripSettings::tapeDriveMaxDb, 1.0e-4f);
                expectWithinAbsoluteError (old.getTrack (2).strip.tapeTone, 0.0f, 1.0e-4f);
            }
        }

        beginTest ("the fingerprint sees strip changes");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_strip_song");
            Project p;
            const auto base = projectfile::fingerprint (p, folder);

            p.getTrack (1).strip.tapeDriveDb = 9.0f;
            expect (projectfile::fingerprint (p, folder) != base);
            p.getTrack (1).strip.tapeDriveDb = ChannelStripSettings::tapeDriveDefaultDb;
            expect (projectfile::fingerprint (p, folder) == base);

            p.getTrack (1).strip.tapeTone = 0.2f;
            expect (projectfile::fingerprint (p, folder) != base);
            p.getTrack (1).strip.tapeTone = ChannelStripSettings::tapeToneDefault;

            p.getTrack (1).strip.enabled[(size_t) StripModule::tapeSaturation] = false;
            expect (projectfile::fingerprint (p, folder) != base);
            p.getTrack (1).strip.enabled[(size_t) StripModule::tapeSaturation] = true;

            p.getTrack (1).strip.bypassAll = true;
            expect (projectfile::fingerprint (p, folder) != base);
            p.getTrack (1).strip.bypassAll = false;

            p.getTrack (1).strip.clipGainDb = 2.0f;
            expect (projectfile::fingerprint (p, folder) != base);
            p.getTrack (1).strip.clipGainDb = 0.0f;
            expect (projectfile::fingerprint (p, folder) == base);
        }
    }
};

struct GainModuleTests : public juce::UnitTest
{
    GainModuleTests() : juce::UnitTest ("Gain module", "ts9") {}

    static juce::AudioBuffer<float> constant (int channels, int samples, float value)
    {
        juce::AudioBuffer<float> b (channels, samples);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
                b.setSample (c, i, value);
        return b;
    }

    static ChannelStripSettings gainOnly (float db, bool invert)
    {
        ChannelStripSettings s;
        s.enabled[(size_t) StripModule::tapeSaturation] = false;
        s.clipGainDb = db;
        s.phaseInvert = invert;
        return s;
    }

    void runTest() override
    {
        beginTest ("clip gain sets the level from the first sample (no latency)");
        {
            ChannelStrip strip;
            strip.setSettings (gainOnly (6.0206f, false));

            auto b = constant (2, 64, 0.25f);
            strip.process (b);

            for (int c = 0; c < 2; ++c)
            {
                expectWithinAbsoluteError (b.getSample (c, 0), 0.5f, 1.0e-4f);
                expectWithinAbsoluteError (b.getSample (c, 63), 0.5f, 1.0e-4f);
            }

            expectEquals (strip.getLatencySamples(), 0);
        }

        beginTest ("the range is -12 dB to +12 dB and larger settings are limited");
        {
            ChannelStrip low, high;
            low.setSettings (gainOnly (-40.0f, false));
            high.setSettings (gainOnly (40.0f, false));

            auto a = constant (1, 8, 1.0f);
            auto b = constant (1, 8, 1.0f);
            low.process (a);
            high.process (b);

            expectWithinAbsoluteError (a.getSample (0, 4), std::pow (10.0f, -12.0f / 20.0f), 1.0e-4f);
            expectWithinAbsoluteError (b.getSample (0, 4), std::pow (10.0f, 12.0f / 20.0f), 1.0e-3f);
        }

        beginTest ("phase invert flips the polarity, alone or with gain");
        {
            ChannelStrip strip;
            strip.setSettings (gainOnly (0.0f, true));

            auto b = constant (2, 32, 0.4f);
            strip.process (b);
            expectWithinAbsoluteError (b.getSample (0, 0), -0.4f, 1.0e-6f);
            expectWithinAbsoluteError (b.getSample (1, 31), -0.4f, 1.0e-6f);

            ChannelStrip both;
            both.setSettings (gainOnly (-6.0206f, true));
            auto c = constant (1, 32, 0.8f);
            both.process (c);
            expectWithinAbsoluteError (c.getSample (0, 10), -0.4f, 1.0e-4f);
        }

        beginTest ("a gain change ramps over the block");
        {
            ChannelStrip strip;
            strip.setSettings (gainOnly (0.0f, false));

            auto first = constant (1, 256, 1.0f);
            strip.process (first);                                  // starts at unity

            strip.setSettings (gainOnly (12.0f, false));
            auto b = constant (1, 256, 1.0f);
            strip.process (b);

            expectWithinAbsoluteError (b.getSample (0, 0), 1.0f, 1.0e-3f);   // starts at the old gain
            expect (b.getSample (0, 255) > 3.9f);                            // ends at the new one
            bool rising = true;
            for (int i = 1; i < 256; ++i)
                rising = rising && b.getSample (0, i) >= b.getSample (0, i - 1);
            expect (rising);

            auto next = constant (1, 16, 1.0f);
            strip.process (next);                                   // the next block holds the new gain
            expectWithinAbsoluteError (next.getSample (0, 0), 3.9811f, 1.0e-2f);
        }

        beginTest ("the Gain switch and Bypass all turn it off");
        {
            ChannelStrip strip;
            auto s = gainOnly (6.0206f, true);
            strip.setSettings (s);
            auto warm = constant (1, 64, 0.25f);
            strip.process (warm);

            s.enabled[(size_t) StripModule::gain] = false;
            strip.setSettings (s);
            auto b = constant (1, 4096, 0.25f);
            strip.process (b);                                      // ramps from -2 to 1 over this block

            auto after = constant (1, 64, 0.25f);
            strip.process (after);                                  // unity again
            expectWithinAbsoluteError (after.getSample (0, 0), 0.25f, 1.0e-6f);
            expectWithinAbsoluteError (after.getSample (0, 63), 0.25f, 1.0e-6f);

            s.enabled[(size_t) StripModule::gain] = true;
            s.bypassAll = true;
            strip.setSettings (s);
            auto c = constant (1, 64, 0.25f);
            strip.process (c);
            expectWithinAbsoluteError (c.getSample (0, 0), 0.25f, 0.0f);
            expectWithinAbsoluteError (c.getSample (0, 63), 0.25f, 0.0f);
        }

        beginTest ("Tape Saturation comes first, then the gain");
        {
            ChannelStrip strip;
            ChannelStripSettings s;
            s.clipGainDb = -12.0f;
            strip.setSettings (s);

            ChannelStrip tapeOnly;
            auto t = s;
            t.clipGainDb = 0.0f;
            tapeOnly.setSettings (t);

            auto a = constant (1, 200, 0.5f);
            auto b = a;
            strip.process (a);
            tapeOnly.process (b);

            const float ratio = a.getSample (0, 199) / b.getSample (0, 199);
            expectWithinAbsoluteError (ratio, std::pow (10.0f, -12.0f / 20.0f), 1.0e-3f);
        }

        beginTest ("the gain and phase invert are saved per track, limited on load and seen by the fingerprint");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_gain_song");

            Project p;
            const auto base = projectfile::fingerprint (p, folder);
            p.getTrack (3).strip.clipGainDb = -7.5f;
            p.getTrack (3).strip.phaseInvert = true;
            expect (projectfile::fingerprint (p, folder) != base);

            const auto text = projectfile::toJsonString (p, folder, 48000.0);
            Project q;
            expect (projectfile::fromJsonString (text, folder, q).ok);
            expectWithinAbsoluteError (q.getTrack (3).strip.clipGainDb, -7.5f, 1.0e-4f);
            expect (q.getTrack (3).strip.phaseInvert);
            expect (! q.getTrack (2).strip.phaseInvert);

            p.getTrack (3).strip.phaseInvert = false;
            p.getTrack (3).strip.clipGainDb = 0.0f;
            expect (projectfile::fingerprint (p, folder) == base);

            auto root = juce::JSON::parse (text);
            auto tracksVar = root.getProperty ("tracks", juce::var());
            auto* tracks = tracksVar.getArray();
            expect (tracks != nullptr);

            if (tracks != nullptr)
            {
                auto stripVar = tracks->getReference (3).getProperty ("strip", juce::var());
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("clipGainDb"), 30.0);

                Project limited;
                expect (projectfile::fromJsonString (juce::JSON::toString (root), folder, limited).ok);
                expectWithinAbsoluteError (limited.getTrack (3).strip.clipGainDb, ChannelStripSettings::clipGainMaxDb, 1.0e-4f);
            }
        }
    }
};

struct GateExpanderTests : public juce::UnitTest
{
    GateExpanderTests() : juce::UnitTest ("Gate/Expander", "ts9") {}

    static constexpr double sr = 48000.0;

    static std::vector<float> sine (double freq, double amplitude, int count)
    {
        std::vector<float> v ((size_t) count);
        for (int i = 0; i < count; ++i)
            v[(size_t) i] = (float) (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) i / sr));
        return v;
    }

    static float peakOf (const std::vector<float>& x, int from)
    {
        float p = 0.0f;
        for (size_t i = (size_t) from; i < x.size(); ++i)
            p = std::max (p, std::abs (x[i]));
        return p;
    }

    /** One mono run through the expander, in one block, started open. */
    static std::vector<float> runMono (std::vector<float> x, float thresholdDb, int ratio, bool highPass)
    {
        GateExpander g;
        g.prepare (sr);
        g.setParameters (thresholdDb, ratio, highPass);
        float* channels[1] = { x.data() };
        g.process (channels, 1, (int) x.size(), true);
        return x;
    }

    static ChannelStripSettings gateOnly (float thresholdDb, int ratio, bool highPass)
    {
        ChannelStripSettings s;
        s.enabled[(size_t) StripModule::tapeSaturation] = false;
        s.enabled[(size_t) StripModule::gateExpander] = true;
        s.gateThresholdDb = thresholdDb;
        s.gateRatio = ratio;
        s.gateDetectorHighPass = highPass;
        return s;
    }

    void runTest() override
    {
        beginTest ("above the threshold the signal passes unchanged");
        {
            const auto x = sine (1000.0, 0.5, 24000);
            const auto y = runMono (x, -32.0f, ChannelStripSettings::gateRatioMid, false);

            float diff = 0.0f;
            for (size_t i = 0; i < x.size(); ++i)
                diff = std::max (diff, std::abs (x[i] - y[i]));

            expectWithinAbsoluteError (diff, 0.0f, 1.0e-6f);
        }

        beginTest ("below the threshold the level falls by (ratio - 1) dB per dB: Low 1.5:1, Mid 2:1, High 4:1");
        {
            const auto x = sine (1000.0, 0.0031623, 48000);     // -50 dBFS, 18 dB under the threshold
            const float inputPeak = peakOf (x, 47000);

            const float expected[3] = { -9.0f, -18.0f, -54.0f };
            const float tolerance[3] = { 1.5f, 1.5f, 3.0f };

            for (int ratio = 0; ratio < 3; ++ratio)
            {
                const auto y = runMono (x, -32.0f, ratio, false);
                const float gainDb = 20.0f * std::log10 (peakOf (y, 47000) / inputPeak);
                expectWithinAbsoluteError (gainDb, expected[ratio], tolerance[ratio]);
            }
        }

        beginTest ("the threshold moves the point where the expansion starts");
        {
            const auto x = sine (1000.0, 0.0031623, 48000);     // -50 dBFS
            const auto open = runMono (x, -60.0f, ChannelStripSettings::gateRatioMid, false);
            const auto closed = runMono (x, -32.0f, ChannelStripSettings::gateRatioMid, false);

            expectWithinAbsoluteError (peakOf (open, 47000), peakOf (x, 47000), 1.0e-6f);
            expect (peakOf (closed, 47000) < 0.2f * peakOf (x, 47000));
        }

        beginTest ("no latency: a loud onset after a closed gate is heard at once");
        {
            std::vector<float> x (24000 + 64, 0.001f);          // -60 dBFS: the gate closes
            for (size_t i = 24000; i < x.size(); ++i)
                x[i] = 0.5f;

            const auto y = runMono (x, -32.0f, ChannelStripSettings::gateRatioMid, false);

            expect (y[23999] < 0.0001f);                        // closed
            expect (y[24000] > 0.01f);                          // the first loud sample already gets through
            expect (y[24000 + 63] > 0.45f);                     // fully open within 64 samples (1.3 ms)

            ChannelStrip strip;
            expectEquals (strip.getLatencySamples(), 0);
        }

        beginTest ("the detector high-pass keeps low rumble from holding the gate open");
        {
            const auto x = sine (40.0, 0.1, 48000);             // -20 dBFS at 40 Hz
            const auto off = runMono (x, -32.0f, ChannelStripSettings::gateRatioMid, false);
            const auto on = runMono (x, -32.0f, ChannelStripSettings::gateRatioMid, true);

            expectWithinAbsoluteError (peakOf (off, 24000), 0.1f, 1.0e-4f);      // the detector sees it: passes
            expect (peakOf (on, 24000) < 0.08f);                                 // the detector does not: it is expanded
        }

        beginTest ("stereo: the detector follows the loudest channel, the audio is never filtered");
        {
            auto left = sine (1000.0, 0.5, 48000);
            auto right = sine (500.0, 0.003, 48000);            // far under the threshold on its own
            const auto rightIn = right;

            float* channels[2] = { left.data(), right.data() };
            GateExpander g;
            g.prepare (sr);
            g.setParameters (-32.0f, ChannelStripSettings::gateRatioHigh, true);
            g.process (channels, 2, 48000, true);

            expectWithinAbsoluteError (peakOf (right, 24000), peakOf (rightIn, 24000), 1.0e-6f);
        }

        beginTest ("silence stays silent and a short block or a mono strip works");
        {
            const auto y = runMono (std::vector<float> (4096, 0.0f), -32.0f, ChannelStripSettings::gateRatioHigh, true);
            expectWithinAbsoluteError (peakOf (y, 0), 0.0f, 0.0f);

            const auto z = runMono (std::vector<float> { 0.5f }, -32.0f, ChannelStripSettings::gateRatioMid, false);
            expectWithinAbsoluteError (z[0], 0.5f, 1.0e-6f);
        }

        beginTest ("switching it off returns to unity and then leaves the signal untouched");
        {
            ChannelStrip strip;
            strip.prepare (sr, 512);
            strip.setSettings (gateOnly (-32.0f, ChannelStripSettings::gateRatioHigh, false));

            // 0.5 s of -60 dBFS: the gate closes.
            for (int block = 0; block < 47; ++block)
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int i = 0; i < 512; ++i)
                    b.setSample (0, i, 0.001f);
                strip.process (b);
            }

            auto s = gateOnly (-32.0f, ChannelStripSettings::gateRatioHigh, false);
            s.enabled[(size_t) StripModule::gateExpander] = false;
            strip.setSettings (s);

            for (int block = 0; block < 3; ++block)             // 1536 samples: far more than the 1 ms the gain needs
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int i = 0; i < 512; ++i)
                    b.setSample (0, i, 0.001f);
                strip.process (b);
            }

            juce::AudioBuffer<float> last (1, 512);
            for (int i = 0; i < 512; ++i)
                last.setSample (0, i, 0.001f);
            strip.process (last);

            for (int i = 0; i < 512; ++i)
                expectWithinAbsoluteError (last.getSample (0, i), 0.001f, 0.0f);
        }

        beginTest ("in the strip: after the gain, with the switch and Bypass all");
        {
            ChannelStrip strip;
            strip.prepare (sr, 512);
            auto s = gateOnly (-32.0f, ChannelStripSettings::gateRatioHigh, false);
            s.clipGainDb = -12.0f;                              // the gate sees the signal after the gain
            strip.setSettings (s);

            const auto in = sine (1000.0, 0.05, 48000);         // -26 dBFS, and -38 dBFS after the -12 dB gain
            std::vector<float> out;
            for (int pos = 0; pos < 48000; pos += 512)
            {
                const int n = std::min (512, 48000 - pos);
                juce::AudioBuffer<float> b (1, n);
                for (int i = 0; i < n; ++i)
                    b.setSample (0, i, in[(size_t) (pos + i)]);
                strip.process (b);
                for (int i = 0; i < n; ++i)
                    out.push_back (b.getSample (0, i));
            }

            // The gain alone would leave a peak of 0.0126. The gate is after it, sees -38 dBFS (6 dB under the -32 dB
            // threshold) and, at High (4:1), takes off about 18 dB more. If the gate came before the gain, it would
            // see -26 dBFS and leave the signal alone.
            expect (peakOf (out, 40000) < 0.004f);
            expect (peakOf (out, 40000) > 0.0005f);

            s.bypassAll = true;
            strip.setSettings (s);
            juce::AudioBuffer<float> b (1, 256);
            for (int i = 0; i < 256; ++i)
                b.setSample (0, i, 0.001f);
            strip.process (b);
            expectWithinAbsoluteError (b.getSample (0, 255), 0.001f, 0.0f);
        }

        beginTest ("the settings are saved per track, limited on load, off in a new track and seen by the fingerprint");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_gate_song");

            Project p;
            expect (! p.getTrack (0).strip.enabled[(size_t) StripModule::gateExpander]);
            const auto base = projectfile::fingerprint (p, folder);

            auto& st = p.getTrack (4).strip;
            st.enabled[(size_t) StripModule::gateExpander] = true;
            st.gateThresholdDb = -45.5f;
            st.gateRatio = ChannelStripSettings::gateRatioHigh;
            st.gateDetectorHighPass = true;
            expect (projectfile::fingerprint (p, folder) != base);

            const auto text = projectfile::toJsonString (p, folder, 48000.0);
            Project q;
            expect (projectfile::fromJsonString (text, folder, q).ok);
            const auto& r = q.getTrack (4).strip;
            expect (r.enabled[(size_t) StripModule::gateExpander]);
            expectWithinAbsoluteError (r.gateThresholdDb, -45.5f, 1.0e-4f);
            expectEquals (r.gateRatio, ChannelStripSettings::gateRatioHigh);
            expect (r.gateDetectorHighPass);
            expect (q.getTrack (0).strip == ChannelStripSettings());

            auto root = juce::JSON::parse (text);
            auto tracksVar = root.getProperty ("tracks", juce::var());
            auto* tracks = tracksVar.getArray();
            expect (tracks != nullptr);

            if (tracks != nullptr)
            {
                auto stripVar = tracks->getReference (4).getProperty ("strip", juce::var());
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("gateThresholdDb"), -99.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("gateRatio"), 9);

                Project limited;
                expect (projectfile::fromJsonString (juce::JSON::toString (root), folder, limited).ok);
                expectWithinAbsoluteError (limited.getTrack (4).strip.gateThresholdDb, ChannelStripSettings::gateThresholdMinDb, 1.0e-4f);
                expectEquals (limited.getTrack (4).strip.gateRatio, ChannelStripSettings::gateRatioHigh);
            }
        }
    }
};

struct CompressorTests : public juce::UnitTest
{
    CompressorTests() : juce::UnitTest ("Compressor", "ts9") {}

    static constexpr double sr = 48000.0;

    static std::vector<float> sine (double freq, double amplitude, int count)
    {
        std::vector<float> v ((size_t) count);
        for (int i = 0; i < count; ++i)
            v[(size_t) i] = (float) (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) i / sr));
        return v;
    }

    static std::vector<float> join (const std::vector<float>& a, const std::vector<float>& b)
    {
        auto v = a;
        v.insert (v.end(), b.begin(), b.end());
        return v;
    }

    static float peakOf (const std::vector<float>& x, int from, int count)
    {
        float p = 0.0f;
        for (int i = from; i < from + count && i < (int) x.size(); ++i)
            p = std::max (p, std::abs (x[(size_t) i]));
        return p;
    }

    static float maxDiff (const std::vector<float>& a, const std::vector<float>& b)
    {
        float d = 0.0f;
        for (size_t i = 0; i < a.size(); ++i)
            d = std::max (d, std::abs (a[i] - b[i]));
        return d;
    }

    struct Settings
    {
        float threshold = -18.0f, ratio = 3.0f, attack = 10.0f, release = 150.0f, makeup = 0.0f;
    };

    static std::vector<float> runMono (std::vector<float> x, Settings s)
    {
        Compressor c;
        c.prepare (sr);
        c.setParameters (s.threshold, s.ratio, s.attack, s.release, s.makeup);
        float* channels[1] = { x.data() };
        c.process (channels, 1, (int) x.size(), true);
        return x;
    }

    static ChannelStripSettings compressorOnly (Settings s)
    {
        ChannelStripSettings st;
        st.enabled[(size_t) StripModule::tapeSaturation] = false;
        st.enabled[(size_t) StripModule::compressor] = true;
        st.compThresholdDb = s.threshold;
        st.compRatio = s.ratio;
        st.compAttackMs = s.attack;
        st.compReleaseMs = s.release;
        st.compMakeupDb = s.makeup;
        return st;
    }

    void runTest() override
    {
        beginTest ("below the threshold the signal passes unchanged, with no latency");
        {
            const auto x = sine (1000.0, 0.01, 48000);          // -43 dBFS RMS, threshold -18
            expectWithinAbsoluteError (maxDiff (runMono (x, {}), x), 0.0f, 0.0f);

            ChannelStrip strip;
            expectEquals (strip.getLatencySamples(), 0);
        }

        beginTest ("steady compression: (1 - 1/ratio) of the level over the threshold");
        {
            // A 0.5 peak sine is -9.03 dBFS RMS: 8.97 dB over -18 dB; at 4:1 the gain is -0.75 x 8.97 = -6.73 dB.
            Settings s;
            s.ratio = 4.0f;
            s.attack = 1.0f;
            s.release = 100.0f;

            const auto x = sine (1000.0, 0.5, 96000);
            const auto y = runMono (x, s);
            const float gainDb = 20.0f * std::log10 (peakOf (y, 95000, 960) / peakOf (x, 95000, 960));
            expectWithinAbsoluteError (gainDb, -6.73f, 0.4f);
        }

        beginTest ("ratio 1:1 does not compress");
        {
            Settings s;
            s.ratio = 1.0f;
            const auto x = sine (1000.0, 0.5, 48000);
            expectWithinAbsoluteError (maxDiff (runMono (x, s), x), 0.0f, 1.0e-6f);
        }

        beginTest ("makeup gain raises the level, from the first sample");
        {
            Settings s;
            s.threshold = 0.0f;
            s.makeup = 6.0206f;
            const auto x = sine (1000.0, 0.1, 4800);
            const auto y = runMono (x, s);

            expectWithinAbsoluteError (peakOf (y, 0, 4800), 0.2f, 1.0e-3f);
            expectWithinAbsoluteError (y[12] / x[12], 2.0f, 1.0e-3f);          // sample 12 is the sine's peak
        }

        beginTest ("attack: a short attack grabs the onset sooner than a long one");
        {
            Settings fast, slow;
            fast.ratio = slow.ratio = 4.0f;
            fast.release = slow.release = 100.0f;
            fast.attack = 1.0f;
            slow.attack = 50.0f;

            const auto x = join (std::vector<float> (4800, 0.0f), sine (1000.0, 0.5, 48000));
            const auto a = runMono (x, fast);
            const auto b = runMono (x, slow);

            // 20 to 40 ms after the onset
            expect (peakOf (a, 4800 + 960, 960) < peakOf (b, 4800 + 960, 960) - 0.1f);
        }

        beginTest ("release: a short release lets the gain come back sooner than a long one");
        {
            Settings quick, long_;
            quick.ratio = long_.ratio = 4.0f;
            quick.attack = long_.attack = 5.0f;
            quick.release = 50.0f;
            long_.release = 500.0f;

            const auto x = join (sine (1000.0, 0.5, 48000), sine (1000.0, 0.01, 48000));   // loud second, then quiet
            const auto a = runMono (x, quick);
            const auto b = runMono (x, long_);

            // 200 ms into the quiet part: the gain (the quiet input is far under the threshold) is what is left.
            const float gainQuick = 20.0f * std::log10 (peakOf (a, 48000 + 9600, 48) / 0.01f);
            const float gainLong = 20.0f * std::log10 (peakOf (b, 48000 + 9600, 48) / 0.01f);
            expect (gainQuick > gainLong + 1.5f);
        }

        beginTest ("program-dependent release: a sustained passage recovers slower than a short burst");
        {
            Settings s;
            s.ratio = 4.0f;
            s.attack = 5.0f;
            s.release = 150.0f;

            const int shortBurst = 1440;                        // 30 ms
            const int longBurst = 72000;                        // 1.5 s
            const auto quiet = sine (1000.0, 0.01, 48000);

            const auto a = runMono (join (sine (1000.0, 0.5, shortBurst), quiet), s);
            const auto b = runMono (join (sine (1000.0, 0.5, longBurst), quiet), s);

            // 150 ms after each burst: how many dB of reduction are left.
            const float leftShort = -20.0f * std::log10 (peakOf (a, shortBurst + 7200, 48) / 0.01f);
            const float leftLong = -20.0f * std::log10 (peakOf (b, longBurst + 7200, 48) / 0.01f);
            expect (leftShort < leftLong - 1.0f);
        }

        beginTest ("stereo: one gain for both channels");
        {
            auto left = sine (1000.0, 0.5, 96000);
            auto right = sine (500.0, 0.05, 96000);
            const auto leftIn = left, rightIn = right;

            Settings s;
            s.ratio = 4.0f;
            s.attack = 1.0f;
            float* channels[2] = { left.data(), right.data() };
            Compressor c;
            c.prepare (sr);
            c.setParameters (s.threshold, s.ratio, s.attack, s.release, s.makeup);
            c.process (channels, 2, 96000, true);

            const float gainLeft = peakOf (left, 95000, 960) / peakOf (leftIn, 95000, 960);
            const float gainRight = peakOf (right, 95000, 960) / peakOf (rightIn, 95000, 960);
            expect (gainLeft < 0.8f);
            expectWithinAbsoluteError (gainRight, gainLeft, 0.01f);
        }

        beginTest ("silence stays silent, even with makeup gain");
        {
            Settings s;
            s.makeup = 12.0f;
            const auto y = runMono (std::vector<float> (4096, 0.0f), s);
            expectWithinAbsoluteError (peakOf (y, 0, 4096), 0.0f, 0.0f);
        }

        beginTest ("switching it off returns to unity and then leaves the signal untouched");
        {
            ChannelStrip strip;
            strip.prepare (sr, 512);
            Settings s;
            s.ratio = 8.0f;
            s.makeup = 6.0f;
            strip.setSettings (compressorOnly (s));

            for (int block = 0; block < 94; ++block)            // 1 s of a loud sine: compressed, with makeup
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int i = 0; i < 512; ++i)
                    b.setSample (0, i, (float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) (block * 512 + i) / sr)));
                strip.process (b);
            }

            auto off = compressorOnly (s);
            off.enabled[(size_t) StripModule::compressor] = false;
            strip.setSettings (off);

            for (int block = 0; block < 24; ++block)            // the return takes about a tenth of a second
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int i = 0; i < 512; ++i)
                    b.setSample (0, i, 0.3f);
                strip.process (b);
            }

            juce::AudioBuffer<float> last (1, 512);
            for (int i = 0; i < 512; ++i)
                last.setSample (0, i, 0.3f);
            strip.process (last);

            for (int i = 0; i < 512; ++i)
                expectWithinAbsoluteError (last.getSample (0, i), 0.3f, 0.0f);
        }

        beginTest ("in the strip: together with the gate, and Bypass all");
        {
            ChannelStrip strip;
            strip.prepare (sr, 512);
            auto st = compressorOnly ({});
            st.enabled[(size_t) StripModule::gateExpander] = true;      // a gate and a compressor together
            st.gateThresholdDb = -60.0f;
            strip.setSettings (st);

            juce::AudioBuffer<float> b (1, 512);
            for (int i = 0; i < 512; ++i)
                b.setSample (0, i, 0.001f);
            strip.process (b);
            expectWithinAbsoluteError (b.getSample (0, 511), 0.001f, 1.0e-6f);

            st.bypassAll = true;
            strip.setSettings (st);
            juce::AudioBuffer<float> c (1, 64);
            for (int i = 0; i < 64; ++i)
                c.setSample (0, i, 0.9f);
            strip.process (c);
            expectWithinAbsoluteError (c.getSample (0, 63), 0.9f, 0.0f);
        }

        beginTest ("the settings are saved per track, limited on load, off in a new track and seen by the fingerprint");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_comp_song");

            Project p;
            expect (! p.getTrack (0).strip.enabled[(size_t) StripModule::compressor]);
            const auto base = projectfile::fingerprint (p, folder);

            auto& st = p.getTrack (5).strip;
            st.enabled[(size_t) StripModule::compressor] = true;
            st.compThresholdDb = -24.5f;
            st.compRatio = 6.5f;
            st.compAttackMs = 2.5f;
            st.compReleaseMs = 320.0f;
            st.compMakeupDb = 4.5f;
            expect (projectfile::fingerprint (p, folder) != base);

            const auto text = projectfile::toJsonString (p, folder, 48000.0);
            Project q;
            expect (projectfile::fromJsonString (text, folder, q).ok);
            const auto& r = q.getTrack (5).strip;
            expect (r.enabled[(size_t) StripModule::compressor]);
            expectWithinAbsoluteError (r.compThresholdDb, -24.5f, 1.0e-4f);
            expectWithinAbsoluteError (r.compRatio, 6.5f, 1.0e-4f);
            expectWithinAbsoluteError (r.compAttackMs, 2.5f, 1.0e-4f);
            expectWithinAbsoluteError (r.compReleaseMs, 320.0f, 1.0e-3f);
            expectWithinAbsoluteError (r.compMakeupDb, 4.5f, 1.0e-4f);
            expect (q.getTrack (0).strip == ChannelStripSettings());

            auto root = juce::JSON::parse (text);
            auto tracksVar = root.getProperty ("tracks", juce::var());
            auto* tracks = tracksVar.getArray();
            expect (tracks != nullptr);

            if (tracks != nullptr)
            {
                auto stripVar = tracks->getReference (5).getProperty ("strip", juce::var());
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("compRatio"), 99.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("compAttackMs"), 0.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("compReleaseMs"), 5000.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("compMakeupDb"), -3.0);

                Project limited;
                expect (projectfile::fromJsonString (juce::JSON::toString (root), folder, limited).ok);
                const auto& l = limited.getTrack (5).strip;
                expectWithinAbsoluteError (l.compRatio, ChannelStripSettings::compRatioMax, 1.0e-4f);
                expectWithinAbsoluteError (l.compAttackMs, ChannelStripSettings::compAttackMinMs, 1.0e-4f);
                expectWithinAbsoluteError (l.compReleaseMs, ChannelStripSettings::compReleaseMaxMs, 1.0e-3f);
                expectWithinAbsoluteError (l.compMakeupDb, ChannelStripSettings::compMakeupMinDb, 1.0e-4f);
            }
        }
    }
};

struct StripMeterTests : public juce::UnitTest
{
    StripMeterTests() : juce::UnitTest ("Strip gain reduction meters", "ts9") {}

    static constexpr double sr = 48000.0;

    static float sineSample (double freq, double amplitude, int index)
    {
        return (float) (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) index / sr));
    }

    void runTest() override
    {
        beginTest ("the gate reports its gain in dB: 0 when open, the expansion when closed");
        {
            GateExpander g;
            g.prepare (sr);
            g.setParameters (-32.0f, ChannelStripSettings::gateRatioMid, false);
            expectWithinAbsoluteError ((float) g.getGainDb(), 0.0f, 0.0f);

            std::vector<float> quiet (24000, 0.001f);                // -60 dBFS, 28 dB under the threshold: -28 dB at 2:1
            float* ch[1] = { quiet.data() };
            g.process (ch, 1, 24000, true);
            expectWithinAbsoluteError ((float) g.getGainDb(), -28.0f, 1.0f);
        }

        beginTest ("the compressor reports its gain reduction in dB (no makeup in it)");
        {
            Compressor c;
            c.prepare (sr);
            c.setParameters (-18.0f, 4.0f, 1.0f, 100.0f, 6.0f);
            expectWithinAbsoluteError ((float) c.getReductionDb(), 0.0f, 0.0f);

            std::vector<float> loud (96000);
            for (int i = 0; i < 96000; ++i)
                loud[(size_t) i] = sineSample (1000.0, 0.5, i);

            float* ch[1] = { loud.data() };
            c.process (ch, 1, 96000, true);
            expectWithinAbsoluteError ((float) c.getReductionDb(), -6.73f, 0.5f);      // as in the steady compression test
        }

        beginTest ("the strip: both meters, off when the module is off, bypassed or cleared");
        {
            ChannelStrip strip;
            strip.prepare (sr, 512);
            expectWithinAbsoluteError (strip.getGateReductionDb(), 0.0f, 0.0f);
            expectWithinAbsoluteError (strip.getCompressorReductionDb(), 0.0f, 0.0f);

            ChannelStripSettings s;
            s.enabled[(size_t) StripModule::tapeSaturation] = false;
            s.enabled[(size_t) StripModule::gateExpander] = true;
            s.enabled[(size_t) StripModule::compressor] = true;
            strip.setSettings (s);

            for (int block = 0; block < 60; ++block)                // 0.64 s of -60 dBFS: the gate closes
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int i = 0; i < 512; ++i)
                    b.setSample (0, i, 0.001f);
                strip.process (b);
            }

            expect (strip.getGateReductionDb() < -20.0f);
            expect (strip.getGateReductionDb() > -35.0f);
            expectWithinAbsoluteError (strip.getCompressorReductionDb(), 0.0f, 0.0f);

            for (int block = 0; block < 188; ++block)               // 2 s of a loud sine: the gate opens, the compressor works
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int i = 0; i < 512; ++i)
                    b.setSample (0, i, sineSample (1000.0, 0.5, block * 512 + i));
                strip.process (b);
            }

            expectWithinAbsoluteError (strip.getGateReductionDb(), 0.0f, 0.0f);
            expect (strip.getCompressorReductionDb() < -4.5f);      // 3:1, about 9 dB over the threshold: about -6 dB
            expect (strip.getCompressorReductionDb() > -7.5f);

            auto off = s;
            off.enabled[(size_t) StripModule::compressor] = false;
            strip.setSettings (off);
            juce::AudioBuffer<float> b (1, 64);
            for (int i = 0; i < 64; ++i)
                b.setSample (0, i, 0.5f);
            strip.process (b);
            expectWithinAbsoluteError (strip.getCompressorReductionDb(), 0.0f, 0.0f);

            strip.setSettings (s);
            strip.process (b);
            auto bypassed = s;
            bypassed.bypassAll = true;
            strip.setSettings (bypassed);
            strip.process (b);
            expectWithinAbsoluteError (strip.getCompressorReductionDb(), 0.0f, 0.0f);
            expectWithinAbsoluteError (strip.getGateReductionDb(), 0.0f, 0.0f);

            strip.setSettings (s);
            for (int block = 0; block < 60; ++block)
            {
                juce::AudioBuffer<float> quiet (1, 512);
                for (int i = 0; i < 512; ++i)
                    quiet.setSample (0, i, 0.001f);
                strip.process (quiet);
            }

            expect (strip.getGateReductionDb() < -20.0f);
            strip.clearReductionMeters();
            expectWithinAbsoluteError (strip.getGateReductionDb(), 0.0f, 0.0f);
        }

        beginTest ("the engine: the selected track's meters read the strip, and 0 when the track is not running");
        {
            InternalTransport tm;
            CaptureEngine cap;
            PlaybackEngine pb (tm);
            pb.prepare (2, 48000.0, 512);

            ChannelStripSettings s;
            s.enabled[(size_t) StripModule::tapeSaturation] = false;
            s.enabled[(size_t) StripModule::gateExpander] = true;
            pb.setStripSettings (0, s);

            std::vector<float> in0 (512, 0.001f), in1 (512, 0.001f), o0 (512), o1 (512);
            const float* ins[2] = { in0.data(), in1.data() };
            float* outs[2] = { o0.data(), o1.data() };

            for (int block = 0; block < 70; ++block)                // monitoring on: the input goes through the strip
                pb.process (ins, 2, outs, 2, 512, 0, false, true, cap);

            expect (pb.getGateReductionDb (0) < -20.0f);
            expectWithinAbsoluteError (pb.getCompressorReductionDb (0), 0.0f, 0.0f);
            expectWithinAbsoluteError (pb.getGateReductionDb (99), 0.0f, 0.0f);          // no such track
            expectWithinAbsoluteError (pb.getCompressorReductionDb (-1), 0.0f, 0.0f);

            pb.process (ins, 2, outs, 2, 512, 0, false, false, cap);                    // monitoring off: fades out
            pb.process (ins, 2, outs, 2, 512, 0, false, false, cap);                    // nothing left to run
            expectWithinAbsoluteError (pb.getGateReductionDb (0), 0.0f, 0.0f);

            pb.shutdown();
        }
    }
};

struct FiveBandEqTests : public juce::UnitTest
{
    FiveBandEqTests() : juce::UnitTest ("5 Band EQ", "ts9") {}

    static constexpr double sr = 48000.0;
    using Bands = std::array<float, 4>;

    static std::vector<float> sine (double freq, double amplitude, int count)
    {
        std::vector<float> v ((size_t) count);
        for (int i = 0; i < count; ++i)
            v[(size_t) i] = (float) (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) i / sr));
        return v;
    }

    static double rms (const std::vector<float>& x, int from)
    {
        double sum = 0.0;
        for (size_t i = (size_t) from; i < x.size(); ++i)
            sum += (double) x[i] * (double) x[i];
        return std::sqrt (sum / (double) (x.size() - (size_t) from));
    }

    /** The level change in dB the EQ gives a sine of this frequency (2 s through the filter, the last second measured). */
    static double responseDb (bool highPass, Bands freqs, Bands gains, double freq)
    {
        auto x = sine (freq, 0.1, 96000);
        const auto original = x;

        FiveBandEq eq;
        eq.prepare (sr);
        eq.setParameters (highPass, freqs, gains);
        float* channels[1] = { x.data() };
        eq.process (channels, 1, (int) x.size(), true);

        return 20.0 * std::log10 (rms (x, 48000) / rms (original, 48000));
    }

    static const Bands& defaultFreqs() { return ChannelStripSettings::eqFreqDefaultHz; }

    void runTest() override
    {
        const Bands flat { 0.0f, 0.0f, 0.0f, 0.0f };

        beginTest ("flat, with the high-pass off, the signal is not touched at all");
        {
            auto x = sine (1000.0, 0.5, 9600);
            const auto original = x;

            FiveBandEq eq;
            eq.prepare (sr);
            eq.setParameters (false, defaultFreqs(), flat);
            float* channels[1] = { x.data() };
            eq.process (channels, 1, (int) x.size(), true);

            expect (x == original);
        }

        beginTest ("a bell reaches its full gain at its frequency and leaves the far ends alone");
        {
            Bands freqs = defaultFreqs();
            freqs[1] = 400.0f;
            Bands boost = flat;
            boost[1] = 12.0f;

            expectWithinAbsoluteError ((float) responseDb (false, freqs, boost, 400.0), 12.0f, 0.3f);
            expectWithinAbsoluteError ((float) responseDb (false, freqs, boost, 10000.0), 0.0f, 0.1f);

            Bands cutFreqs = defaultFreqs();
            cutFreqs[2] = 2500.0f;
            Bands cut = flat;
            cut[2] = -12.0f;

            expectWithinAbsoluteError ((float) responseDb (false, cutFreqs, cut, 2500.0), -12.0f, 0.3f);
            expectWithinAbsoluteError ((float) responseDb (false, cutFreqs, cut, 100.0), 0.0f, 0.1f);
        }

        beginTest ("the low shelf lifts everything under its frequency");
        {
            Bands freqs = defaultFreqs();
            freqs[0] = 120.0f;
            Bands boost = flat;
            boost[0] = 12.0f;

            const float low = (float) responseDb (false, freqs, boost, 40.0);
            expect (low > 11.5f && low < 13.5f);                     // Q = 1 overshoots the 12 dB by a little
            expectWithinAbsoluteError ((float) responseDb (false, freqs, boost, 120.0), 6.0f, 0.5f);
            expectWithinAbsoluteError ((float) responseDb (false, freqs, boost, 3000.0), 0.0f, 0.1f);
        }

        beginTest ("the high shelf lifts everything over its frequency");
        {
            Bands freqs = defaultFreqs();
            freqs[3] = 8000.0f;
            Bands boost = flat;
            boost[3] = 12.0f;

            const float high = (float) responseDb (false, freqs, boost, 16000.0);
            expect (high > 11.5f && high < 13.5f);
            expectWithinAbsoluteError ((float) responseDb (false, freqs, boost, 8000.0), 6.0f, 0.5f);
            expectWithinAbsoluteError ((float) responseDb (false, freqs, boost, 100.0), 0.0f, 0.1f);
        }

        beginTest ("the high-pass: 80 Hz is 3 dB down, 12 dB per octave under it");
        {
            expectWithinAbsoluteError ((float) responseDb (true, defaultFreqs(), flat, 80.0), -3.0f, 0.4f);
            expectWithinAbsoluteError ((float) responseDb (true, defaultFreqs(), flat, 40.0), -12.3f, 0.7f);
            expectWithinAbsoluteError ((float) responseDb (true, defaultFreqs(), flat, 1000.0), 0.0f, 0.1f);
            expectWithinAbsoluteError ((float) responseDb (false, defaultFreqs(), flat, 40.0), 0.0f, 0.001f);
        }

        beginTest ("no latency: an impulse comes out at its own sample");
        {
            Bands freqs = defaultFreqs();
            freqs[1] = 1000.0f;
            Bands boost = flat;
            boost[1] = 12.0f;

            std::vector<float> x (2000, 0.0f);
            x[1000] = 0.1f;
            FiveBandEq eq;
            eq.prepare (sr);
            eq.setParameters (false, freqs, boost);
            float* channels[1] = { x.data() };
            eq.process (channels, 1, 2000, true);

            // A +12 dB bell at 1 kHz (Q 1) lifts a single sample by about 9.4 %: 0.1 -> 0.1094.
            expect (x[1000] > 0.105f && x[1000] < 0.115f);
            expectWithinAbsoluteError (x[999], 0.0f, 0.0f);       // nothing before it

            ChannelStrip strip;
            expectEquals (strip.getLatencySamples(), 0);
        }

        beginTest ("stereo: the channels are filtered independently");
        {
            Bands freqs = defaultFreqs();
            Bands boost = flat;
            boost[1] = 9.0f;
            const auto in = sine (400.0, 0.1, 24000);

            auto left = in, right = std::vector<float> (in.size(), 0.0f), mono = in;
            float* both[2] = { left.data(), right.data() };
            float* one[1] = { mono.data() };

            FiveBandEq a, b;
            a.prepare (sr);
            b.prepare (sr);
            a.setParameters (true, freqs, boost);
            b.setParameters (true, freqs, boost);
            a.process (both, 2, (int) in.size(), true);
            b.process (one, 1, (int) in.size(), true);

            float diff = 0.0f, rightPeak = 0.0f;
            for (size_t i = 0; i < in.size(); ++i)
            {
                diff = std::max (diff, std::abs (left[i] - mono[i]));
                rightPeak = std::max (rightPeak, std::abs (right[i]));
            }

            expectWithinAbsoluteError (diff, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (rightPeak, 0.0f, 0.0f);
        }

        beginTest ("a gain change is smoothed and then reaches the new setting");
        {
            Bands freqs = defaultFreqs();
            Bands boost = flat;
            boost[1] = 12.0f;
            const int total = 96000;
            const auto in = sine (400.0, 0.1, total);

            auto changing = in;
            FiveBandEq eq;
            eq.prepare (sr);
            eq.setParameters (false, freqs, flat);
            float* first[1] = { changing.data() };
            eq.process (first, 1, 4800, true);
            eq.setParameters (false, freqs, boost);
            float* second[1] = { changing.data() + 4800 };
            eq.process (second, 1, total - 4800, true);

            auto fresh = in;
            FiveBandEq other;
            other.prepare (sr);
            other.setParameters (false, freqs, boost);
            float* all[1] = { fresh.data() };
            other.process (all, 1, total, true);

            float diff = 0.0f;
            for (int i = total - 1000; i < total; ++i)
                diff = std::max (diff, std::abs (changing[(size_t) i] - fresh[(size_t) i]));

            expectWithinAbsoluteError (diff, 0.0f, 1.0e-4f);
        }

        beginTest ("in the strip: on by default and flat, switching off, and the changes are heard");
        {
            ChannelStripSettings s;
            s.enabled[(size_t) StripModule::tapeSaturation] = false;
            expect (s.enabled[(size_t) StripModule::eq]);              // a flat EQ is on in a new track

            const auto blockSamples = 512;
            const auto in = sine (400.0, 0.05, blockSamples * 140);

            const auto runBlocks = [&] (ChannelStrip& strip, int firstBlock, int numBlocks)
            {
                juce::AudioBuffer<float> out (1, blockSamples);
                for (int block = firstBlock; block < firstBlock + numBlocks; ++block)
                {
                    for (int i = 0; i < blockSamples; ++i)
                        out.setSample (0, i, in[(size_t) (block * blockSamples + i)]);
                    strip.process (out);
                }
                return out;
            };

            ChannelStrip flatStrip;
            flatStrip.prepare (sr, blockSamples);
            flatStrip.setSettings (s);
            const auto flatOut = runBlocks (flatStrip, 0, 3);
            float flatDiff = 0.0f;
            for (int i = 0; i < blockSamples; ++i)
                flatDiff = std::max (flatDiff, std::abs (flatOut.getSample (0, i) - in[(size_t) (2 * blockSamples + i)]));
            expectWithinAbsoluteError (flatDiff, 0.0f, 0.0f);

            auto boosted = s;
            boosted.eqFreqHz[1] = 400.0f;
            boosted.eqGainDb[1] = 12.0f;
            ChannelStrip strip;
            strip.prepare (sr, blockSamples);
            strip.setSettings (boosted);
            const auto heard = runBlocks (strip, 0, 90);               // about one second
            expect (heard.getMagnitude (0, 0, blockSamples) > 0.18f);     // 0.05 x 12 dB = 0.199
            expect (heard.getMagnitude (0, 0, blockSamples) < 0.22f);

            strip.setSettings (s);                                      // the band back to 0 dB: it glides there (about 0.2 s)
            const auto back = runBlocks (strip, 90, 40);
            expectWithinAbsoluteError (back.getMagnitude (0, 0, blockSamples), 0.05f, 0.002f);

            boosted.enabled[(size_t) StripModule::eq] = false;          // switched off: a fade, then untouched
            strip.setSettings (boosted);
            runBlocks (strip, 0, 5);
            const auto off = runBlocks (strip, 5, 1);
            float offDiff = 0.0f;
            for (int i = 0; i < blockSamples; ++i)
                offDiff = std::max (offDiff, std::abs (off.getSample (0, i) - in[(size_t) (5 * blockSamples + i)]));
            expectWithinAbsoluteError (offDiff, 0.0f, 0.0f);
        }

        beginTest ("the settings are saved per track, limited to each band's range, flat by default, seen by the fingerprint");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_eq_song");

            Project p;
            expect (! p.getTrack (0).strip.eqHighPass);
            const auto base = projectfile::fingerprint (p, folder);

            auto& st = p.getTrack (6).strip;
            st.eqHighPass = true;
            st.eqFreqHz = { 120.0f, 800.0f, 3200.0f, 9000.0f };
            st.eqGainDb = { 3.0f, -4.5f, 6.0f, -2.5f };
            expect (projectfile::fingerprint (p, folder) != base);

            const auto text = projectfile::toJsonString (p, folder, 48000.0);
            Project q;
            expect (projectfile::fromJsonString (text, folder, q).ok);
            const auto& r = q.getTrack (6).strip;
            expect (r.eqHighPass);

            for (size_t i = 0; i < 4; ++i)
            {
                expectWithinAbsoluteError (r.eqFreqHz[i], st.eqFreqHz[i], 1.0e-2f);
                expectWithinAbsoluteError (r.eqGainDb[i], st.eqGainDb[i], 1.0e-4f);
            }

            expect (q.getTrack (0).strip == ChannelStripSettings());

            auto root = juce::JSON::parse (text);
            auto tracksVar = root.getProperty ("tracks", juce::var());
            auto* tracks = tracksVar.getArray();
            expect (tracks != nullptr);

            if (tracks != nullptr)
            {
                auto stripVar = tracks->getReference (6).getProperty ("strip", juce::var());
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("eqFreqHz0"), 5000.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("eqFreqHz3"), 100.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("eqGainDb1"), 40.0);
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("eqGainDb2"), -40.0);

                Project limited;
                expect (projectfile::fromJsonString (juce::JSON::toString (root), folder, limited).ok);
                const auto& l = limited.getTrack (6).strip;
                expectWithinAbsoluteError (l.eqFreqHz[0], ChannelStripSettings::eqFreqMaxHz[0], 1.0e-3f);
                expectWithinAbsoluteError (l.eqFreqHz[3], ChannelStripSettings::eqFreqMinHz[3], 1.0e-3f);
                expectWithinAbsoluteError (l.eqGainDb[1], ChannelStripSettings::eqGainMaxDb, 1.0e-4f);
                expectWithinAbsoluteError (l.eqGainDb[2], ChannelStripSettings::eqGainMinDb, 1.0e-4f);
            }
        }
    }
};

struct LimiterTests : public juce::UnitTest
{
    LimiterTests() : juce::UnitTest ("Limiter", "ts9") {}

    static constexpr double sr = 48000.0;

    static std::vector<float> sine (double freq, double amplitude, int count)
    {
        std::vector<float> v ((size_t) count);
        for (int i = 0; i < count; ++i)
            v[(size_t) i] = (float) (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) i / sr));
        return v;
    }

    static float peakOf (const std::vector<float>& x, int from = 0)
    {
        float p = 0.0f;
        for (size_t i = (size_t) from; i < x.size(); ++i)
            p = std::max (p, std::abs (x[i]));
        return p;
    }

    static float ceilingLinear (int index)
    {
        return std::pow (10.0f, ChannelStripSettings::limiterCeilingDb[(size_t) index] / 20.0f);
    }

    static std::vector<float> runMono (std::vector<float> x, int ceiling)
    {
        Limiter l;
        l.prepare (sr);
        l.setCeiling (ceiling);
        float* channels[1] = { x.data() };
        l.process (channels, 1, (int) x.size(), true);
        return x;
    }

    void runTest() override
    {
        beginTest ("the three ceilings are -6, -3 and -1 dBFS, with -3 as the default");
        {
            expectWithinAbsoluteError ((float) Limiter::ceilingDb (0), -6.0f, 1.0e-6f);
            expectWithinAbsoluteError ((float) Limiter::ceilingDb (1), -3.0f, 1.0e-6f);
            expectWithinAbsoluteError ((float) Limiter::ceilingDb (2), -1.0f, 1.0e-6f);
            expectEquals (ChannelStripSettings().limiterCeiling, 1);
            expect (! ChannelStripSettings().enabled[(size_t) StripModule::limiter]);     // off in a new track
        }

        beginTest ("below the ceiling the signal passes unchanged");
        {
            const auto x = sine (1000.0, 0.4, 9600);        // -8 dBFS, under all three ceilings

            for (int ceiling = 0; ceiling < 3; ++ceiling)
            {
                const auto y = runMono (x, ceiling);
                expect (y == x);
            }
        }

        beginTest ("brickwall: nothing passes the ceiling, and the peaks end up at the ceiling");
        {
            const auto x = sine (1000.0, 1.0, 48000);

            for (int ceiling = 0; ceiling < 3; ++ceiling)
            {
                const auto y = runMono (x, ceiling);
                expect (peakOf (y) <= ceilingLinear (ceiling) + 1.0e-6f);
                expect (peakOf (y, 24000) > 0.95f * ceilingLinear (ceiling));
            }
        }

        beginTest ("a single sharp peak is caught at its own sample, and the gain then comes back");
        {
            auto x = sine (1000.0, 0.2, 192000);            // 4 s of a quiet sine
            x[1000] = 1.0f;
            x[1001] = -1.0f;
            x[1002] = 0.9f;

            const auto y = runMono (x, 1);
            expect (peakOf (y) <= ceilingLinear (1) + 1.0e-6f);
            expect (std::abs (y[1000]) <= ceilingLinear (1) + 1.0e-6f);
            expect (std::abs (y[1001]) <= ceilingLinear (1) + 1.0e-6f);

            // 3 s later the release is long over: the signal is bit-exact again.
            float diff = 0.0f;
            for (size_t i = 150000; i < x.size(); ++i)
                diff = std::max (diff, std::abs (x[i] - y[i]));
            expectWithinAbsoluteError (diff, 0.0f, 0.0f);
        }

        beginTest ("no latency: the first sample is limited at once, nothing comes before it");
        {
            std::vector<float> x (64, 0.0f);
            x[0] = 1.0f;
            const auto y = runMono (x, 1);

            expectWithinAbsoluteError (y[0], ceilingLinear (1), 1.0e-6f);
            expectWithinAbsoluteError (peakOf (std::vector<float> (y.begin() + 1, y.end())), 0.0f, 0.0f);

            ChannelStrip strip;
            expectEquals (strip.getLatencySamples(), 0);
        }

        beginTest ("stereo: one gain for both channels, the ceiling holds on both");
        {
            auto left = sine (1000.0, 1.0, 48000);
            auto right = sine (500.0, 0.2, 48000);
            const auto rightIn = right;

            float* channels[2] = { left.data(), right.data() };
            Limiter l;
            l.prepare (sr);
            l.setCeiling (1);
            l.process (channels, 2, 48000, true);

            expect (peakOf (left) <= ceilingLinear (1) + 1.0e-6f);
            expect (peakOf (right) < peakOf (rightIn));             // the quiet side is turned down with the loud one
            expect (peakOf (right) > 0.1f);
        }

        beginTest ("the meter reads the gain in dB");
        {
            for (int ceiling = 0; ceiling < 3; ++ceiling)
            {
                auto x = sine (1000.0, 1.0, 48000);
                Limiter l;
                l.prepare (sr);
                l.setCeiling (ceiling);
                float* channels[1] = { x.data() };

                expectWithinAbsoluteError ((float) l.getGainDb(), 0.0f, 0.0f);
                l.process (channels, 1, 48000, true);
                expectWithinAbsoluteError ((float) l.getGainDb(), (float) Limiter::ceilingDb (ceiling), 0.3f);
            }
        }

        beginTest ("in the strip: the switch, the meter, the release when switched off, and Bypass all");
        {
            ChannelStrip strip;
            strip.prepare (sr, 512);
            ChannelStripSettings s;
            s.enabled[(size_t) StripModule::tapeSaturation] = false;
            s.enabled[(size_t) StripModule::limiter] = true;
            s.limiterCeiling = 1;
            strip.setSettings (s);

            const auto in = sine (1000.0, 1.0, 512 * 200);
            const auto run = [&] (int firstBlock, int numBlocks)
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int block = firstBlock; block < firstBlock + numBlocks; ++block)
                {
                    for (int i = 0; i < 512; ++i)
                        b.setSample (0, i, in[(size_t) (block * 512 + i)]);
                    strip.process (b);
                }
                return b;
            };

            const auto limited = run (0, 20);
            expect (limited.getMagnitude (0, 0, 512) <= ceilingLinear (1) + 1.0e-6f);
            expectWithinAbsoluteError (strip.getLimiterReductionDb(), -3.0f, 0.3f);

            auto off = s;
            off.enabled[(size_t) StripModule::limiter] = false;
            strip.setSettings (off);
            expectWithinAbsoluteError (strip.getLimiterReductionDb(), -3.0f, 0.3f);      // the meter updates with the next block
            run (20, 1);
            expectWithinAbsoluteError (strip.getLimiterReductionDb(), 0.0f, 0.0f);

            run (21, 80);                                           // 0.85 s: the release (60 ms) is long over, the gain is unity
            const auto unlimited = run (101, 1);
            expectWithinAbsoluteError (unlimited.getMagnitude (0, 0, 512), 1.0f, 1.0e-4f);

            strip.setSettings (s);
            run (102, 10);
            expect (strip.getLimiterReductionDb() < -2.0f);
            auto bypassed = s;
            bypassed.bypassAll = true;
            strip.setSettings (bypassed);
            const auto passed = run (112, 1);
            expectWithinAbsoluteError (passed.getMagnitude (0, 0, 512), 1.0f, 1.0e-4f);
            expectWithinAbsoluteError (strip.getLimiterReductionDb(), 0.0f, 0.0f);
        }

        beginTest ("the engine reads the track's limiter meter");
        {
            InternalTransport tm;
            CaptureEngine cap;
            PlaybackEngine pb (tm);
            pb.prepare (2, 48000.0, 512);

            ChannelStripSettings s;
            s.enabled[(size_t) StripModule::tapeSaturation] = false;
            s.enabled[(size_t) StripModule::limiter] = true;
            s.limiterCeiling = 0;
            pb.setStripSettings (0, s);

            std::vector<float> in0 (512, 0.9f), in1 (512, 0.9f), o0 (512), o1 (512);
            const float* ins[2] = { in0.data(), in1.data() };
            float* outs[2] = { o0.data(), o1.data() };

            for (int block = 0; block < 20; ++block)
                pb.process (ins, 2, outs, 2, 512, 0, false, true, cap);

            expectWithinAbsoluteError (pb.getLimiterReductionDb (0), -5.08f, 0.3f);      // 0.9 down to -6 dBFS (0.501): -5.08 dB
            expectWithinAbsoluteError (pb.getLimiterReductionDb (99), 0.0f, 0.0f);

            pb.process (ins, 2, outs, 2, 512, 0, false, false, cap);
            pb.process (ins, 2, outs, 2, 512, 0, false, false, cap);
            expectWithinAbsoluteError (pb.getLimiterReductionDb (0), 0.0f, 0.0f);

            pb.shutdown();
        }

        beginTest ("the ceiling is saved per track and limited on load, and the fingerprint sees it");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_limiter_song");

            Project p;
            const auto base = projectfile::fingerprint (p, folder);

            auto& st = p.getTrack (7).strip;
            st.enabled[(size_t) StripModule::limiter] = true;
            st.limiterCeiling = 2;
            expect (projectfile::fingerprint (p, folder) != base);

            const auto text = projectfile::toJsonString (p, folder, 48000.0);
            Project q;
            expect (projectfile::fromJsonString (text, folder, q).ok);
            expect (q.getTrack (7).strip.enabled[(size_t) StripModule::limiter]);
            expectEquals (q.getTrack (7).strip.limiterCeiling, 2);
            expect (q.getTrack (0).strip == ChannelStripSettings());

            auto root = juce::JSON::parse (text);
            auto tracksVar = root.getProperty ("tracks", juce::var());
            auto* tracks = tracksVar.getArray();
            expect (tracks != nullptr);

            if (tracks != nullptr)
            {
                auto stripVar = tracks->getReference (7).getProperty ("strip", juce::var());
                stripVar.getDynamicObject()->setProperty (juce::Identifier ("limiterCeiling"), 9);

                Project high;
                expect (projectfile::fromJsonString (juce::JSON::toString (root), folder, high).ok);
                expectEquals (high.getTrack (7).strip.limiterCeiling, 2);

                stripVar.getDynamicObject()->setProperty (juce::Identifier ("limiterCeiling"), -4);
                Project low;
                expect (projectfile::fromJsonString (juce::JSON::toString (root), folder, low).ok);
                expectEquals (low.getTrack (7).strip.limiterCeiling, 0);
            }
        }
    }
};

struct StripPresetTests : public juce::UnitTest
{
    StripPresetTests() : juce::UnitTest ("StripPreset", "ts9") {}

    static ChannelStripSettings sample()
    {
        ChannelStripSettings s;
        s.enabled = { false, true, true, true, false, true };
        s.clipGainDb = -3.5f;
        s.phaseInvert = true;
        s.tapeDriveDb = 12.3f;
        s.tapeTone = 0.4f;
        s.gateThresholdDb = -41.5f;
        s.gateRatio = ChannelStripSettings::gateRatioHigh;
        s.gateDetectorHighPass = true;
        s.compThresholdDb = -22.5f;
        s.compRatio = 4.5f;
        s.compAttackMs = 0.3f;
        s.compReleaseMs = 220.0f;
        s.compMakeupDb = 5.5f;
        s.eqHighPass = true;
        s.eqFreqHz = { 120.0f, 350.0f, 3000.0f, 9000.0f };
        s.eqGainDb = { 2.5f, -3.0f, 1.5f, 4.0f };
        s.limiterCeiling = 2;
        return s;
    }

    /** The text of a good preset, changed by `edit(root, strip)` (both are the parsed objects). */
    static juce::String edited (const std::function<void (juce::DynamicObject&, juce::DynamicObject&)>& edit)
    {
        juce::var root;
        juce::JSON::parse (strippreset::toJsonString (sample()), root);
        auto stripVar = root.getProperty ("strip", juce::var());
        edit (*root.getDynamicObject(), *stripVar.getDynamicObject());
        return juce::JSON::toString (root);
    }

    void expectRefused (const juce::String& text, strippreset::Problem problem, const juce::String& mustMention = {})
    {
        const auto r = strippreset::fromJsonString (text);
        expect (! r.ok);
        expect (r.problem == problem);
        expect (r.error.isNotEmpty());

        if (mustMention.isNotEmpty())
            expect (r.error.contains (mustMention), "The message should mention " + mustMention + ": " + r.error);
    }

    void runTest() override
    {
        using strippreset::Problem;

        beginTest ("A preset keeps every setting except bypassAll");
        {
            auto s = sample();
            s.bypassAll = true;

            const auto text = strippreset::toJsonString (s);
            expect (! text.contains ("bypassAll"));
            expect (text.contains (strippreset::formatName));

            const auto r = strippreset::fromJsonString (text);
            expect (r.ok, r.error);

            auto expected = s;
            expected.bypassAll = false;
            expect (r.strip == expected);
            expect (! r.strip.bypassAll);

            const auto defaults = strippreset::fromJsonString (strippreset::toJsonString (ChannelStripSettings()));
            expect (defaults.ok, defaults.error);
            expect (defaults.strip == ChannelStripSettings());
        }

        beginTest ("Values typed by hand at the edge of a range, and keys of a later version, are accepted");
        {
            const auto r = strippreset::fromJsonString (edited ([] (juce::DynamicObject& root, juce::DynamicObject& strip)
            {
                strip.setProperty ("compAttackMs", 0.1);        // the lower limit is the float 0.1f
                strip.setProperty ("futureKey", 5);
                root.setProperty ("futureKey", "later");
            }));

            expect (r.ok, r.error);
            expectEquals (r.strip.compAttackMs, ChannelStripSettings::compAttackMinMs);
        }

        beginTest ("Damaged text is refused as damaged");
        {
            const auto good = strippreset::toJsonString (sample());

            expectRefused ({}, Problem::damaged);
            expectRefused ("   \n", Problem::damaged);
            expectRefused ("{ this is not json", Problem::damaged);
            expectRefused ("[1, 2, 3]", Problem::damaged);
            expectRefused ("42", Problem::damaged);
            expectRefused (good.substring (0, good.length() / 2), Problem::damaged);
        }

        beginTest ("A file that is not a matching preset is refused");
        {
            expectRefused (edited ([] (juce::DynamicObject& root, juce::DynamicObject&) { root.setProperty ("format", "aravel-song"); }), Problem::notAPreset);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::DynamicObject&) { root.removeProperty ("format"); }), Problem::notAPreset);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::DynamicObject&) { root.removeProperty ("formatVersion"); }), Problem::notAPreset);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::DynamicObject&) { root.setProperty ("formatVersion", 0); }), Problem::notAPreset);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::DynamicObject&) { root.removeProperty ("strip"); }), Problem::notAPreset);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::DynamicObject&) { root.setProperty ("strip", "none"); }), Problem::notAPreset);
        }

        beginTest ("A preset of a newer format is refused with its own message");
        {
            expectRefused (edited ([] (juce::DynamicObject& root, juce::DynamicObject&)
                                   { root.setProperty ("formatVersion", strippreset::formatVersion + 1); }),
                           Problem::newerVersion, "newer");
        }

        beginTest ("A missing, mistyped or out-of-range value refuses the whole preset and names the value");
        {
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.removeProperty ("compRatio"); }), Problem::damaged, "compRatio");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.setProperty ("compRatio", "loud"); }), Problem::damaged, "compRatio");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.setProperty ("compRatio", 99.0); }), Problem::damaged, "compRatio");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.setProperty ("clipGainDb", -50.0); }), Problem::damaged, "clipGainDb");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.setProperty ("gateRatio", 7); }), Problem::damaged, "gateRatio");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.setProperty ("limiterCeiling", 3); }), Problem::damaged, "limiterCeiling");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.setProperty ("phaseInvert", 1); }), Problem::damaged, "phaseInvert");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.setProperty ("eqFreqHz2", 50.0); }), Problem::damaged, "eqFreqHz2");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.removeProperty ("eqGainDb3"); }), Problem::damaged, "eqGainDb3");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip) { strip.removeProperty ("enabled"); }), Problem::damaged, "enabled");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip)
                                   { strip.setProperty ("enabled", juce::Array<juce::var> { true, false, true }); }),
                           Problem::damaged, "enabled");
            expectRefused (edited ([] (juce::DynamicObject&, juce::DynamicObject& strip)
                                   { strip.setProperty ("enabled", juce::Array<juce::var> { true, true, "yes", true, true, true }); }),
                           Problem::damaged, "enabled");
        }

        beginTest ("Preset names are made usable as file names");
        {
            expectEquals (strippreset::cleanName ("  Vocal Warm  "), juce::String ("Vocal Warm"));
            expectEquals (strippreset::cleanName ("Vocal.preset"), juce::String ("Vocal"));
            expectEquals (strippreset::cleanName ("Vocal.PRESET"), juce::String ("Vocal"));
            expectEquals (strippreset::cleanName (".hidden"), juce::String ("hidden"));
            expectEquals (strippreset::cleanName ("   "), juce::String());
            expectEquals (strippreset::cleanName ("..."), juce::String());
            expectEquals (strippreset::cleanName (".preset"), juce::String());
            expectEquals (strippreset::cleanName ("CON"), juce::String());
            expectEquals (strippreset::cleanName ("nul"), juce::String());

            const auto odd = strippreset::cleanName ("a/b:c*d?e");
            expect (odd.isNotEmpty() && ! odd.containsAnyOf ("/\\:*?\"<>|"));

            expectEquals (strippreset::cleanName (juce::String::repeatedString ("x", 200)).length(), strippreset::maxNameLength);
            expect (strippreset::getPresetFile (juce::File::getSpecialLocation (juce::File::tempDirectory), "Vocal").getFileName() == "Vocal.preset");
            expectEquals (strippreset::getDisplayName (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Vocal Warm.preset")), juce::String ("Vocal Warm"));
        }

        beginTest ("Saving, listing, replacing and loading preset files");
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                    .getChildFile ("ts9_presets_" + juce::Uuid().toString()).getChildFile ("Presets");
            const auto root = folder.getParentDirectory();

            expect (strippreset::listPresets (folder).empty());   // the folder does not exist yet

            juce::String error;
            const auto vocal = strippreset::getPresetFile (folder, "Vocal Warm");
            expect (strippreset::save (sample(), vocal, error), error);   // creates the folder
            expect (vocal.existsAsFile());
            expectEquals (vocal.getFileExtension(), juce::String (".preset"));

            expect (strippreset::save (ChannelStripSettings(), strippreset::getPresetFile (folder, "alpha"), error), error);
            expect (strippreset::save (ChannelStripSettings(), strippreset::getPresetFile (folder, "Zed"), error), error);
            folder.getChildFile ("notes.txt").replaceWithText ("not a preset");

            const auto list = strippreset::listPresets (folder);
            expectEquals ((int) list.size(), 3);

            if ((int) list.size() == 3)
            {
                expectEquals (strippreset::getDisplayName (list[0]), juce::String ("alpha"));
                expectEquals (strippreset::getDisplayName (list[1]), juce::String ("Vocal Warm"));
                expectEquals (strippreset::getDisplayName (list[2]), juce::String ("Zed"));
            }

            const auto loaded = strippreset::load (vocal);
            expect (loaded.ok, loaded.error);
            expect (loaded.strip == sample());

            auto changed = sample();
            changed.compRatio = 8.0f;
            expect (strippreset::save (changed, vocal, error), error);   // replaces
            expectEquals ((int) strippreset::listPresets (folder).size(), 3);
            expect (strippreset::load (vocal).strip == changed);

            const auto missing = strippreset::load (folder.getChildFile ("gone.preset"));
            expect (! missing.ok && missing.problem == Problem::missing);

            const auto damaged = folder.getChildFile ("broken.preset");
            damaged.replaceWithText ("{ \"format\": ");
            const auto broken = strippreset::load (damaged);
            expect (! broken.ok && broken.problem == Problem::damaged);

            const auto foreign = folder.getChildFile ("foreign.preset");
            foreign.replaceWithText ("{ \"hello\": \"world\" }");
            const auto notPreset = strippreset::load (foreign);
            expect (! notPreset.ok && notPreset.problem == Problem::notAPreset);

            root.deleteRecursively();
        }
    }
};

struct SongTemplateTests : public juce::UnitTest
{
    SongTemplateTests() : juce::UnitTest ("SongTemplate", "ts9") {}

    static Project sampleProject (Model m = Model::model12)
    {
        Project p (m);

        for (int i = 0; i < p.getNumTracks(); ++i)
        {
            auto& t = p.getTrack (i);
            t.name = "Name " + juce::String (i + 1);
            t.strip.compRatio = (i % 2 == 0) ? 2.0f : 4.0f;
            t.strip.tapeDriveDb = (i % 3 == 0) ? 3.0f : 6.0f;
        }

        p.getTrack (2).strip.phaseInvert = true;
        p.getTrack (3).strip.bypassAll = true;
        return p;
    }

    /** The text of a good template, changed by `edit(root, tracks)`: `tracks` is a copy of the track list whose
        entries share their objects with the file, and it is put back after the edit. */
    static juce::String edited (const std::function<void (juce::DynamicObject&, juce::Array<juce::var>&)>& edit)
    {
        juce::var root;
        juce::JSON::parse (songtemplate::toJsonString (songtemplate::capture (sampleProject())), root);

        auto tracksVar = root.getProperty ("tracks", juce::var());
        juce::Array<juce::var> tracks = *tracksVar.getArray();
        edit (*root.getDynamicObject(), tracks);

        if (root.getDynamicObject()->hasProperty ("tracks"))   // (an edit may have removed the list on purpose)
            root.getDynamicObject()->setProperty ("tracks", tracks);

        return juce::JSON::toString (root);
    }

    void expectRefused (const juce::String& text, songtemplate::Problem problem, const juce::String& mustMention = {})
    {
        const auto r = songtemplate::fromJsonString (text);
        expect (! r.ok);
        expect (r.problem == problem);
        expect (r.error.isNotEmpty());

        if (mustMention.isNotEmpty())
            expect (r.error.contains (mustMention), "The message should mention " + mustMention + ": " + r.error);
    }

    void runTest() override
    {
        using songtemplate::Problem;

        beginTest ("A template keeps the names and strips of all tracks of every model, but not bypassAll");
        {
            for (auto m : { Model::model12, Model::model16, Model::model24 })
            {
                const auto p = sampleProject (m);
                const auto t = songtemplate::capture (p);
                expectEquals ((int) t.tracks.size(), p.getNumTracks());
                expect (! t.tracks[3].strip.bypassAll);

                const auto text = songtemplate::toJsonString (t);
                expect (! text.contains ("bypassAll"));
                expect (text.contains (songtemplate::formatName));

                const auto r = songtemplate::fromJsonString (text);
                expect (r.ok, r.error);
                expect (r.tmpl.model == m);
                expectEquals ((int) r.tmpl.tracks.size(), p.getNumTracks());

                if ((int) r.tmpl.tracks.size() == p.getNumTracks())
                    for (int i = 0; i < p.getNumTracks(); ++i)
                    {
                        expectEquals (r.tmpl.tracks[(size_t) i].name, p.getTrack (i).name);
                        expect (r.tmpl.tracks[(size_t) i].strip == t.tracks[(size_t) i].strip);
                    }
            }
        }

        beginTest ("Applying a template sets names and strips and keeps everything else, bypassAll included");
        {
            const auto t = songtemplate::capture (sampleProject());

            Project target;
            target.getTrack (0).name = "old";
            target.getTrack (1).strip.bypassAll = true;
            target.getTrack (1).muted = true;
            target.getTrack (4).recordArmed = true;

            expectEquals (songtemplate::checkFits (t, target), juce::String());
            expect (songtemplate::apply (t, target));

            expectEquals (target.getTrack (0).name, juce::String ("Name 1"));
            expectEquals (target.getTrack (8).name, juce::String ("Name 9"));
            expect (target.getTrack (2).strip.phaseInvert);
            expectEquals (target.getTrack (1).strip.compRatio, 4.0f);
            expect (target.getTrack (1).strip.bypassAll);       // the target's own switch stays on
            expect (! target.getTrack (3).strip.bypassAll);     // the switch of the source song was not stored
            expect (target.getTrack (1).muted);
            expect (target.getTrack (4).recordArmed);
        }

        beginTest ("A template of another mixer model is not loaded and changes nothing");
        {
            const auto t16 = songtemplate::capture (sampleProject (Model::model16));

            Project target;
            const auto before = target.getTrack (0).name;
            expect (songtemplate::checkFits (t16, target).isNotEmpty());
            expect (! songtemplate::apply (t16, target));
            expectEquals (target.getTrack (0).name, before);
        }

        beginTest ("Damaged text is refused as damaged");
        {
            const auto good = songtemplate::toJsonString (songtemplate::capture (sampleProject()));

            expectRefused ({}, Problem::damaged);
            expectRefused ("  \n", Problem::damaged);
            expectRefused ("{ not json", Problem::damaged);
            expectRefused ("[1, 2]", Problem::damaged);
            expectRefused (good.substring (0, good.length() / 2), Problem::damaged);
        }

        beginTest ("A file that is not a matching template is refused");
        {
            expectRefused (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>&) { root.setProperty ("format", "aravel-song"); }), Problem::notATemplate);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>&) { root.removeProperty ("format"); }), Problem::notATemplate);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>&) { root.removeProperty ("formatVersion"); }), Problem::notATemplate);
            expectRefused (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>&) { root.removeProperty ("tracks"); }), Problem::notATemplate);

            // a strip preset and a song template are not interchangeable
            const auto preset = strippreset::toJsonString (ChannelStripSettings());
            expectRefused (preset, Problem::notATemplate);

            const auto asPreset = strippreset::fromJsonString (songtemplate::toJsonString (songtemplate::capture (sampleProject())));
            expect (! asPreset.ok && asPreset.problem == strippreset::Problem::notAPreset);
        }

        beginTest ("A template of a newer format is refused with its own message");
        {
            expectRefused (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>&)
                                   { root.setProperty ("formatVersion", songtemplate::formatVersion + 1); }),
                           Problem::newerVersion, "newer");
        }

        beginTest ("A wrong model, track list, track name or strip value refuses the whole template and says where");
        {
            expectRefused (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>&) { root.setProperty ("model", "model99"); }), Problem::damaged, "model");
            expectRefused (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>&) { root.removeProperty ("model"); }), Problem::damaged, "model");
            expectRefused (edited ([] (juce::DynamicObject&, juce::Array<juce::var>& tracks) { tracks.removeLast(); }), Problem::damaged, "tracks");
            expectRefused (edited ([] (juce::DynamicObject&, juce::Array<juce::var>& tracks) { tracks.set (1, "not an object"); }), Problem::damaged, "track 2");
            expectRefused (edited ([] (juce::DynamicObject&, juce::Array<juce::var>& tracks) { tracks[1].getDynamicObject()->setProperty ("name", 5); }), Problem::damaged, "track 2");
            expectRefused (edited ([] (juce::DynamicObject&, juce::Array<juce::var>& tracks)
                                   { tracks[1].getDynamicObject()->setProperty ("name", juce::String::repeatedString ("x", 300)); }), Problem::damaged, "track 2");
            expectRefused (edited ([] (juce::DynamicObject&, juce::Array<juce::var>& tracks)
                                   { tracks[2].getProperty ("strip", juce::var()).getDynamicObject()->setProperty ("compRatio", 99.0); }), Problem::damaged, "track 3");
            expectRefused (edited ([] (juce::DynamicObject&, juce::Array<juce::var>& tracks)
                                   { tracks[2].getProperty ("strip", juce::var()).getDynamicObject()->removeProperty ("limiterCeiling"); }), Problem::damaged, "limiterCeiling");
            expectRefused (edited ([] (juce::DynamicObject&, juce::Array<juce::var>& tracks) { tracks[4].getDynamicObject()->removeProperty ("strip"); }), Problem::damaged, "track 5");
        }

        beginTest ("Keys of a later version are ignored, and an empty track name is allowed");
        {
            const auto r = songtemplate::fromJsonString (edited ([] (juce::DynamicObject& root, juce::Array<juce::var>& tracks)
            {
                root.setProperty ("futureKey", 1);
                tracks[0].getDynamicObject()->setProperty ("futureKey", "later");
                tracks[1].getDynamicObject()->setProperty ("name", "");
            }));

            expect (r.ok, r.error);
            expectEquals (r.tmpl.tracks[1].name, juce::String());
        }

        beginTest ("Template names are made usable as file names");
        {
            expectEquals (songtemplate::cleanName ("  Podcast 3 mics  "), juce::String ("Podcast 3 mics"));
            expectEquals (songtemplate::cleanName ("Band.template"), juce::String ("Band"));
            expectEquals (songtemplate::cleanName ("Band.preset"), juce::String ("Band.preset"));   // another extension is just part of the name
            expectEquals (songtemplate::cleanName ("..."), juce::String());
            expectEquals (songtemplate::cleanName ("lpt1"), juce::String());
            expect (songtemplate::getTemplateFile (juce::File::getSpecialLocation (juce::File::tempDirectory), "Band").getFileName() == "Band.template");
            expectEquals (songtemplate::getDisplayName (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Band.template")), juce::String ("Band"));
        }

        beginTest ("Saving, listing, replacing and loading template files");
        {
            const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ts9_templates_" + juce::Uuid().toString());
            const auto folder = root.getChildFile ("Templates");

            expect (songtemplate::listTemplates (folder).empty());

            juce::String error;
            const auto t = songtemplate::capture (sampleProject());
            const auto band = songtemplate::getTemplateFile (folder, "Band");
            expect (songtemplate::save (t, band, error), error);
            expect (band.existsAsFile());
            expectEquals (band.getFileExtension(), juce::String (".template"));

            expect (songtemplate::save (t, songtemplate::getTemplateFile (folder, "alpha"), error), error);
            folder.getChildFile ("Voice.preset").replaceWithText ("a strip preset is not a template");   // other extensions are not listed
            folder.getChildFile ("notes.txt").replaceWithText ("x");

            const auto list = songtemplate::listTemplates (folder);
            expectEquals ((int) list.size(), 2);

            if ((int) list.size() == 2)
            {
                expectEquals (songtemplate::getDisplayName (list[0]), juce::String ("alpha"));
                expectEquals (songtemplate::getDisplayName (list[1]), juce::String ("Band"));
            }

            const auto loaded = songtemplate::load (band);
            expect (loaded.ok, loaded.error);
            expectEquals (loaded.tmpl.tracks[0].name, juce::String ("Name 1"));

            auto changed = t;
            changed.tracks[0].name = "Lead";
            expect (songtemplate::save (changed, band, error), error);   // replaces
            expectEquals ((int) songtemplate::listTemplates (folder).size(), 2);
            expectEquals (songtemplate::load (band).tmpl.tracks[0].name, juce::String ("Lead"));

            const auto missing = songtemplate::load (folder.getChildFile ("gone.template"));
            expect (! missing.ok && missing.problem == Problem::missing);

            const auto broken = folder.getChildFile ("broken.template");
            broken.replaceWithText ("{ \"format\": ");
            const auto bad = songtemplate::load (broken);
            expect (! bad.ok && bad.problem == Problem::damaged);

            root.deleteRecursively();
        }
    }
};

static RecordSafetyTests recordSafetyTests;
static SetupCheckTests setupCheckTests;
static AppSettingsTests appSettingsTests;
static AppPathsTests appPathsTests;
static ProjectFileTests projectFileTests;
static StripPresetTests stripPresetTests;
static SongTemplateTests songTemplateTests;
static DeviceProfileTests deviceProfileTests;
static TempoTests tempoTests;
static ViewMathTests viewMathTests;

struct MixdownTests : public juce::UnitTest
{
    MixdownTests() : juce::UnitTest ("Mixdown", "ts9") {}

    static void writeConstant (const juce::File& f, float value, int numSamples, int rate = 48000)
    {
        WavWriter w;
        w.open (f, rate, 2);
        std::vector<float> samples ((size_t) numSamples, value);
        const float* planar[2] = { samples.data(), samples.data() };
        w.write (planar, numSamples);
        w.close();
    }

    static juce::AudioBuffer<float> readAll (const juce::File& f, int& channels, juce::int64& length, double& rate, int& bits)
    {
        juce::AudioFormatManager formats;
        formats.registerFormat (new juce::WavAudioFormat(), true);
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        juce::AudioBuffer<float> buffer;
        channels = 0; length = 0; rate = 0.0; bits = 0;

        if (reader == nullptr)
            return buffer;

        channels = (int) reader->numChannels;
        length = reader->lengthInSamples;
        rate = reader->sampleRate;
        bits = (int) reader->bitsPerSample;
        buffer.setSize (channels, (int) length);
        reader->read (&buffer, 0, (int) length, 0, true, true);
        return buffer;
    }

    static Clip makeClip (const juce::File& f, int length)
    {
        Clip c;
        c.file = f;
        c.timelineStart = 0;
        c.length = length;
        c.sourceLength = length;
        c.numChannels = 2;
        return c;
    }

    void runTest() override
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("ts9_mixdown_" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
        dir.createDirectory();

        const auto constant = dir.getChildFile ("const.wav");
        writeConstant (constant, 0.5f, 48000);

        beginTest ("the resampler keeps a sine's level and frequency and gives the right number of frames");
        {
            const double pi = juce::MathConstants<double>::pi;
            const int n = 48000;
            std::vector<float> in ((size_t) n);

            for (int i = 0; i < n; ++i)
                in[(size_t) i] = (float) (0.8 * std::sin (2.0 * pi * 1000.0 * i / 48000.0));

            const float* planar[2] = { in.data(), in.data() };

            for (double target : { 44100.0, 96000.0 })
            {
                mixdown::Resampler r (48000.0, target, 2);
                expect (r.isValid() && ! r.isPassThrough());
                std::vector<float> out[2];

                for (int pos = 0; pos < n; pos += 1000)    // streamed in pieces
                {
                    const float* piece[2] = { planar[0] + pos, planar[1] + pos };
                    r.process (piece, juce::jmin (1000, n - pos), out);
                }

                r.finish (out);
                expectEquals ((int) out[0].size(), (int) std::lround (target));
                expectEquals ((int) out[1].size(), (int) std::lround (target));

                double worst = 0.0;

                for (int i = 2000; i < (int) out[0].size() - 2000; ++i)
                {
                    const double expected = 0.8 * std::sin (2.0 * pi * 1000.0 * i / target);
                    worst = juce::jmax (worst, std::abs (expected - (double) out[0][(size_t) i]));
                }

                expect (worst < 0.002, "resampling error " + juce::String (worst));
            }

            mixdown::Resampler same (48000.0, 48000.0, 2);
            expect (same.isValid() && same.isPassThrough());
            mixdown::Resampler odd (44100.0, 44099.0, 2);
            expect (! odd.isValid());
        }

        beginTest ("the WAV writer writes 16 and 24-bit files that read back");
        {
            for (int bits : { 16, 24 })
            {
                const auto file = dir.getChildFile ("pcm" + juce::String (bits) + ".wav");
                const double scale = (double) (1 << (bits - 1));
                std::vector<juce::int32> samples { 0, 0, (juce::int32) (scale / 2), (juce::int32) (-scale / 2), (juce::int32) scale - 1, (juce::int32) -scale };

                mixdown::PcmWavWriter w;
                expect (w.open (file, 44100, 2, bits));
                expect (w.write (samples.data(), 3));
                expect (w.close());

                int ch = 0, b = 0;
                juce::int64 len = 0;
                double rate = 0;
                auto buf = readAll (file, ch, len, rate, b);
                expectEquals (ch, 2);
                expectEquals ((int) len, 3);
                expectEquals (b, bits);
                expectWithinAbsoluteError (rate, 44100.0, 0.01);
                expectWithinAbsoluteError (buf.getSample (0, 1), 0.5f, 1.0e-4f);
                expectWithinAbsoluteError (buf.getSample (1, 1), -0.5f, 1.0e-4f);
                expectWithinAbsoluteError (buf.getSample (1, 2), -1.0f, 1.0e-4f);
            }
        }

        beginTest ("an export without a strip is the Main track as it plays");
        {
            mixdown::Source src;
            src.clips = { makeClip (constant, 48000) };
            src.strip.bypassAll = true;

            mixdown::Options opt;
            opt.file = dir.getChildFile ("out/plain.wav");
            opt.start = 0;
            opt.end = 48000;
            opt.bitDepth = 24;

            std::atomic<double> progress { 0.0 };
            const auto res = mixdown::renderMainMix (src, opt, &progress);
            expect (res.ok, res.error);
            expect (progress.load() == 1.0);
            expectEquals ((int) res.framesWritten, 48000);
            expectWithinAbsoluteError (res.peakDb, -6.0206, 0.01);
            expectEquals ((int) res.clippedSamples, 0);

            int ch = 0, b = 0;
            juce::int64 len = 0;
            double rate = 0;
            auto buf = readAll (opt.file, ch, len, rate, b);
            expectEquals (ch, 2);
            expectEquals ((int) len, 48000);
            expectEquals (b, 24);
            expectWithinAbsoluteError (buf.getSample (0, 24000), 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (buf.getSample (1, 100), 0.5f, 1.0e-6f);

            // A second export replaces the file.
            const auto again = mixdown::renderMainMix (src, opt);
            expect (again.ok, again.error);
        }

        beginTest ("the Main channel strip is applied, and left out when its switch is off");
        {
            mixdown::Source src;
            src.clips = { makeClip (constant, 48000) };
            src.strip.enabled[(size_t) StripModule::tapeSaturation] = false;
            src.strip.clipGainDb = 6.0206f;

            mixdown::Options opt;
            opt.file = dir.getChildFile ("strip.wav");
            opt.start = 0;
            opt.end = 48000;

            const auto res = mixdown::renderMainMix (src, opt);
            expect (res.ok, res.error);
            int ch = 0, b = 0;
            juce::int64 len = 0;
            double rate = 0;
            auto buf = readAll (opt.file, ch, len, rate, b);
            expectWithinAbsoluteError (buf.getSample (0, 30000), 1.0f, 1.0e-3f);

            src.strip.bypassAll = true;
            const auto off = mixdown::renderMainMix (src, opt);
            expect (off.ok, off.error);
            buf = readAll (opt.file, ch, len, rate, b);
            expectWithinAbsoluteError (buf.getSample (0, 30000), 0.5f, 1.0e-6f);
        }

        beginTest ("a part of the song, 16 bits with dither, and another sample rate");
        {
            mixdown::Source src;
            src.clips = { makeClip (constant, 48000) };
            src.strip.bypassAll = true;

            mixdown::Options opt;
            opt.file = dir.getChildFile ("part.wav");
            opt.start = 12000;
            opt.end = 36000;
            opt.bitDepth = 16;
            opt.dither = true;
            opt.outputRate = 44100.0;

            const auto res = mixdown::renderMainMix (src, opt);
            expect (res.ok, res.error);
            expectEquals ((int) res.framesWritten, 22050);

            int ch = 0, b = 0;
            juce::int64 len = 0;
            double rate = 0;
            auto buf = readAll (opt.file, ch, len, rate, b);
            expectEquals ((int) len, 22050);
            expectEquals (b, 16);
            expectWithinAbsoluteError (rate, 44100.0, 0.01);

            double worst = 0.0;
            for (int i = 3000; i < 19000; ++i)
                worst = juce::jmax (worst, (double) std::abs (buf.getSample (0, i) - 0.5f));

            expect (worst < 3.0 / 32768.0, "16-bit error " + juce::String (worst));
        }

        beginTest ("a cancelled export writes nothing, and a missing file is reported as silence");
        {
            mixdown::Source src;
            src.clips = { makeClip (constant, 48000) };
            mixdown::Options opt;
            opt.file = dir.getChildFile ("cancelled.wav");
            opt.start = 0;
            opt.end = 48000;

            std::atomic<bool> cancel { true };
            const auto res = mixdown::renderMainMix (src, opt, nullptr, &cancel);
            expect (! res.ok && res.cancelled);
            expect (! opt.file.existsAsFile());

            src.clips = { makeClip (dir.getChildFile ("nothing-here.wav"), 4800) };
            opt.end = 4800;
            const auto missing = mixdown::renderMainMix (src, opt);
            expect (missing.ok);
            expectEquals (missing.missingClips, 1);
            expect (missing.peakDb < -199.0);
        }

        beginTest ("the job renders on its own thread");
        {
            mixdown::Source src;
            src.clips = { makeClip (constant, 48000) };
            src.strip.bypassAll = true;
            mixdown::Options opt;
            opt.file = dir.getChildFile ("job.wav");
            opt.start = 0;
            opt.end = 48000;

            mixdown::Job job (src, opt);
            job.start();

            for (int i = 0; i < 500 && ! job.isFinished(); ++i)
                juce::Thread::sleep (10);

            expect (job.isFinished());
            expect (job.getResult().ok, job.getResult().error);
        }

        beginTest ("the Main track check, the range and the strip status");
        {
            TrackInfo t;
            const auto empty = mixdown::checkMainTrack (t);
            expect (! empty.ok && empty.error.isNotEmpty());

            Take take;
            take.number = 1;
            t.takes.push_back (take);
            const auto onlyTakes = mixdown::checkMainTrack (t);
            expect (! onlyTakes.ok && onlyTakes.error.contains ("Use Take"));

            t.clips = { makeClip (dir.getChildFile ("gone.wav"), 1000) };
            expect (! mixdown::checkMainTrack (t).ok);

            auto second = makeClip (constant, 48000);
            second.timelineStart = 1000;
            t.clips.push_back (second);
            const auto check = mixdown::checkMainTrack (t);
            expect (check.ok);
            expectEquals (check.missingFiles, 1);
            expectEquals (check.warnings.size(), 1);
            expectEquals ((int) check.firstSample, 1000);
            expectEquals ((int) check.lastSample, 49000);

            auto range = mixdown::resolveRange (0, -1, check);
            expect (range.valid && range.hasStartFlag && ! range.hasEndFlag);   // START always exists (0:00 by default)
            expectEquals ((int) range.end, 49000);

            range = mixdown::resolveRange (2000, 30000, check);
            expect (range.valid && range.hasStartFlag && range.hasEndFlag);
            expect (! mixdown::resolveRange (60000, -1, check).valid);
            expect (! mixdown::resolveRange (0, 500, check).valid);

            ChannelStripSettings strip;
            auto status = mixdown::describeStrip (strip);
            expect (status.enabled && status.activeModules.contains ("Tape Saturation"));
            strip.bypassAll = true;
            status = mixdown::describeStrip (strip);
            expect (! status.enabled && status.summary.startsWith ("DISABLED"));
        }

        beginTest ("the export options are kept and limited");
        {
            AppSettings s (dir.getChildFile ("settings.xml"));
            expectEquals (s.getExportSampleRate(), 0);
            expectEquals (s.getExportBitDepth(), 24);
            expect (! s.getExportRealtime() && s.getExportDither());
            s.setExportSampleRate (44100);
            s.setExportSampleRate (12345);
            s.setExportBitDepth (16);
            s.setExportBitDepth (20);
            expectEquals (s.getExportSampleRate(), 44100);
            expectEquals (s.getExportBitDepth(), 16);
            expect (apppaths::getExportFolder().getFileName() == "Export");
        }

        dir.deleteRecursively();
    }
};

static MixdownTests mixdownTests;
static ProjectTests projectTests;
static StripAndTransportTests stripAndTransportTests;
static TapeSaturationTests tapeSaturationTests;
static GainModuleTests gainModuleTests;
static GateExpanderTests gateExpanderTests;
static CompressorTests compressorTests;
static StripMeterTests stripMeterTests;
static FiveBandEqTests fiveBandEqTests;
static LimiterTests limiterTests;
static CaptureTests captureTests;
static PlaybackTests playbackTests;
static WaveformPeaksTests waveformPeaksTests;
static ClipEditTests clipEditTests;
static ClipFadeTests clipFadeTests;
static TakesTests takesTests;
static MergeClipsTests mergeClipsTests;
static LivePeaksTests livePeaksTests;
static EditHistoryTests editHistoryTests;

namespace
{
/** The JUCE unit test runner logs to the debugger only on Windows: send it to the console too, so that CI shows
    which test and which check failed. */
struct ConsoleLogger : public juce::Logger
{
    void logMessage (const juce::String& message) override
    {
        std::cout << message << std::endl;
    }
};
} // namespace

int main()
{
    ConsoleLogger logger;
    juce::Logger::setCurrentLogger (&logger);

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("ts9");

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        const auto* result = runner.getResult (i);
        failures += result->failures;

        if (result->failures > 0)
        {
            std::cout << "FAILED: " << result->unitTestName << " / " << result->subcategoryName << ": " << result->failures << " failed check(s)" << std::endl;

            for (const auto& message : result->messages)
                std::cout << "    " << message << std::endl;
        }
    }

    std::cout << (failures == 0 ? "All tests passed" : "Tests failed: " + juce::String (failures) + " check(s)") << std::endl;
    juce::Logger::setCurrentLogger (nullptr);
    return failures == 0 ? 0 : 1;
}
