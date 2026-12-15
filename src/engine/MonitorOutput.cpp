#include "engine/MonitorOutput.h"
#include "engine/DeviceProfile.h"

#if JUCE_MAC
 #include <CoreAudio/CoreAudio.h>
#endif

namespace ts9
{
static constexpr int scratchSize = 8192;
static constexpr juce::uint32 retryMs = 3000;

static juce::AudioIODeviceType* createDeviceType()
{
   #if JUCE_MAC
    return juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio();
   #elif JUCE_WINDOWS
    // Windows Audio in shared mode: it works next to the mixer's ASIO driver, and other programs stay audible.
    return juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared);
   #elif JUCE_LINUX
    return juce::AudioIODeviceType::createAudioIODeviceType_ALSA();
   #else
    return nullptr;
   #endif
}

MonitorOutput::MonitorOutput() : type (createDeviceType())
{
    for (auto& s : scratch)
        s.assign ((size_t) scratchSize, 0.0f);

    if (type != nullptr)
    {
        type->scanForDevices();
        readAggregates();
        type->addListener (this);
    }
}

MonitorOutput::~MonitorOutput()
{
    if (type != nullptr)
        type->removeListener (this);

    close();
}

juce::StringArray MonitorOutput::getDeviceNames() const
{
    juce::StringArray names;

    if (type != nullptr)
        for (const auto& name : type->getDeviceNames (false))
            if (name != mainDeviceName && ! aggregates.contains (name) && ! DeviceProfile::isMixerName (name))
                names.add (name);

    return names;
}

void MonitorOutput::rescan()
{
    if (type == nullptr)
        return;

    const auto before = getDeviceNames();
    type->scanForDevices();
    readAggregates();

    if (getDeviceNames() != before)
        audioDeviceListChanged();
}

void MonitorOutput::readAggregates()
{
    aggregates.clear();

   #if JUCE_MAC
    const AudioObjectPropertyAddress list { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, 0 };
    UInt32 size = 0;

    if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &list, 0, nullptr, &size) != noErr || size == 0)
        return;

    std::vector<AudioDeviceID> ids (size / sizeof (AudioDeviceID));

    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &list, 0, nullptr, &size, ids.data()) != noErr)
        return;

    ids.resize (size / sizeof (AudioDeviceID));

    for (const auto id : ids)
    {
        const AudioObjectPropertyAddress transport { kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, 0 };
        UInt32 kind = 0;
        size = sizeof (kind);

        if (AudioObjectGetPropertyData (id, &transport, 0, nullptr, &size, &kind) != noErr || kind != kAudioDeviceTransportTypeAggregate)
            continue;

        const AudioObjectPropertyAddress nameOf { kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, 0 };
        CFStringRef name = nullptr;
        size = sizeof (name);

        if (AudioObjectGetPropertyData (id, &nameOf, 0, nullptr, &size, &name) == noErr && name != nullptr)
        {
            aggregates.add (juce::String::fromCFString (name));
            CFRelease (name);
        }
    }
   #endif
}

void MonitorOutput::setDevice (const juce::String& name)
{
    if (name == chosen)
        return;

    close();
    chosen = name;
    nextTry = 0;

    if (chosen.isEmpty())
        setState (State::off);
    else
        open();
}

void MonitorOutput::setState (State newState, const juce::String& errorText)
{
    if (state == newState && error == errorText)
        return;

    state = newState;
    error = errorText;
    sendChangeMessage();
}

