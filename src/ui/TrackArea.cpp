#include "ui/TrackArea.h"
#include "project/ClipEdit.h"
#include "project/ViewMath.h"
#include "ui/Colours.h"
#include <cmath>
#include <cstdlib>

namespace ts9
{
namespace
{
/** The width of `text` at 10 pt. */
int textWidthFor (const juce::String& text, bool bold)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (juce::Font (juce::FontOptions (10.0f, bold ? juce::Font::bold : juce::Font::plain)), text, 0.0f, 0.0f);
    return (int) std::ceil (glyphs.getBoundingBox (0, -1, true).getWidth());
}

/** The width of a ruler flag that shows `text` (bold) with a little padding. */
int flagWidthFor (const juce::String& text)   { return textWidthFor (text, true) + 10; }

constexpr int playheadFlagY = 36;        // the playhead time flag sits in the third row of the ruler (song flags: first row, punch flags: second)
constexpr int playheadFlagHeight = 14;
constexpr int flagRepaintPad = 96;       // how far the playhead time flag reaches to either side of the playhead
}

// ---------------------------------------------------------------- Ruler
void TrackArea::Ruler::paint (juce::Graphics& g)
{
    g.fillAll (colours::stripPanel);
    g.setColour (colours::border);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    g.setColour (colours::mutedText);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("SONG", 12, 0, TrackRow::headerWidth - 12, 28, juce::Justification::centredLeft);
    g.drawText ("PUNCH", 12, 28, TrackRow::headerWidth - 12, 28, juce::Justification::centredLeft);

    // The bars scroll; keep them out of the (fixed) header corner.
    g.reduceClipRegion (TrackRow::headerWidth, 0, getWidth() - TrackRow::headerWidth, getHeight());

    const double secondsPerBar = project.tempo.secondsPerBar();
    const int step = viewmath::barStep (secondsPerBar, view.pixelsPerSecond);   // zoomed out: every 2nd, 4th ... bar
    int bar = juce::jmax (0, (int) std::floor ((view.scrollPixels / view.pixelsPerSecond) / secondsPerBar));
    bar -= bar % step;

    // Under each bar number the time of the bar line: "HH:mm.ss" zoomed out, "mm.ss" zoomed in. It is left out where
    // the bar lines are too close together for it.
    const bool compactTime = viewmath::useCompactTime (view.pixelsPerSecond);
    const int timeWidth = textWidthFor (compactTime ? "00.00.000" : "00:00.00", false) + 4;
    const bool showTimes = step * secondsPerBar * view.pixelsPerSecond >= (double) (timeWidth + 6);

    for (double s = bar * secondsPerBar;; s += step * secondsPerBar, bar += step)
    {
        const int x = TrackRow::headerWidth + view.xForSeconds (s);
        if (x >= getWidth())
            break;

        g.setColour (colours::border);
        g.drawVerticalLine (x, 32.0f, (float) getHeight());   // the top rows are for the song and punch markers
        g.setColour (colours::mutedText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (juce::String (bar + 1), x + 4, 31, 40, 13, juce::Justification::centredLeft);

        if (showTimes)
        {
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (viewmath::formatTimestamp (s, compactTime), x + 4, 43, timeWidth, 12, juce::Justification::centredLeft);
        }
    }
}

int TrackArea::Ruler::markerAt (int x, int y) const
{
    if (x < TrackRow::headerWidth || view.sampleRate <= 0.0)
        return 0;

    constexpr int grab = 6;

    struct Candidate { int id; juce::int64 samples; };
    const Candidate candidates[] = { { 1, view.songStart }, { 2, view.songEnd }, { 3, view.punchIn }, { 4, view.punchOut } };

    int best = 0, bestDistance = grab + 1;

    for (const auto& c : candidates)
    {
        if (c.samples < 0 && c.id != 1)   // not set
            continue;

        const int markerX = TrackRow::headerWidth + view.xForSeconds ((double) c.samples / view.sampleRate);
        int distance = std::abs (x - markerX);

        // The first row of the ruler is for the song markers, the second for the punch marks: prefer the row the mouse is in.
        const bool isSong = c.id <= 2;

        if (isSong != (y < 17))
            distance += 3;

        if (distance < bestDistance)
        {
            best = c.id;
            bestDistance = distance;
        }
    }

    return best;
}

juce::int64 TrackArea::Ruler::samplesAtX (int x) const
{
    const double seconds = (view.scrollPixels + (double) (x - TrackRow::headerWidth)) / view.pixelsPerSecond;
    return (juce::int64) std::llround (juce::jmax (0.0, seconds) * view.sampleRate);
}

void TrackArea::Ruler::mouseDown (const juce::MouseEvent& e)
{
    dragMarker = markerAt (e.x, e.y);

    if (dragMarker != 0)   // grab a song marker or a punch mark: drag it, or right-click to clear it
    {
        if (e.mods.isPopupMenu())
        {
            if (dragMarker <= 2 && onMarkerMoved != nullptr)
                onMarkerMoved (dragMarker == 1, dragMarker == 1 ? 0 : -1);
            else if (dragMarker > 2 && onPunchMarkerMoved != nullptr)
                onPunchMarkerMoved (dragMarker == 3, -1);

            dragMarker = 0;
        }

        pressing = false;
        return;
    }

    pressing = e.x >= TrackRow::headerWidth;   // the corner above the track headers does nothing

    if (pressing && onPosition != nullptr)
        onPosition (e.x);
}

void TrackArea::Ruler::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMarker != 0)
    {
        const auto samples = snapToSamples (samplesAtX (e.x), view.sampleRate, project.tempo, view.snap);

        if (dragMarker <= 2 && onMarkerMoved != nullptr)
            onMarkerMoved (dragMarker == 1, samples);
        else if (dragMarker > 2 && onPunchMarkerMoved != nullptr)
            onPunchMarkerMoved (dragMarker == 3, samples);

        return;
    }

    if (pressing && onPosition != nullptr)
        onPosition (juce::jlimit (TrackRow::headerWidth, juce::jmax (TrackRow::headerWidth, getWidth()), e.x));
}

