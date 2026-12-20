#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>
#include "project/Project.h"
#include "ui/TrackRow.h"
#include "ui/WaveformCache.h"

namespace ts9
{
/** Ruler, a vertically scrolling list of track rows, a horizontal scroll bar and the playhead.

    The track headers stay fixed on the left; the ruler and the lanes scroll
    horizontally together. Scroll with the bar at the bottom, the mouse wheel
    over the ruler, a horizontal wheel/trackpad swipe, or Shift + wheel.

    While the transport runs the view follows the playhead (it pages forward when
    the playhead reaches the right edge). Scrolling by hand while the transport
    runs switches following off until the transport stops. */
class TrackArea : public juce::Component,
                  private juce::ScrollBar::Listener,
                  private juce::ChangeListener
{
public:
    explicit TrackArea (Project&);
    ~TrackArea() override;

    std::function<void (int)> onTrackSelected;

    /** The user clicked or dragged on the ruler: move the playhead to this time. */
    std::function<void (double seconds)> onLocateRequested;

    /** A clip on this (active) track was moved or trimmed. */
    ClipsChangedCallback onClipsChanged;

    /** A take was deleted. */
    TakesChangedCallback onTakesChanged;

    /** A clip was dragged onto another track: from, to, clip index, new start (samples), copy (Ctrl) or move. */
    std::function<void (int, int, int, juce::int64, bool)> onClipDroppedOnTrack;

    /** A message for the info line (a lock stopped an edit, a take was renamed ...). */
    std::function<void (const juce::String&)> onStatusMessage;

    /** The USB Output drop-down of the Main track was changed: 0 = none, n = the n-th stereo pair of the model. */
    std::function<void (int choice)> onMainOutputChosen;

    /** Call after the device profile (and so the track count) changes. */
    void rebuild();

    /** `running` is true while the transport is playing or recording. */
    void setPlayheadSeconds (double seconds, bool running);

    /** The clips are stored in samples; the lanes need the device sample rate to place them. */
    void setSampleRate (double rate);

    /** Grid used when dragging and trimming clips. */
    void setSnap (SnapValue);

    /** Horizontal zoom. `anchorLaneX` is the x (from the left edge of the lanes) that stays where it is; -1 keeps the
        playhead where it is on the screen (or the middle of the lanes when the playhead is off screen). */
    void zoomBy (double factor, int anchorLaneX = -1);
    void zoomToSeconds (double startSeconds, double endSeconds);   // fits that time into the lanes
    double getZoomPercent() const noexcept;

    /** Redraws the ruler and the bar lines (after a tempo or time signature change). */
    void repaintGrid();

    /** Lets the lanes draw the take that is being recorded. */
    void setCapture (const CaptureEngine*);

    /** Hands over waveform peaks that are already known, so the file is not read again. */
    void setWaveformPeaks (const juce::File&, std::shared_ptr<const WaveformPeaks>);

    /** The selected clip: active track index and clip index, or -1 when nothing is selected. */
    struct Selection { int track = -1; int clip = -1; };
    Selection getSelection() const noexcept;
    void selectClip (int track, int clip);
    void clearSelection();

    /** Call after clips were added, removed or changed. */
    void refreshClips();

    /** Call when a recording starts or stops: the tracks being recorded lock their Rec, Mute and Solo buttons. */
    void updateButtonStates();

    /** Reads the input meters of all tracks (call from a timer). */
    void updateMeters();

    /** Level meters and clip indicators in the track headers. */
    void setMeterOptions (bool showMeters, bool showClipIndicators);

    /** Song markers (samples). `endSamples` < 0 means there is no end marker. */
    void setSongMarkers (juce::int64 startSamples, juce::int64 endSamples);

    /** A marker was dragged on the ruler (or right-clicked to be cleared: start 0, end -1). */
    std::function<void (bool isStart, juce::int64 samples)> onSongMarkerMoved;

    /** Punch in/out marks (samples, -1 = not set), and whether punch recording is on. */
    void setPunchMarkers (juce::int64 punchIn, juce::int64 punchOut, bool enabled);

    /** A punch mark was dragged on the ruler (or right-clicked to be cleared: -1). */
    std::function<void (bool isIn, juce::int64 samples)> onPunchMarkerMoved;

    /** The "IN" / "OUT" buttons put the mark at the playhead, "CLR" clears both marks. (Punch recording is switched
        on and off by the Punch button of the header toolbar and by Options > Punch.) */
    std::function<void()> onSetPunchIn, onSetPunchOut, onClearPunch;

    /** The engine whose output meters the track headers show. */
    void setPlayback (const PlaybackEngine*);

    /** The "Set Start" / "Set End" buttons above the track headers: put the marker at the playhead. */
    std::function<void()> onSetSongStart, onSetSongEnd;

    /** The USB output pair (first channel, zero-based) that Main plays to, or -1 for none. */
    void setMainOutputChannel (int firstChannel);

    /** Length of the scrollable timeline (at least a few minutes is always kept). */
    void setTimelineSeconds (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    class Ruler : public juce::Component
    {
    public:
        Ruler (Project& p, const ViewSettings& v) : project (p), view (v) {}

        /** x position (ruler coordinates) while the mouse is pressed or dragged over the bars. */
        std::function<void (int)> onPosition;

        /** A song marker was dragged (isStart, samples), or cleared with a right click (start 0, end -1). */
        std::function<void (bool, juce::int64)> onMarkerMoved;

        /** A punch mark was dragged (isIn, samples), or cleared with a right click (-1). */
        std::function<void (bool, juce::int64)> onPunchMarkerMoved;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
    private:
        int markerAt (int x, int y) const;          // 1 = song start, 2 = song end, 3 = punch in, 4 = punch out, 0 = none
        juce::int64 samplesAtX (int x) const;

        Project& project;
        const ViewSettings& view;
        bool pressing = false;
        int dragMarker = 0;
    };

    class List : public juce::Component
    {
    public:
        List (Project& p, const ViewSettings& v) : project (p), view (v) {}

        std::function<void (int)> onSelected;
        std::function<void (int, int)> onClipSelected;
        ClipsChangedCallback onClipsChanged;
        TakesChangedCallback onTakesChanged;
        std::function<void (int, int, int, juce::int64, bool)> onClipDroppedOnTrack;
        std::function<void (const juce::String&)> onStatusMessage;
        std::function<void (int)> onMainOutputChosen;

        void rebuild();
        void refreshRows();
        void updateButtonStates();
        void updateMeters();
        void applyMeterOptions();
        void select (int index);
        int getTotalHeight() const;
        void updateSize();
        void resized() override;

    private:
        Project& project;
        const ViewSettings& view;
        std::vector<std::unique_ptr<TrackRow>> rows;
        int selectedIndex = -1;
    };

    /** Viewport that lets Shift + wheel and horizontal wheel scroll the timeline. */
    class TrackViewport : public juce::Viewport
    {
    public:
        std::function<bool (const juce::MouseEvent&, const juce::MouseWheelDetails&)> onWheel;

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (onWheel != nullptr && onWheel (e, w))
                return;

            juce::Viewport::mouseWheelMove (e, w);
        }
    };

    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;   // a waveform finished loading
    bool handleWheel (const juce::MouseEvent&, const juce::MouseWheelDetails&, bool anyDirection);
    void setScrollPixels (double x);
    void updateScrollBar();
    void userScrolled();
    int getLaneWidth() const;
    double getContentPixels() const noexcept   { return contentSeconds * view.pixelsPerSecond; }

    static constexpr int rulerHeight = 56;   // two rows of markers (song, punch) above the bar numbers
    static constexpr int scrollBarHeight = 22;   // the scroll bar, and the zoom percentage at its left
    static constexpr double minTimelineSeconds = 300.0;
    static constexpr float wheelStepPixels = 60.0f;

    Project& project;
    ViewSettings view;
    WaveformCache waveformCache;
    Ruler ruler;
    List list;
    TrackViewport viewport;
    void setZoom (double pixelsPerSecond, double anchorLaneX);
    void updateZoomLabel();

    juce::ScrollBar hScroll { false };
    juce::Label zoomLabel;
    juce::TextButton setStartButton { "Set Start" }, setEndButton { "Set End" };
    juce::TextButton setPunchInButton { "IN" }, setPunchOutButton { "OUT" },
                      clearPunchButton { "CLR" };

    double playheadSeconds = 0.0;
    double contentSeconds = minTimelineSeconds;
    bool transportRunning = false;
    bool followSuspended = false;
};
} // namespace ts9