void MonitorOutput::open()
{
    nextTry = juce::Time::getMillisecondCounter() + retryMs;

    if (! getDeviceNames().contains (chosen))
    {
        setState (State::notConnected);
        return;
    }

    device.reset (type->createDevice (chosen, {}));

    if (device == nullptr)
    {
        setState (State::failed, "it cannot be opened");
        return;
    }

    // The rate that the device has now, if possible: other programs are using it too. The link converts.
    const auto rates = device->getAvailableSampleRates();
    double rate = device->getCurrentSampleRate();

    if (! rates.contains (rate))
        rate = rates.contains (sourceRate.load()) ? sourceRate.load() : (rates.isEmpty() ? sourceRate.load() : rates.getFirst());

    juce::BigInteger outputs;
    outputs.setRange (0, juce::jlimit (1, 2, device->getOutputChannelNames().size()), true);

    const auto problem = device->open ({}, outputs, rate, device->getDefaultBufferSize());

    if (problem.isNotEmpty() || ! device->isOpen())
    {
        device.reset();
        setState (State::failed, problem.isNotEmpty() ? problem : juce::String ("it cannot be opened"));
        return;
    }

    device->start (this);
    active.store (true, std::memory_order_release);
    setState (State::playing);
}

void MonitorOutput::close()
{
    active.store (false, std::memory_order_release);

    if (device != nullptr)
    {
        device->stop();     // the callback does not run after this
        device->close();
        device.reset();
    }
}

void MonitorOutput::audioDeviceListChanged()
{
    readAggregates();

    if (chosen.isNotEmpty())
    {
        const bool there = getDeviceNames().contains (chosen);

        if (! there && device != nullptr)
        {
            close();
            setState (State::notConnected);
        }
        else if (there && device == nullptr)
        {
            open();
        }
    }

    sendChangeMessage();
}

void MonitorOutput::update (const juce::String& mainDevice)
{
    if (mainDeviceName != mainDevice)
    {
        mainDeviceName = mainDevice;
        audioDeviceListChanged();   // the list leaves it out, and it cannot be the monitor as well
    }

    if (chosen.isEmpty() || type == nullptr)
        return;

    const auto time = juce::Time::getMillisecondCounter();

    if (device != nullptr)
    {
        if (! device->isPlaying())
        {
            // The system stopped it (a changed sample rate, a device that went to sleep): try again, not in a tight loop.
            if (time >= nextTry)
            {
                close();
                open();
            }
        }
        else if (! juce::approximatelyEqual (linkRate.load(), sourceRate.load()))
        {
            device->stop();         // the mixer's sample rate changed: prepare the link again
            device->start (this);
        }

        return;
    }

    if (time < nextTry)
        return;

   #if JUCE_LINUX
    type->scanForDevices();         // nobody tells us that the device is back
   #endif

    open();
}

void MonitorOutput::push (const float* left, const float* right, int numSamples) noexcept
{
    link.push (left, right, numSamples, now());
}

void MonitorOutput::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    const double rate = sourceRate.load();
    link.prepare (rate, d->getCurrentSampleRate());
    linkRate.store (rate);
}

void MonitorOutput::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs, int numSamples,
                                                      const juce::AudioIODeviceCallbackContext&)
{
    const juce::ScopedNoDenormals noDenormals;

    for (int c = 0; c < numOutputs; ++c)
        if (outputs[c] != nullptr)
            juce::FloatVectorOperations::clear (outputs[c], numSamples);

    if (numSamples > scratchSize || ! juce::approximatelyEqual (linkRate.load(), sourceRate.load()))
        return;

    link.pull (scratch[0].data(), scratch[1].data(), numSamples, now());

    if (numOutputs >= 2 && outputs[0] != nullptr && outputs[1] != nullptr)
    {
        juce::FloatVectorOperations::copy (outputs[0], scratch[0].data(), numSamples);
        juce::FloatVectorOperations::copy (outputs[1], scratch[1].data(), numSamples);
    }
    else if (numOutputs >= 1 && outputs[0] != nullptr)     // a mono device
    {
        juce::FloatVectorOperations::addWithMultiply (outputs[0], scratch[0].data(), 0.5f, numSamples);
        juce::FloatVectorOperations::addWithMultiply (outputs[0], scratch[1].data(), 0.5f, numSamples);
    }
}
} // namespace ts9
