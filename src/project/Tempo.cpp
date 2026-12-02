#include "project/Tempo.h"
#include <cmath>

namespace ts9
{
double Tempo::secondsPerBeat() const noexcept
{
    return (60.0 / bpm) * (4.0 / (double) signature.denominator);
}

double Tempo::secondsPerBar() const noexcept
{
    return secondsPerBeat() * (double) signature.numerator;
}

juce::int64 Tempo::barsToSamples (double bars, double sampleRate) const noexcept
{
    return (juce::int64) std::llround (juce::jmax (0.0, bars) * secondsPerBar() * juce::jmax (0.0, sampleRate));
}

BarsBeats Tempo::toBarsBeats (double seconds) const noexcept
{
    const double totalBeats = juce::jmax (0.0, seconds) / secondsPerBeat();
    const int bar = (int) std::floor (totalBeats / signature.numerator);
    const double beatInBar = totalBeats - (double) bar * signature.numerator;
    const int wholeBeat = (int) std::floor (beatInBar);
    const int tick = juce::jmin (ticksPerBeat - 1,
                                 (int) std::floor ((beatInBar - wholeBeat) * ticksPerBeat));
    return { bar + 1, wholeBeat + 1, tick };
}

double Tempo::toSeconds (const BarsBeats& bb) const noexcept
{
    const double beats = (double) (bb.bar - 1) * signature.numerator
                       + (double) (bb.beat - 1)
                       + (double) bb.tick / ticksPerBeat;
    return beats * secondsPerBeat();
}

double Tempo::snap (double seconds, SnapValue value) const noexcept
{
    double gridBeats = 0.0;

    switch (value)
    {
        case SnapValue::off:          return seconds;
        case SnapValue::bar:          gridBeats = signature.numerator; break;
        case SnapValue::beat:         gridBeats = 1.0;  break;
        case SnapValue::halfBeat:     gridBeats = 0.5;  break;
        case SnapValue::quarterBeat:  gridBeats = 0.25; break;
    }

    const double step = gridBeats * secondsPerBeat();
    return std::round (seconds / step) * step;
}
} // namespace ts9