void TrackArea::Ruler::mouseUp (const juce::MouseEvent&)
{
    pressing = false;
    dragMarker = 0;
}

// ----------------------------------------------------------------- List
void TrackArea::List::rebuild()
{
    rows.clear();
    removeAllChildren();
    selectedIndex = -1;

    for (int i = 0; i < project.activeTrackCount(); ++i)
    {
        auto row = std::make_unique<TrackRow> (project, view, i);
        row->onSelected = [this] (int idx) { select (idx); };
        row->onHeightChanged = [this] { updateSize(); };
        row->onClipSelected = [this] (int track, int clip) { if (onClipSelected != nullptr) onClipSelected (track, clip); };
        row->onClipsChanged = [this] (int track, const std::vector<Clip>& before, const juce::String& name)
        {
            if (onClipsChanged != nullptr)
                onClipsChanged (track, before, name);
        };
        row->onTakesChanged = [this] (int track, const std::vector<Clip>& clipsBefore, const std::vector<Take>& takesBefore,
                                      const juce::String& name)
        {
            if (onTakesChanged != nullptr)
                onTakesChanged (track, clipsBefore, takesBefore, name);
        };
        row->onTrackAtPoint = [this, r = row.get()] (juce::Point<int> p)
        {
            const auto q = p + r->getPosition();   // in the coordinates of the list

            for (size_t i = 0; i < rows.size(); ++i)
                if (rows[i]->getBounds().contains (q))
                    return (int) i;

            return -1;
        };
        row->onDropTargetHover = [this] (int target)
        {
            for (size_t i = 0; i < rows.size(); ++i)
                rows[i]->setDropTarget ((int) i == target);
        };
        row->onStatusMessage = [this] (const juce::String& message)
        {
            if (onStatusMessage != nullptr)
                onStatusMessage (message);
        };
        row->onMainOutputChosen = [this] (int choice)
        {
            if (onMainOutputChosen != nullptr)
                onMainOutputChosen (choice);
        };
        row->onClipDroppedOnTrack = [this] (int from, int to, int clip, juce::int64 start, bool copy)
        {
            if (onClipDroppedOnTrack != nullptr)
                onClipDroppedOnTrack (from, to, clip, start, copy);
        };
        addAndMakeVisible (*row);
        rows.push_back (std::move (row));
    }

    updateSize();
}

