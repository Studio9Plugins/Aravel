#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <functional>
#include <memory>
#include "project/Project.h"
#include "BinaryData.h"
#include "ui/LevelMeter.h"
#include "ui/TakesButton.h"
#include "ui/ToolbarButton.h"

namespace ts9
{
class WaveformCache;
class CaptureEngine;
class PlaybackEngine;
struct WaveformPeaks;

/** A clip was moved or trimmed on an (active) track: the clip list from before the edit and a name for the undo list. */
using ClipsChangedCallback = std::function<void (int track, const std::vector<Clip>& before, const juce::String& name)>;

/** The takes of a track changed (a take was deleted): the clip list and the take list from before the edit, and a name for the undo list. */
using TakesChangedCallback = std::function<void (int track, const std::vector<Clip>& clipsBefore,
                                                 const std::vector<Take>& takesBefore, const juce::String& name)>;

struct ViewSettings
{
    double pixelsPerSecond = 30.0;   // horizontal zoom
    double scrollPixels = 0.0;       // horizontal scroll: timeline pixels hidden to the left of the lanes
    double sampleRate = 48000.0;     // clips are stored in samples
    WaveformCache* waveforms = nullptr;
    const CaptureEngine* capture = nullptr;   // to draw the take being recorded, and the input meters
    const PlaybackEngine* playback = nullptr; // the output meters (after the channel strip)
    juce::int64 punchIn = -1, punchOut = -1;  // punch marks (samples, -1 = not set)
    bool punchEnabled = false;
    SnapValue snap = SnapValue::beat;   // used when dragging and trimming clips
    int mainOutputChannel = -1;         // USB output pair (first channel) that Main plays to, -1 = none
    juce::int64 songStart = 0;          // song markers (samples); songEnd < 0 = no end marker
    juce::int64 songEnd = -1;
    bool showMeters = true;             // input level meters in the track headers
    bool showClipIndicators = true;     // clip indicator at the end of each meter
    int selectedTrack = -1;             // the selected clip: active track index and clip index
    int selectedClip = -1;

    /** x position inside a lane (0 = left edge of the lane) for a time on the timeline. */
    int xForSeconds (double seconds) const noexcept
    {
        return (int) std::floor (seconds * pixelsPerSecond - scrollPixels);
    }
};

/** One track: a header on the left (name and track height button, level meter, REC/MUTE/SOLO, Takes) and a lane.

    In the lane, a clip can be selected by clicking it, moved by dragging its body
    and trimmed by dragging its left or right edge. On the selected clip, the square
    handles at the top corners set the fade-in and fade-out, and a right click opens
    a menu with fade presets. */
class TrackRow : public juce::Component
{
public:
    static constexpr int headerWidth = 212;
    static constexpr int baseHeight  = 64;
    static constexpr int takeLaneHeight = 44;
    static constexpr int takeIndent = 16;      // the Takes block starts this far in from the left edge of the header

    TrackRow (Project&, const ViewSettings&, int activeIndex);

    void setSelected (bool);
    int getRowHeight() const;

    /** Enables or disables Rec, Mute and Solo. While a track is being recorded all three are locked. Mute and Solo
        also need the track to have playback: Main only has it when it is sent to a USB pair, and the track whose
        pair Main has taken is switched off. Call when a recording starts or stops, or the Main output changes. */
    void updateButtonStates();

    /** Reads the input meter of this track (about 30 times a second). */
    void updateMeter();

    /** Shows or hides the meter after the view settings changed. */
    void applyMeterOptions();

    std::function<void (int)> onSelected;
    std::function<void()> onHeightChanged;
    std::function<void (int choice)> onMainOutputChosen;   // Main track: the USB Output drop-down (0 = none, n = n-th stereo pair)
    std::function<void (int track, int clip)> onClipSelected;   // clip == -1: no clip
    ClipsChangedCallback onClipsChanged;                          // a clip was moved, trimmed, comped ...
    TakesChangedCallback onTakesChanged;                          // a take was deleted

    /** While a clip is dragged: the index of the track row that contains this point (in this row's coordinates), or -1. */
    std::function<int (juce::Point<int>)> onTrackAtPoint;

    /** While a clip is dragged over another track: that track's index (or -1 when it is back over its own row), so it can be highlighted. */
    std::function<void (int track)> onDropTargetHover;

    /** A clip was dropped on another track: from, to, the clip's index on the first track, where it starts on the timeline,
        and whether to copy (Ctrl held: a copy makes a new take) instead of move. */
    std::function<void (int fromTrack, int toTrack, int clipIndex, juce::int64 newStart, bool copy)> onClipDroppedOnTrack;

