#include "engine/AudioEngine.h"
#include <algorithm>

namespace ts9
{
AudioEngine::AudioEngine (Transport& transportToUse) : transport (transportToUse), playback (transportToUse)
{
    for (auto& b : monitorBuffer)
        b.assign ((size_t) monitorBlock, 0.0f);

    loopPulse.assign ((size_t) maxLoopPulse, 0.0f);
    loopRecL.assign ((size_t) maxLoopRecord, 0.0f);
    loopRecR.assign ((size_t) maxLoopRecord, 0.0f);
}

AudioEngine::~AudioEngine() { shutdown(); }

juce::String AudioEngine::initialise (int maxInputs, int maxOutputs, const DeviceProfile& newProfile,
                                      const juce::XmlElement* savedState)
{
    profile = &newProfile;
    playback.setProfile (newProfile);

    auto error = deviceManager.initialise (maxInputs, maxOutputs, savedState, true);

    if (error.isEmpty() && savedState == nullptr)
        selectModel12IfPresent();

    if (error.isEmpty())
        deviceManager.addAudioCallback (this);

    return error;
}

void AudioEngine::setModel (Model model)
{
    const auto& newProfile = DeviceProfile::get (model);

    if (&newProfile == profile)
        return;

    capture.stop();

    if (deviceManager.getCurrentAudioDevice() != nullptr)
    {
        // The tracks are laid out when the device starts: stop it, change the layout, start it again.
        deviceManager.closeAudioDevice();
        profile = &newProfile;
        playback.setProfile (newProfile);
        deviceManager.restartLastAudioDevice();
    }
    else
    {
        profile = &newProfile;
        playback.setProfile (newProfile);
    }
}

/** First run (nothing saved): if a TASCAM Model 12, 16 or 24 is connected, use it instead of whatever the system default is.
    ASIO is preferred when the driver is installed. */
void AudioEngine::selectModel12IfPresent()
{
    juce::String bestType, bestInput, bestOutput;

    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        juce::String input, output;

        auto isTascamModel = [] (const juce::String& name)
        {
            return name.containsIgnoreCase ("model 12") || name.containsIgnoreCase ("model 16") || name.containsIgnoreCase ("model 24");
        };

        for (auto& name : type->getDeviceNames (true))
            if (isTascamModel (name))
                input = name;

        for (auto& name : type->getDeviceNames (false))
            if (isTascamModel (name))
                output = name;

        if (input.isNotEmpty() && output.isNotEmpty()
            && (bestType.isEmpty() || type->getTypeName().containsIgnoreCase ("ASIO")))
        {
            bestType = type->getTypeName();
            bestInput = input;
            bestOutput = output;
        }
    }

    if (bestType.isEmpty())
        return;

    deviceManager.setCurrentAudioDeviceType (bestType, true);

    auto setup = deviceManager.getAudioDeviceSetup();
    setup.inputDeviceName = bestInput;
    setup.outputDeviceName = bestOutput;
    setup.useDefaultInputChannels = true;
    setup.useDefaultOutputChannels = true;
    deviceManager.setAudioDeviceSetup (setup, true);
}

void AudioEngine::shutdown()
{
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
    monitorOutput.setDevice ({});
    capture.stop();
    playback.shutdown();
}

DeviceInfo AudioEngine::getDeviceInfo() const
{
    DeviceInfo info;

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        info.open = true;
        info.name = device->getName();
        info.typeName = device->getTypeName();
        info.activeInputs = device->getActiveInputChannels().countNumberOfSetBits();
        info.activeOutputs = device->getActiveOutputChannels().countNumberOfSetBits();
        info.deviceInputs = device->getInputChannelNames().size();
        info.deviceOutputs = device->getOutputChannelNames().size();
        info.sampleRate = device->getCurrentSampleRate();
        info.bitDepth = device->getCurrentBitDepth();
        info.bufferSize = device->getCurrentBufferSizeSamples();
    }

    return info;
}