void TrackArea::List::refreshRows()
{
    for (auto& row : rows)
        row->refreshTakes();

    updateSize();   // the rows may have got taller or shorter (take lanes)
    repaint();
}

void TrackArea::List::updateButtonStates()
{
    for (auto& row : rows)
        row->updateButtonStates();
}

void TrackArea::List::updateMeters()
{
    for (auto& row : rows)
        row->updateMeter();
}

void TrackArea::List::applyMeterOptions()
{
    for (auto& row : rows)
        row->applyMeterOptions();
}

void TrackArea::List::select (int index)
{
    selectedIndex = index;

    for (size_t i = 0; i < rows.size(); ++i)
        rows[i]->setSelected ((int) i == index);

    if (onSelected != nullptr)
        onSelected (index);
}

int TrackArea::List::getTotalHeight() const
{
    int total = 0;
    for (auto& row : rows)
        total += row->getRowHeight();
    return total;
}

void TrackArea::List::updateSize()
{
    setSize (getWidth(), getTotalHeight());
    resized();
}

void TrackArea::List::resized()
{
    int y = 0;
    for (auto& row : rows)
    {
        const int h = row->getRowHeight();
        row->setBounds (0, y, getWidth(), h);
        y += h;
    }
}

// ------------------------------------------------------------ TrackArea
TrackArea::TrackArea (Project& p)
    : project (p), ruler (p, view), list (p, view)
{
    view.waveforms = &waveformCache;
    waveformCache.addChangeListener (this);

    addAndMakeVisible (ruler);

    setStartButton.onClick = [this] { if (onSetSongStart != nullptr) onSetSongStart(); };
    setEndButton.onClick = [this] { if (onSetSongEnd != nullptr) onSetSongEnd(); };

    setPunchInButton.onClick = [this] { if (onSetPunchIn != nullptr) onSetPunchIn(); };
    setPunchOutButton.onClick = [this] { if (onSetPunchOut != nullptr) onSetPunchOut(); };
    clearPunchButton.onClick = [this] { if (onClearPunch != nullptr) onClearPunch(); };

    ruler.onPunchMarkerMoved = [this] (bool isIn, juce::int64 samples)
    {
        if (onPunchMarkerMoved != nullptr)
            onPunchMarkerMoved (isIn, samples);
    };

    for (auto* button : { &setStartButton, &setEndButton, &setPunchInButton, &setPunchOutButton, &clearPunchButton })
    {
        button->setWantsKeyboardFocus (false);
        addAndMakeVisible (*button);   // on top of the ruler's header corner
    }

    zoomLabel.setJustificationType (juce::Justification::centred);
    zoomLabel.setFont (juce::FontOptions (11.0f));
    zoomLabel.setColour (juce::Label::textColourId, colours::mutedText);

    addAndMakeVisible (zoomLabel);
    updateZoomLabel();

    ruler.onMarkerMoved = [this] (bool isStart, juce::int64 samples)
    {
        if (onSongMarkerMoved != nullptr)
            onSongMarkerMoved (isStart, samples);
    };

    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    viewport.onWheel = [this] (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        return handleWheel (e, w, false);
    };
    addAndMakeVisible (viewport);

    hScroll.setAutoHide (false);
    hScroll.setSingleStepSize (view.pixelsPerSecond * 2.0);
    hScroll.addListener (this);
    addAndMakeVisible (hScroll);

    list.onSelected = [this] (int idx) { if (onTrackSelected != nullptr) onTrackSelected (idx); };
    list.onClipSelected = [this] (int track, int clip)
    {
        view.selectedTrack = clip >= 0 ? track : -1;
        view.selectedClip = clip;
        list.repaint();
    };
    list.onClipsChanged = [this] (int track, const std::vector<Clip>& before, const juce::String& name)
    {
        if (onClipsChanged != nullptr)
            onClipsChanged (track, before, name);
    };
    list.onStatusMessage = [this] (const juce::String& message)
    {
        if (onStatusMessage != nullptr)
            onStatusMessage (message);
    };
    list.onMainOutputChosen = [this] (int choice)
    {
        if (onMainOutputChosen != nullptr)
            onMainOutputChosen (choice);
    };
    list.onClipDroppedOnTrack = [this] (int from, int to, int clip, juce::int64 start, bool copy)
    {
        if (onClipDroppedOnTrack != nullptr)
            onClipDroppedOnTrack (from, to, clip, start, copy);
    };
    list.onTakesChanged = [this] (int track, const std::vector<Clip>& clipsBefore, const std::vector<Take>& takesBefore,
                                  const juce::String& name)
    {
        if (onTakesChanged != nullptr)
            onTakesChanged (track, clipsBefore, takesBefore, name);
    };

    ruler.onPosition = [this] (int x)
    {
        const double seconds = juce::jmax (0.0, (view.scrollPixels + (double) (x - TrackRow::headerWidth)) / view.pixelsPerSecond);

        // The playhead snaps to the selected grid (Snap switched off: free).
        const auto samples = snapToSamples ((juce::int64) std::llround (seconds * view.sampleRate), view.sampleRate,
                                            project.tempo, view.snap);

        if (onLocateRequested != nullptr)
            onLocateRequested ((double) samples / view.sampleRate);
    };
    list.rebuild();
}