    /** A short message for the info line (a lock stopped an edit, a take was renamed ...). */
    std::function<void (const juce::String&)> onStatusMessage;

    /** Outlines this row as the place a dragged clip would land. */
    void setDropTarget (bool isTarget);

    /** Updates the Takes button (count, enabled) after takes were added, removed or restored by undo. */
    void refreshTakes();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    enum class DragMode { none, move, trimStart, trimEnd, fadeIn, fadeOut };

    static constexpr int edgeGrabWidth = 6;    // pixels inside a clip's left/right edge that trim it
    static constexpr int minTrimmableWidth = 24;
    static constexpr int fadeHandleSize = 8;
    static constexpr int fadeHandleHitWidth = 7;     // pixels either side of a handle that grab it
    static constexpr int fadeHandleZoneHeight = 16;  // the handles live in the top strip of the clip

    void paintClips (juce::Graphics&, juce::Rectangle<int> lane);
    void drawClip (juce::Graphics&, const Clip&, const WaveformPeaks*, bool isSelected, bool isRecording,
                   juce::Rectangle<int> lane, juce::Rectangle<int> visible, const juce::String& labelText = {});
    int clipAt (int x);
    int edgeAt (int x, const Clip&) const;   // -1: start edge, +1: end edge, 0: neither
    int fadeHandleAt (int x, int y, const Clip&) const;   // -1: fade-in handle, +1: fade-out handle, 0: neither
    int samplesToPixels (juce::int64 samples) const noexcept;
    bool isClipSelected (int clipIndex) const noexcept   { return view.selectedTrack == index && view.selectedClip == clipIndex; }
    void showFadeMenu (int clipIndex);

    // Take lanes (under the track when the Takes button is on): swipe over a take to comp that range into the track.
    int mainLaneHeight() const;
    int takeLaneAt (int y) const;                       // index of the take lane at this y, or -1
    juce::int64 samplesAtX (int x) const;               // timeline position (samples) at an x in this row
    void paintTakeLanes (juce::Graphics&, juce::Rectangle<int> lanes, juce::Rectangle<int> header);
    void mouseDownInTakeLane (const juce::MouseEvent&);
    void compFromTake (int takeIndex, juce::int64 from, juce::int64 to);
    void useTake (int takeIndex);                       // the whole take into the comp lane
    void deleteTake (int takeIndex);
    void rebuildTakeButtons();
    TrackInfo& track() { return project.getTrack (index); }

    Project& project;
    const ViewSettings& view;
    int index;
    bool selected = false;

    bool dropTarget = false;              // a clip dragged from another track would land here
    int hoverTrack = -1;                  // the row the dragged clip is over (-1: its own)

    DragMode dragMode = DragMode::none;
    int dragClip = -1;                    // clip being dragged, or -1
    bool dragActive = false;              // the mouse moved far enough to count as a drag
    int swipeTake = -1;                   // the take lane being swiped, or -1
    bool swipeActive = false;
    juce::int64 swipeStart = 0, swipeEnd = 0;   // the swiped range (samples)
    Clip dragOriginal;                    // the clip as it was when the drag started
    std::vector<Clip> dragBefore;         // the whole clip list when the drag started (for undo)

    // Renaming a take: double-click its name in the Takes block, Enter saves, Escape cancels.
    void beginRenameTake (int lane);
    void finishRenameTake (bool commit);
    juce::TextEditor takeNameEditor;
    int renamingTake = -1;
    juce::int64 dragNewStart = 0;         // where a locked clip's copy would start (a locked clip itself never moves)

    juce::Label nameLabel;
    juce::Label outputLabel;        // Main track, expanded height only: "USB Output" and its drop-down (the same choice as in Settings)
    juce::ComboBox outputBox;
    juce::TextButton recButton { "R" }, muteButton { "M" }, soloButton { "S" };
    // Takes (picture + "N/16") and the track height button (TrackExpand when normal, TrackNormal when expanded).
    TakesButton takesButton { "Show / hide the takes", BinaryData::Takes_png, BinaryData::Takes_pngSize };
    ToolbarButton expandButton { "Expand the track height", BinaryData::TrackNormal_png, BinaryData::TrackNormal_pngSize,
                                 BinaryData::TrackExpand_png, BinaryData::TrackExpand_pngSize };
    std::vector<std::unique_ptr<ToolbarButton>> useTakeButtons, deleteTakeButtons;   // one pair per take lane (pictures)
    LevelMeter meter;
    float heldLevel[2] = { 0.0f, 0.0f };   // meter ballistics: instant attack, quick fall
};
} // namespace ts9
