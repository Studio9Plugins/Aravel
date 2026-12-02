#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

namespace ts9
{
/** Fixed playback order: Tape Saturation -> Gain -> Gate/Expander -> Compressor -> EQ. */
enum class StripModule { tapeSaturation = 0, gain, gateExpander, compressor, eq };
constexpr int numStripModules = 5;

struct ChannelStripSettings
{
    std::array<bool, numStripModules> enabled { true, true, true, true, true };
    bool bypassAll = false;
    float clipGainDb = 0.0f;
};

class ChannelStrip
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void setSettings (const ChannelStripSettings&);
    const ChannelStripSettings& getSettings() const noexcept { return settings; }

    /** Processes one mono block in place. Only Clip Gain is implemented so far. */
    void process (juce::AudioBuffer<float>&) noexcept;

private:
    bool isActive (StripModule m) const noexcept
    {
        return ! settings.bypassAll && settings.enabled[(size_t) m];
    }

    ChannelStripSettings settings;
    double currentSampleRate = 48000.0;
};
} // namespace ts9