TrackArea::~TrackArea()
{
    waveformCache.removeChangeListener (this);
}

void TrackArea::changeListenerCallback (juce::ChangeBroadcaster*)
{
    list.repaint();
}

void TrackArea::setSampleRate (double rate)
{
    if (rate > 0.0 && rate != view.sampleRate)
    {
        view.sampleRate = rate;
        list.repaint();
    }
}

void TrackArea::refreshClips()
{
    list.refreshRows();
}

void TrackArea::updateButtonStates()
{
    list.updateButtonStates();
}

void TrackArea::updateMeters()
{
    list.updateMeters();
}

void TrackArea::setMeterOptions (bool showMeters, bool showClipIndicators)
{
    view.showMeters = showMeters;
    view.showClipIndicators = showClipIndicators;
    list.applyMeterOptions();
}

void TrackArea::setMainOutputChannel (int firstChannel)
{
    view.mainOutputChannel = firstChannel;
    list.updateButtonStates();
}

void TrackArea::setZoom (double pixelsPerSecond, double anchorLaneX)
{
    const double newPps = viewmath::clampZoom (pixelsPerSecond);

    if (newPps == view.pixelsPerSecond)
        return;

    const double newScroll = viewmath::scrollAfterZoom (view.scrollPixels, anchorLaneX, view.pixelsPerSecond, newPps);

    view.pixelsPerSecond = newPps;
    hScroll.setSingleStepSize (newPps * 2.0);
    updateScrollBar();   // the width of the timeline in pixels has changed

    const double maxScroll = juce::jmax (0.0, getContentPixels() - (double) getLaneWidth());
    view.scrollPixels = std::floor (juce::jlimit (0.0, maxScroll, newScroll));

    updateScrollBar();
    updateZoomLabel();
    ruler.repaint();
    list.repaint();
    repaint();
}

void TrackArea::zoomBy (double factor, int anchorLaneX)
{
    double anchor = (double) anchorLaneX;

    if (anchorLaneX < 0)   // keep the playhead where it is, if it is on screen
    {
        const double playheadX = playheadSeconds * view.pixelsPerSecond - view.scrollPixels;
        anchor = (playheadX >= 0.0 && playheadX < (double) getLaneWidth()) ? playheadX : (double) getLaneWidth() * 0.5;
    }

    setZoom (view.pixelsPerSecond * factor, anchor);
}

void TrackArea::zoomToSeconds (double startSeconds, double endSeconds)
{
    setZoom (viewmath::fitZoom (startSeconds, endSeconds, (double) getLaneWidth()), 0.0);
    setScrollPixels (juce::jmax (0.0, startSeconds) * view.pixelsPerSecond);
}

double TrackArea::getZoomPercent() const noexcept
{
    return viewmath::zoomPercent (view.pixelsPerSecond);
}

void TrackArea::updateZoomLabel()
{
    zoomLabel.setText (juce::String (juce::roundToInt (getZoomPercent())) + "%", juce::dontSendNotification);
}

