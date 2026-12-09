#pragma once
#include <juce_core/juce_core.h>

/** Plain calculations for the timeline view (horizontal zoom and the bar marks), kept apart from the UI so they can be tested. */
namespace ts9::viewmath
{
constexpr double minPixelsPerSecond = 2.0;
constexpr double maxPixelsPerSecond = 400.0;
constexpr double defaultPixelsPerSecond = 30.0;     // shown as 100%

double clampZoom (double pixelsPerSecond) noexcept;

/** 100 at the default zoom. */
double zoomPercent (double pixelsPerSecond) noexcept;

/** The scroll position (pixels) after zooming from `oldPps` to `newPps` that keeps the time at `anchorX`
    (pixels from the left edge of the lanes) where it is on the screen. */
double scrollAfterZoom (double scrollPixels, double anchorX, double oldPps, double newPps) noexcept;

/** How many bars apart the bar marks are drawn, so that they are at least `minSpacingPixels` apart: 1, 2, 4, 8 ... */
int barStep (double secondsPerBar, double pixelsPerSecond, double minSpacingPixels = 40.0) noexcept;

/** Into how many equal parts a beat is divided by the grid lines of the lanes: 1 (beat lines only), 2 (1/2 beat lines
    too) or 4 (1/4 beat lines too), so that neighbouring lines are at least `minSpacingPixels` apart. */
int beatDivisions (double secondsPerBeat, double pixelsPerSecond, double minSpacingPixels = 40.0) noexcept;

/** The zoom that fits the time from `startSeconds` to `endSeconds` into `laneWidthPixels` (with a small margin). */
double fitZoom (double startSeconds, double endSeconds, double laneWidthPixels) noexcept;
} // namespace ts9::viewmath
