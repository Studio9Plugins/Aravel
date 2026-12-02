#include "dsp/ChannelStrip.h"

namespace ts9
{
void ChannelStrip::prepare (double sampleRate, int)
{
    currentSampleRate = sampleRate;
}

void ChannelStrip::setSettings (const ChannelStripSettings& s) { settings = s; }

void ChannelStrip::process (juce::AudioBuffer<float>& buffer) noexcept
{
    // TODO: tape saturation (oversampled) goes first.

    if (isActive (StripModule::gain))
        buffer.applyGain (juce::Decibels::decibelsToGain (settings.clipGainDb));

    // TODO: gate/expander, compressor and 5-band EQ, in that order.
}
} // namespace ts9
