#include "dsp/ChannelStrip.h"

namespace ts9
{
ChannelStrip::ChannelStrip()
{
    // Transparent until the first setSettings() (the app hands over the track's settings from its 30 Hz timer):
    // Tape Saturation is off, Clip Gain is at 0 dB.
    ChannelStripSettings neutral;
    neutral.enabled[(size_t) StripModule::tapeSaturation] = false;

    tape.prepare (48000.0);
    gate.prepare (48000.0);
    compressor.prepare (48000.0);
    eq.prepare (48000.0);
    limiter.prepare (48000.0);
    setSettings (neutral);
}

void ChannelStrip::prepare (double sampleRate, int)
{
    tape.prepare (sampleRate);
    gate.prepare (sampleRate);
    compressor.prepare (sampleRate);
    eq.prepare (sampleRate);
    limiter.prepare (sampleRate);
    tapeWasActive = false;
    eqWasActive = false;
    limiterWasActive = false;
    gateWasActive = false;
    compressorWasActive = false;
    gainPrimed = false;
}

void ChannelStrip::clearReductionMeters() noexcept
{
    if (gateReductionDb.load (std::memory_order_relaxed) != 0.0f)
        gateReductionDb.store (0.0f, std::memory_order_relaxed);

    if (compressorReductionDb.load (std::memory_order_relaxed) != 0.0f)
        compressorReductionDb.store (0.0f, std::memory_order_relaxed);

    if (limiterReductionDb.load (std::memory_order_relaxed) != 0.0f)
        limiterReductionDb.store (0.0f, std::memory_order_relaxed);
}

void ChannelStrip::setSettings (const ChannelStripSettings& s) noexcept
{
    unsigned mask = 0;
    for (size_t i = 0; i < s.enabled.size(); ++i)
        if (s.enabled[i])
            mask |= 1u << i;

    enabledMask.store (mask, std::memory_order_relaxed);
    bypassAll.store (s.bypassAll, std::memory_order_relaxed);
    clipGainDb.store (s.clipGainDb, std::memory_order_relaxed);
    phaseInvert.store (s.phaseInvert, std::memory_order_relaxed);
    gateThresholdDb.store (s.gateThresholdDb, std::memory_order_relaxed);
    gateRatio.store (s.gateRatio, std::memory_order_relaxed);
    gateDetectorHighPass.store (s.gateDetectorHighPass, std::memory_order_relaxed);
    compThresholdDb.store (s.compThresholdDb, std::memory_order_relaxed);
    compRatio.store (s.compRatio, std::memory_order_relaxed);
    compAttackMs.store (s.compAttackMs, std::memory_order_relaxed);
    compReleaseMs.store (s.compReleaseMs, std::memory_order_relaxed);
    compMakeupDb.store (s.compMakeupDb, std::memory_order_relaxed);
    eqHighPass.store (s.eqHighPass, std::memory_order_relaxed);
    limiterCeiling.store (s.limiterCeiling, std::memory_order_relaxed);

    for (size_t i = 0; i < s.eqFreqHz.size(); ++i)
    {
        eqFreqHz[i].store (s.eqFreqHz[i], std::memory_order_relaxed);
        eqGainDb[i].store (s.eqGainDb[i], std::memory_order_relaxed);
    }
    tapeDriveDb.store (s.tapeDriveDb, std::memory_order_relaxed);
    tapeTone.store (s.tapeTone, std::memory_order_relaxed);
}

ChannelStripSettings ChannelStrip::getSettings() const noexcept
{
    ChannelStripSettings s;
    const unsigned mask = enabledMask.load (std::memory_order_relaxed);

    for (size_t i = 0; i < s.enabled.size(); ++i)
        s.enabled[i] = (mask & (1u << i)) != 0;

    s.bypassAll = bypassAll.load (std::memory_order_relaxed);
    s.clipGainDb = clipGainDb.load (std::memory_order_relaxed);
    s.phaseInvert = phaseInvert.load (std::memory_order_relaxed);
    s.gateThresholdDb = gateThresholdDb.load (std::memory_order_relaxed);
    s.gateRatio = gateRatio.load (std::memory_order_relaxed);
    s.gateDetectorHighPass = gateDetectorHighPass.load (std::memory_order_relaxed);
    s.compThresholdDb = compThresholdDb.load (std::memory_order_relaxed);
    s.compRatio = compRatio.load (std::memory_order_relaxed);
    s.compAttackMs = compAttackMs.load (std::memory_order_relaxed);
    s.compReleaseMs = compReleaseMs.load (std::memory_order_relaxed);
    s.compMakeupDb = compMakeupDb.load (std::memory_order_relaxed);
    s.eqHighPass = eqHighPass.load (std::memory_order_relaxed);
    s.limiterCeiling = limiterCeiling.load (std::memory_order_relaxed);

    for (size_t i = 0; i < s.eqFreqHz.size(); ++i)
    {
        s.eqFreqHz[i] = eqFreqHz[i].load (std::memory_order_relaxed);
        s.eqGainDb[i] = eqGainDb[i].load (std::memory_order_relaxed);
    }
    s.tapeDriveDb = tapeDriveDb.load (std::memory_order_relaxed);
    s.tapeTone = tapeTone.load (std::memory_order_relaxed);
    return s;
}

void ChannelStrip::process (juce::AudioBuffer<float>& buffer) noexcept
{
    const bool bypass = bypassAll.load (std::memory_order_relaxed);
    const unsigned mask = enabledMask.load (std::memory_order_relaxed);

    if (bypass)
    {
        tapeWasActive = false;
        gateWasActive = false;
        compressorWasActive = false;
        eqWasActive = false;
        limiterWasActive = false;
        clearReductionMeters();
        lastGain = 1.0f;
        gainPrimed = true;
        return;
    }

    const bool tapeActive = (mask & (1u << (unsigned) StripModule::tapeSaturation)) != 0;

    if (tapeActive)
    {
        if (! tapeWasActive)
            tape.reset();   // old filter memory from before the module was switched off

        tape.setParameters (tapeDriveDb.load (std::memory_order_relaxed), tapeTone.load (std::memory_order_relaxed));
        tape.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
    }

    tapeWasActive = tapeActive;

    // Gain: Clip Gain and Phase Invert in one signed gain. A change is a linear ramp over the block (no zipper noise,
    // no look-ahead, so no latency); the first block after prepare() starts at its target.
    float target = 1.0f;

    if ((mask & (1u << (unsigned) StripModule::gain)) != 0)
    {
        const float db = juce::jlimit (ChannelStripSettings::clipGainMinDb, ChannelStripSettings::clipGainMaxDb,
                                       clipGainDb.load (std::memory_order_relaxed));
        target = juce::Decibels::decibelsToGain (db);

        if (phaseInvert.load (std::memory_order_relaxed))
            target = -target;
    }

    if (! gainPrimed)
    {
        lastGain = target;
        gainPrimed = true;
    }

    buffer.applyGainRamp (0, buffer.getNumSamples(), lastGain, target);   // does nothing while both are 1
    lastGain = target;

    // Gate/Expander (downward expander, after the gain). Switched off, it first returns to unity gain, then costs nothing.
    const bool gateActive = (mask & (1u << (unsigned) StripModule::gateExpander)) != 0;

    if (gateActive && ! gateWasActive)
        gate.reset();

    gate.setParameters (gateThresholdDb.load (std::memory_order_relaxed), gateRatio.load (std::memory_order_relaxed),
                        gateDetectorHighPass.load (std::memory_order_relaxed));
    gate.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), gateActive);
    gateWasActive = gateActive;
    gateReductionDb.store (gateActive ? (float) gate.getGainDb() : 0.0f, std::memory_order_relaxed);

    // Compressor (RMS, program-dependent release, with makeup gain). Switched off, it first returns to unity gain.
    const bool compressorActive = (mask & (1u << (unsigned) StripModule::compressor)) != 0;

    compressor.setParameters (compThresholdDb.load (std::memory_order_relaxed), compRatio.load (std::memory_order_relaxed),
                              compAttackMs.load (std::memory_order_relaxed), compReleaseMs.load (std::memory_order_relaxed),
                              compMakeupDb.load (std::memory_order_relaxed));

    if (compressorActive && ! compressorWasActive)
        compressor.reset();

    compressor.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), compressorActive);
    compressorWasActive = compressorActive;
    compressorReductionDb.store (compressorActive ? (float) compressor.getReductionDb() : 0.0f, std::memory_order_relaxed);

    // 5 Band EQ: high-pass and four bands, IIR, no latency. Flat (0 dB everywhere, high-pass off) it leaves the signal as is.
    const bool eqActive = (mask & (1u << (unsigned) StripModule::eq)) != 0;

    std::array<float, 4> eqFreqs, eqGains;
    for (size_t i = 0; i < eqFreqs.size(); ++i)
    {
        eqFreqs[i] = eqFreqHz[i].load (std::memory_order_relaxed);
        eqGains[i] = eqGainDb[i].load (std::memory_order_relaxed);
    }

    eq.setParameters (eqHighPass.load (std::memory_order_relaxed), eqFreqs, eqGains);

    if (eqActive && ! eqWasActive)
        eq.reset();

    eq.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), eqActive);
    eqWasActive = eqActive;

    // Limiter: the last module, brickwall, no latency. Switched off, the gain returns to unity with the release.
    const bool limiterActive = (mask & (1u << (unsigned) StripModule::limiter)) != 0;

    limiter.setCeiling (limiterCeiling.load (std::memory_order_relaxed));

    if (limiterActive && ! limiterWasActive)
        limiter.reset();

    limiter.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), limiterActive);
    limiterWasActive = limiterActive;
    limiterReductionDb.store (limiterActive ? (float) limiter.getGainDb() : 0.0f, std::memory_order_relaxed);
}
} // namespace ts9
