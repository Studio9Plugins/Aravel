#include "project/ViewMath.h"
#include <cmath>

namespace ts9::viewmath
{
double clampZoom (double pixelsPerSecond) noexcept
{
    return juce::jlimit (minPixelsPerSecond, maxPixelsPerSecond, pixelsPerSecond);
}

double zoomPercent (double pixelsPerSecond) noexcept
{
    return 100.0 * pixelsPerSecond / defaultPixelsPerSecond;
}

double scrollAfterZoom (double scrollPixels, double anchorX, double oldPps, double newPps) noexcept
{
    if (oldPps <= 0.0)
        return scrollPixels;

    const double anchorSeconds = (scrollPixels + anchorX) / oldPps;   // the time under the anchor
    return juce::jmax (0.0, anchorSeconds * newPps - anchorX);
}

int barStep (double secondsPerBar, double pixelsPerSecond, double minSpacingPixels) noexcept
{
    const double barPixels = secondsPerBar * pixelsPerSecond;
    int step = 1;

    while (barPixels > 0.0 && (double) step * barPixels < minSpacingPixels && step < 4096)
        step *= 2;

    return step;
}

int beatDivisions (double secondsPerBeat, double pixelsPerSecond, double minSpacingPixels) noexcept
{
    const double beatPixels = secondsPerBeat * pixelsPerSecond;

    if (beatPixels >= 4.0 * minSpacingPixels)
        return 4;

    if (beatPixels >= 2.0 * minSpacingPixels)
        return 2;

    return 1;
}

bool useCompactTime (double pixelsPerSecond) noexcept
{
    return pixelsPerSecond >= defaultPixelsPerSecond;
}

juce::String formatTimestamp (double seconds, bool compact)
{
    const double safe = juce::jmax (0.0, seconds);
    const auto total = (juce::int64) std::floor (safe + 1.0e-6);
    const auto secs = (int) (total % 60);

    if (compact)
    {
        const auto millis = (int) juce::jlimit ((juce::int64) 0, (juce::int64) 999, (juce::int64) std::floor ((safe - (double) total) * 1000.0 + 1.0e-6));
        return juce::String::formatted ("%02d.%02d.%03d", (int) (total / 60), secs, millis);
    }

    return juce::String::formatted ("%02d:%02d.%02d", (int) (total / 3600), (int) ((total / 60) % 60), secs);
}

double fitZoom (double startSeconds, double endSeconds, double laneWidthPixels) noexcept
{
    const double span = juce::jmax (1.0, endSeconds - startSeconds);
    return clampZoom (juce::jmax (1.0, laneWidthPixels) * 0.96 / span);
}
} // namespace ts9::viewmath