void TrackArea::repaintGrid()
{
    ruler.repaint();
    list.repaint();
    repaint();
}

void TrackArea::setSongMarkers (juce::int64 startSamples, juce::int64 endSamples)
{
    view.songStart = startSamples;
    view.songEnd = endSamples;
    repaint();
}

void TrackArea::setPunchMarkers (juce::int64 punchIn, juce::int64 punchOut, bool enabled)
{
    view.punchIn = punchIn;
    view.punchOut = punchOut;
    view.punchEnabled = enabled;
    repaint();
}

void TrackArea::setPlayback (const PlaybackEngine* playback)
{
    view.playback = playback;
}

void TrackArea::setSnap (SnapValue snap)
{
    view.snap = snap;
}

void TrackArea::setCapture (const CaptureEngine* capture)
{
    view.capture = capture;
}

void TrackArea::setWaveformPeaks (const juce::File& file, std::shared_ptr<const WaveformPeaks> peaks)
{
    waveformCache.setPeaks (file, std::move (peaks));
}

TrackArea::Selection TrackArea::getSelection() const noexcept
{
    return { view.selectedTrack, view.selectedClip };
}

void TrackArea::selectClip (int track, int clip)
{
    view.selectedTrack = clip >= 0 ? track : -1;
    view.selectedClip = clip;
    list.repaint();
}

void TrackArea::clearSelection()
{
    view.selectedTrack = view.selectedClip = -1;
    list.repaint();
}

void TrackArea::rebuild()
{
    view.selectedTrack = view.selectedClip = -1;
    list.rebuild();
    resized();
}

int TrackArea::getLaneWidth() const
{
    return juce::jmax (1, viewport.getMaximumVisibleWidth() - TrackRow::headerWidth);
}

void TrackArea::updateScrollBar()
{
    const double lane = (double) getLaneWidth();
    hScroll.setRangeLimits (0.0, juce::jmax (getContentPixels(), lane));
    hScroll.setCurrentRange (view.scrollPixels, lane, juce::dontSendNotification);
}

void TrackArea::setScrollPixels (double x)
{
    const double maxScroll = juce::jmax (0.0, getContentPixels() - (double) getLaneWidth());
    x = std::floor (juce::jlimit (0.0, maxScroll, x));

    if (x == view.scrollPixels)
        return;

    view.scrollPixels = x;
    updateScrollBar();
    ruler.repaint();
    list.repaint();
    repaint();
}

void TrackArea::setTimelineSeconds (double seconds)
{
    const double newSeconds = juce::jmax (minTimelineSeconds, seconds);

    if (std::abs (newSeconds - contentSeconds) * view.pixelsPerSecond < 1.0)
        return;

    contentSeconds = newSeconds;
    updateScrollBar();
}

void TrackArea::userScrolled()
{
    if (transportRunning)
        followSuspended = true;   // the user is looking elsewhere: stop following until the transport stops
}

void TrackArea::scrollBarMoved (juce::ScrollBar*, double newRangeStart)
{
    userScrolled();
    setScrollPixels (newRangeStart);
}

bool TrackArea::handleWheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& w, bool anyDirection)
{
    if (e.mods.isCommandDown())   // Ctrl (Cmd on macOS) + wheel: zoom around the mouse
    {
        const int laneX = juce::jlimit (0, getLaneWidth(), e.getEventRelativeTo (this).x - TrackRow::headerWidth);
        zoomBy (std::exp (juce::jlimit (-1.5, 1.5, (double) w.deltaY) * 0.6), laneX);
        return true;
    }

    const bool horizontal = anyDirection || w.deltaX != 0.0f || e.mods.isShiftDown();

    if (! horizontal)
        return false;

    float delta = w.deltaX != 0.0f ? w.deltaX : w.deltaY;
    if (w.isReversed)
        delta = -delta;

    userScrolled();
    setScrollPixels (view.scrollPixels - (double) delta * (double) wheelStepPixels);
    return true;
}

void TrackArea::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    handleWheel (e, w, true);   // over the ruler: any wheel movement scrolls the timeline
}