bool AudioEngine::runLoopback (int outputChannel, const std::vector<float>& pulse, int inputLeft, int inputRight,
                               int numSamples, std::vector<float>& recordedLeft, std::vector<float>& recordedRight,
                               const std::function<bool()>& shouldCancel)
{
    if (pulse.empty() || (int) pulse.size() > maxLoopPulse || numSamples <= (int) pulse.size() || numSamples > maxLoopRecord)
        return false;

    if (deviceManager.getCurrentAudioDevice() == nullptr)
        return false;

    const juce::ScopedLock sl (loopLock);

    std::copy (pulse.begin(), pulse.end(), loopPulse.begin());
    loopPulseLen = (int) pulse.size();
    loopRecLen = numSamples;
    loopOut = outputChannel;
    loopInL = inputLeft;
    loopInR = inputRight;
    loopPos = 0;
    loopState.store (1);   // from here the audio thread plays the pulse and records

    const auto rate = juce::jmax (1.0, sampleRate.load());
    const auto timeout = juce::Time::getMillisecondCounter() + (juce::uint32) (1000.0 * numSamples / rate) + 2000u;

    while (loopState.load() != 2)
    {
        if (shouldCancel() || juce::Time::getMillisecondCounter() > timeout)
        {
            loopState.store (0);
            return false;
        }

        juce::Thread::sleep (5);
    }

    recordedLeft.assign (loopRecL.begin(), loopRecL.begin() + numSamples);
    recordedRight.assign (loopRecR.begin(), loopRecR.begin() + numSamples);
    loopState.store (0);
    return true;
}

void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const double rate = device->getCurrentSampleRate();
    sampleRate.store (rate);
    monitorOutput.setSourceRate (rate);

    // Allocates the capture FIFOs (and stops a recording if the device changed).
    capture.prepare (profile->usbInputs, rate);
    playback.prepare (profile->numTracks, rate, device->getCurrentBufferSizeSamples());
}

void AudioEngine::audioDeviceStopped() {}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                    float* const* outputChannelData, int numOutputChannels,
                                                    int numSamples,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    // Denormal numbers (the tails of filters and envelopes) are very slow on many CPUs: flush them for this callback.
    juce::ScopedNoDenormals noDenormals;

    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    const bool running = transport.getState() != TransportState::stopped;
    const auto position = transport.getPositionSamples();   // the timeline position of the first sample of this block

    // Up to the song end marker and not past it: the part of this block after the marker is not played or recorded.
    int playSamples = numSamples;

    if (running)
    {
        const auto end = transport.getSongEnd();

        if (end >= 0 && position < end)
            playSamples = (int) juce::jmin ((juce::int64) numSamples, end - position);
    }

    capture.process (inputChannelData, numInputChannels, playSamples, position, running);

    // Monitoring is off during the setup check: its pulse and recording must not hear the inputs.
    const bool monitoring = inputMonitoring.load (std::memory_order_relaxed) && loopState.load() == 0;

    // The monitor signal for a separate device goes to its own buffer, and from there to that device's callback.
    float* const separate[2] = { monitorBuffer[0].data(), monitorBuffer[1].data() };
    const bool useSeparate = monitorOutput.isActive() && numSamples <= monitorBlock;

    if (useSeparate)
        for (auto* m : separate)
            juce::FloatVectorOperations::clear (m, numSamples);

    playback.process (inputChannelData, numInputChannels, outputChannelData, numOutputChannels, playSamples, position, running,
                      monitoring, capture, liveMain.load (std::memory_order_relaxed) && loopState.load() == 0,
                      useSeparate ? separate : nullptr);

    if (useSeparate)
        monitorOutput.push (separate[0], separate[1], numSamples);

    // Setup check: play the pulse on one output and record two inputs from the same moment.
    if (loopState.load() == 1)
    {
        float* out = (loopOut < numOutputChannels) ? outputChannelData[loopOut] : nullptr;
        const float* inL = (loopInL < numInputChannels) ? inputChannelData[loopInL] : nullptr;
        const float* inR = (loopInR < numInputChannels) ? inputChannelData[loopInR] : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            const int pos = loopPos + i;

            if (out != nullptr && pos < loopPulseLen)
                out[i] += loopPulse[(size_t) pos];

            if (pos < loopRecLen)
            {
                loopRecL[(size_t) pos] = inL != nullptr ? inL[i] : 0.0f;
                loopRecR[(size_t) pos] = inR != nullptr ? inR[i] : 0.0f;
            }
        }

        loopPos += numSamples;

        if (loopPos >= loopRecLen)
            loopState.store (2);
    }

    transport.advance (numSamples);
}
} // namespace ts9