void TrackArea::setPlayheadSeconds (double seconds, bool running)
{
    transportRunning = running;

    if (! running)
        followSuspended = false;

    if (seconds == playheadSeconds)
        return;

    const bool movedForward = seconds > playheadSeconds;
    const double previousSeconds = playheadSeconds;
    playheadSeconds = seconds;

    const double x = seconds * view.pixelsPerSecond;
    const double left = view.scrollPixels;
    const double right = left + (double) getLaneWidth();
    const bool outside = x < left || x >= right;

    // Show the playhead again after a locate, and page forward while it runs
    // off the right edge, unless the user scrolled away on purpose.
    if (outside && ! (running && movedForward && followSuspended))
        setScrollPixels (x - juce::jmin (60.0, getLaneWidth() * 0.25));

    // Only the area around the old and new playhead needs repainting (a scroll has already
    // repainted everything). The take being recorded grows just behind the playhead, so a
    // little way back is repainted too.
    const int height = getHeight() - scrollBarHeight;
    const int oldX = TrackRow::headerWidth + view.xForSeconds (previousSeconds);
    const int newX = TrackRow::headerWidth + view.xForSeconds (seconds);

    if (std::abs (newX - oldX) < 100)
    {
        repaint (juce::jmin (oldX, newX) - 20, 0, std::abs (newX - oldX) + 28, height);
    }
    else
    {
        repaint (oldX - 2, 0, 6, height);
        repaint (newX - 20, 0, 28, height);
    }

    // The time flag on the ruler moves with the playhead and reaches to either side of it.
    repaint (oldX - flagRepaintPad, playheadFlagY, 2 * flagRepaintPad, playheadFlagHeight);
    repaint (newX - flagRepaintPad, playheadFlagY, 2 * flagRepaintPad, playheadFlagHeight);
}

void TrackArea::paint (juce::Graphics& g)
{
    g.fillAll (colours::stripPanel);
}

void TrackArea::resized()
{
    auto b = getLocalBounds();
    ruler.setBounds (b.removeFromTop (rulerHeight));

    auto corner = ruler.getBounds().withWidth (TrackRow::headerWidth);
    auto songRow = corner.removeFromTop (28).reduced (0, 4);
    songRow.removeFromLeft (56);   // the word SONG
    setStartButton.setBounds (songRow.removeFromLeft (70));
    songRow.removeFromLeft (4);
    setEndButton.setBounds (songRow.removeFromLeft (62));

    auto punchRow = corner.reduced (0, 4);
    punchRow.removeFromLeft (10 + 58);   // the word PUNCH
    punchRow.removeFromLeft (4);
    setPunchInButton.setBounds (punchRow.removeFromLeft (38));
    punchRow.removeFromLeft (4);
    setPunchOutButton.setBounds (punchRow.removeFromLeft (42));
    punchRow.removeFromLeft (4);
    clearPunchButton.setBounds (punchRow.removeFromLeft (42));

    auto bottom = b.removeFromBottom (scrollBarHeight);
    hScroll.setBounds (bottom.withTrimmedLeft (TrackRow::headerWidth).reduced (0, 4));

    auto zoomRow = bottom.removeFromLeft (TrackRow::headerWidth).reduced (10, 2);
    zoomLabel.setBounds (zoomRow);   // the zoom buttons are in the header toolbar
    viewport.setBounds (b);
    list.setSize (viewport.getMaximumVisibleWidth(), list.getTotalHeight());

    updateScrollBar();
    setScrollPixels (view.scrollPixels);   // re-clamp after a resize
}

void TrackArea::paintOverChildren (juce::Graphics& g)
{
    const int x = TrackRow::headerWidth + view.xForSeconds (playheadSeconds);
    const int right = TrackRow::headerWidth + getLaneWidth();

    // Time stamps on the flags and the playhead: "HH:mm.ss" zoomed out, "mm.ss" zoomed in.
    const bool compactTime = viewmath::useCompactTime (view.pixelsPerSecond);

    // Song markers: the lanes outside the song are dimmed, and each marker has a line and a flag on the ruler.
    if (view.sampleRate > 0.0)
    {
        const int laneLeft = TrackRow::headerWidth;
        const int lanesBottom = getHeight() - scrollBarHeight;

        auto xFor = [this] (juce::int64 samples) { return TrackRow::headerWidth + view.xForSeconds ((double) samples / view.sampleRate); };

        g.setColour (juce::Colours::black.withAlpha (0.28f));

        if (view.songEnd >= 0)
        {
            const int from = juce::jlimit (laneLeft, right, xFor (view.songEnd));
            g.fillRect (from, rulerHeight, right - from, lanesBottom - rulerHeight);
        }

        if (view.songStart > 0)
        {
            const int to = juce::jlimit (laneLeft, right, xFor (view.songStart));
            g.fillRect (laneLeft, rulerHeight, to - laneLeft, lanesBottom - rulerHeight);
        }

        auto drawMarker = [&] (juce::int64 samples, juce::Colour colour, const juce::String& label, bool flagOnLeft)
        {
            const int mx = xFor (samples);

            if (mx < laneLeft || mx >= right)
                return;

            const auto text = label + " " + viewmath::formatTimestamp ((double) samples / view.sampleRate, compactTime);
            const int flagWidth = flagWidthFor (text);
            const bool toTheLeft = flagOnLeft || mx + flagWidth > right;   // a flag that would run past the right edge turns round
            const int flagX = juce::jmax (laneLeft, toTheLeft ? mx + 2 - flagWidth : mx);

            g.setColour (colour);
            g.fillRect (mx, 0, 2, lanesBottom);
            g.fillRect (flagX, 2, flagWidth, 14);
            g.setColour (colours::background);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (text, flagX, 2, flagWidth, 14, juce::Justification::centred);
        };

        drawMarker (view.songStart, juce::Colour (0xff4caf7d), "START", false);

        if (view.songEnd >= 0)
            drawMarker (view.songEnd, colours::record, "END", true);

        // Punch marks: a dashed red line for each, a flag on the second row of the ruler, and the punch range tinted.
        if (view.punchIn >= 0 && view.punchOut > view.punchIn)
        {
            const int from = juce::jlimit (laneLeft, right, xFor (view.punchIn));
            const int to = juce::jlimit (laneLeft, right, xFor (view.punchOut));
            g.setColour (colours::record.withAlpha (view.punchEnabled ? 0.12f : 0.05f));
            g.fillRect (from, rulerHeight, to - from, lanesBottom - rulerHeight);
        }

        auto drawPunchMark = [&] (juce::int64 samples, const juce::String& label, bool flagOnLeft)
        {
            const int mx = xFor (samples);

            if (mx < laneLeft || mx >= right)
                return;

            constexpr int flagWidth = 34;
            const int flagX = juce::jmax (laneLeft, flagOnLeft ? mx + 2 - flagWidth : mx);
            const auto colour = colours::record.withAlpha (view.punchEnabled ? 1.0f : 0.5f);
            const float dashes[] = { 5.0f, 4.0f };

            g.setColour (colour);
            g.drawDashedLine (juce::Line<float> ((float) mx + 1.0f, 18.0f, (float) mx + 1.0f, (float) lanesBottom), dashes, 2, 2.0f);
            g.fillRect (flagX, 18, flagWidth, 14);
            g.setColour (colours::background);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (label, flagX, 18, flagWidth, 14, juce::Justification::centred);
        };

        if (view.punchIn >= 0)
            drawPunchMark (view.punchIn, "IN", false);

        if (view.punchOut >= 0)
            drawPunchMark (view.punchOut, "OUT", true);
    }

    if (x >= TrackRow::headerWidth && x < right)
    {
        g.setColour (colours::playhead);
        g.fillRect (x, 0, 2, getHeight() - scrollBarHeight);

        // The playhead time in the third row of the ruler, to the right of the playhead (to the left near the right edge).
        const auto text = viewmath::formatTimestamp (playheadSeconds, compactTime);
        const int flagWidth = flagWidthFor (text);
        const int flagX = juce::jmax (TrackRow::headerWidth, x + flagWidth > right ? x + 2 - flagWidth : x);

        g.fillRect (flagX, playheadFlagY, flagWidth, playheadFlagHeight);
        g.setColour (colours::background);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (text, flagX, playheadFlagY, flagWidth, playheadFlagHeight, juce::Justification::centred);
    }
}
} // namespace ts9
