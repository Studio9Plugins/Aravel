#include "ui/TrackRow.h"
#include <algorithm>
#include "project/ClipEdit.h"
#include "project/ClipFade.h"
#include "project/ViewMath.h"
#include "engine/CaptureEngine.h"
#include "engine/PlaybackEngine.h"
#include "ui/Colours.h"
#include "ui/WaveformCache.h"
#include <cstdlib>

namespace ts9
{
TrackRow::TrackRow (Project& p, const ViewSettings& v, int activeIndex)
    : project (p), view (v), index (activeIndex)
{
    nameLabel.setText (track().name, juce::dontSendNotification);
    nameLabel.setColour (juce::Label::textColourId, colours::text);
    nameLabel.setEditable (false, true);
    nameLabel.onTextChange = [this] { track().name = nameLabel.getText(); };
    addAndMakeVisible (nameLabel);
    nameLabel.addMouseListener (this, false);   // a click on the name selects the track too

    // The name editor of a take (shown over the take's name by a double click).
    takeNameEditor.setMultiLine (false);
    takeNameEditor.setReturnKeyStartsNewLine (false);
    takeNameEditor.setSelectAllWhenFocused (true);
    takeNameEditor.setFont (juce::Font (juce::FontOptions (11.0f)));
    takeNameEditor.setInputRestrictions (40);
    takeNameEditor.setColour (juce::TextEditor::backgroundColourId, colours::takeHeader.darker (0.5f));
    takeNameEditor.setColour (juce::TextEditor::textColourId, colours::text);
    takeNameEditor.setColour (juce::TextEditor::outlineColourId, colours::accent);
    takeNameEditor.setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
    takeNameEditor.onReturnKey = [this] { finishRenameTake (true); };
    takeNameEditor.onEscapeKey = [this] { finishRenameTake (false); };
    takeNameEditor.onFocusLost = [this] { finishRenameTake (true); };
    addChildComponent (takeNameEditor);

    auto setupToggle = [this] (juce::TextButton& b, juce::Colour onColour, bool& flag)
    {
        b.setClickingTogglesState (true);
        b.setToggleState (flag, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonOnColourId, onColour);
        b.onClick = [&b, &flag] { flag = b.getToggleState(); };
        addAndMakeVisible (b);
    };

    setupToggle (recButton,  colours::record, track().recordArmed);
    setupToggle (muteButton, colours::mute,   track().muted);
    setupToggle (soloButton, colours::solo,   track().soloed);

    meter.setNumChannels (track().numChannels);
    meter.onClipClicked = [this]
    {
        for (int c = 0; c < track().numChannels; ++c)
        {
            if (view.capture != nullptr)
                view.capture->clearMeterClip (track().firstUsbIn + c);

            if (view.playback != nullptr)
                view.playback->clearOutputClip (index, c);
        }
    };
    addAndMakeVisible (meter);
    meter.setVisible (view.showMeters);

    // Main track: the USB Output choice of Settings > Device & audio, shown while the track is expanded.
    if (track().isMain)
    {
        const auto& profile = project.profile();
        outputLabel.setText ("USB Output", juce::dontSendNotification);
        outputLabel.setFont (juce::FontOptions (12.0f));
        outputLabel.setColour (juce::Label::textColourId, colours::mutedText);
        outputLabel.setMinimumHorizontalScale (1.0f);

        for (int choice = 0; choice < profile.getNumMainOutputChoices(); ++choice)
            outputBox.addItem (profile.getMainOutputLabel (choice), choice + 1);

        outputBox.setSelectedId (profile.clampMainOutputChoice (project.mainOutput) + 1, juce::dontSendNotification);
        outputBox.setWantsKeyboardFocus (false);
        outputBox.onChange = [this]
        {
            if (onMainOutputChosen != nullptr)
                onMainOutputChosen (outputBox.getSelectedId() - 1);
        };
        addChildComponent (outputLabel);
        addChildComponent (outputBox);
    }

    takesButton.setClickingTogglesState (true);
    takesButton.setColour (juce::TextButton::buttonOnColourId, colours::accent.darker (0.4f));
    takesButton.onClick = [this]
    {
        track().takesExpanded = takesButton.getToggleState();
        rebuildTakeButtons();   // the Use / Delete buttons are shown exactly while the take lanes are

        if (onHeightChanged != nullptr)
            onHeightChanged();

        repaint();
    };
    takesButton.setWantsKeyboardFocus (false);
    addAndMakeVisible (takesButton);

    // The height button is a toggle: on = expanded (shows TrackNormal: click to go back), off = normal (TrackExpand).
    expandButton.setIconPadding (1.0f);
    expandButton.setWantsKeyboardFocus (false);
    expandButton.setToggleState (track().heightMultiplier == 2, juce::dontSendNotification);
    expandButton.setTooltip (track().heightMultiplier == 2 ? "Normal track height" : "Expand the track height");
    expandButton.onClick = [this]
    {
        track().heightMultiplier = expandButton.getToggleState() ? 2 : 1;
        expandButton.setTooltip (expandButton.getToggleState() ? "Normal track height" : "Expand the track height");
        if (onHeightChanged != nullptr)
            onHeightChanged();
    };
    addAndMakeVisible (expandButton);

    refreshTakes();
    updateButtonStates();
}

void TrackRow::updateButtonStates()
{
    const bool recordingThisTrack = view.capture != nullptr && view.capture->isChannelActive (track().firstUsbIn);

    // Does the track play back to the mixer? Main only when it has a USB pair; another track not when Main took its pair.
    const bool hasPlayback = track().isMain ? view.mainOutputChannel >= 0
                                            : ! mainPairUsesOutputs (view.mainOutputChannel, track().firstUsbOut, track().numChannels);

    const bool usable = track().available;   // the audio device has the track's USB channels

    recButton.setToggleState (track().recordArmed, juce::dontSendNotification);
    recButton.setEnabled (usable && ! recordingThisTrack);
    muteButton.setEnabled (usable && ! recordingThisTrack && hasPlayback);
    soloButton.setEnabled (usable && ! recordingThisTrack && hasPlayback);
    nameLabel.setAlpha (usable ? 1.0f : 0.5f);

    if (track().isMain)   // the choice may have been changed in Settings
        outputBox.setSelectedId (project.profile().clampMainOutputChoice (project.mainOutput) + 1, juce::dontSendNotification);

    repaint();
}

/** The meter follows the track's route: on Idle and Rec it shows the input level (what the mixer sends in: set the
    gain on the mixer), on Play the level after the channel strip (what goes back to the mixer: set the strip gain). */
void TrackRow::updateMeter()
{
    if (! view.showMeters)
        return;

    const int channels = track().numChannels;
    const bool showInput = view.playback == nullptr || view.playback->getRoute (index) != PlaybackEngine::Route::play;
    bool clipped = false;

    for (int c = 0; c < channels; ++c)
    {
        // Both are read every time, so the one that is not shown does not pile up a stale peak.
        const float input = view.capture != nullptr ? view.capture->pollMeter (track().firstUsbIn + c) : 0.0f;
        const float output = view.playback != nullptr ? view.playback->pollOutputMeter (index, c) : 0.0f;

        heldLevel[c] = juce::jmax (showInput ? input : output, heldLevel[c] * 0.85f);

        clipped = clipped || (showInput ? (view.capture != nullptr && view.capture->isMeterClipped (track().firstUsbIn + c))
                                    : (view.playback != nullptr && view.playback->isOutputClipped (index, c)));
    }

    meter.setLevels (heldLevel[0], channels > 1 ? heldLevel[1] : heldLevel[0], clipped, view.showClipIndicators);
}

void TrackRow::applyMeterOptions()
{
    meter.setVisible (view.showMeters);
    resized();
}

void TrackRow::setSelected (bool shouldBeSelected)
{
    selected = shouldBeSelected;
    repaint();
}

int TrackRow::getRowHeight() const
{
    const auto& t = project.getTrack (index);
    return baseHeight * t.heightMultiplier + (t.takesExpanded ? (int) t.takes.size() * takeLaneHeight : 0);
}

int TrackRow::mainLaneHeight() const
{
    return baseHeight * project.getTrack (index).heightMultiplier;
}

int TrackRow::takeLaneAt (int y) const
{
    const auto& t = project.getTrack (index);

    if (! t.takesExpanded || y < mainLaneHeight())
        return -1;

    const int lane = (y - mainLaneHeight()) / takeLaneHeight;
    return lane < (int) t.takes.size() ? lane : -1;
}

juce::int64 TrackRow::samplesAtX (int x) const
{
    const double seconds = (view.scrollPixels + (double) (x - headerWidth)) / view.pixelsPerSecond;
    return (juce::int64) std::llround (juce::jmax (0.0, seconds) * view.sampleRate);
}

void TrackRow::refreshTakes()
{
    finishRenameTake (false);   // the lanes may have changed

    auto& t = track();
    const int count = (int) t.takes.size();

    if (count == 0)
        t.takesExpanded = false;

    takesButton.setTakeCount (count);
    takesButton.setEnabled (count > 0);
    takesButton.setToggleState (t.takesExpanded, juce::dontSendNotification);
    rebuildTakeButtons();
    repaint();
}

/** One "Use Take" and one "Delete Take" picture button for every take lane. The actions run a moment later (not inside
    the button's own click), because deleting a take rebuilds these buttons. */
void TrackRow::rebuildTakeButtons()
{
    const size_t count = track().takes.size();

    if (useTakeButtons.size() != count)
    {
        useTakeButtons.clear();
        deleteTakeButtons.clear();

        for (size_t i = 0; i < count; ++i)
        {
            auto use = std::make_unique<ToolbarButton> ("Use take: put the whole take into the track",
                                                        BinaryData::TakeUse_png, BinaryData::TakeUse_pngSize);
            auto del = std::make_unique<ToolbarButton> ("Delete take", BinaryData::TakeDelete_png, BinaryData::TakeDelete_pngSize);
            use->setIconPadding (1.0f);
            del->setIconPadding (1.0f);
            use->setWantsKeyboardFocus (false);
            del->setWantsKeyboardFocus (false);

            use->onClick = [safe = juce::Component::SafePointer<TrackRow> (this), i]
            {
                juce::MessageManager::callAsync ([safe, i] { if (safe != nullptr) safe->useTake ((int) i); });
            };
            del->onClick = [safe = juce::Component::SafePointer<TrackRow> (this), i]
            {
                juce::MessageManager::callAsync ([safe, i] { if (safe != nullptr) safe->deleteTake ((int) i); });
            };

            addAndMakeVisible (*use);
            addAndMakeVisible (*del);
            useTakeButtons.push_back (std::move (use));
            deleteTakeButtons.push_back (std::move (del));
        }
    }

    const bool show = track().takesExpanded;

    for (size_t i = 0; i < useTakeButtons.size(); ++i)
    {
        useTakeButtons[i]->setVisible (show);
        deleteTakeButtons[i]->setVisible (show);
    }

    resized();
}

void TrackRow::paint (juce::Graphics& g)
{
    auto b = getLocalBounds();
    auto header = b.removeFromLeft (headerWidth);

    g.setColour (selected ? colours::headerSelected : colours::headerBg);
    g.fillRect (header);

    if (selected)   // an orange bar at the left edge of the selected track
    {
        g.setColour (colours::accent);
        g.fillRect (header.withWidth (4));
    }

    g.setColour (colours::border);
    g.drawVerticalLine (header.getRight() - 1, 0.0f, (float) getHeight());

    const bool alternate = (index % 2) == 1;   // every second track: a hint of yellow
    g.setColour (selected ? (alternate ? colours::laneAltSelected : colours::laneSelected)
                          : (alternate ? colours::laneAlt : colours::lane));
    g.fillRect (b);

    // Beat lines (only when zoomed in far enough to be useful), then bar lines. Zoomed out, only every 2nd, 4th ... bar.
    // Zoomed in further, 1/2 beat and then 1/4 beat lines are added (fainter than the beat lines).
    const double secondsPerBar = project.tempo.secondsPerBar();
    const double secondsPerBeat = project.tempo.secondsPerBeat();

    if (secondsPerBeat * view.pixelsPerSecond >= 28.0)
    {
        const int divisions = viewmath::beatDivisions (secondsPerBeat, view.pixelsPerSecond);
        const double secondsPerLine = secondsPerBeat / divisions;
        const int firstBeat = juce::jmax (0, (int) std::floor ((view.scrollPixels / view.pixelsPerSecond) / secondsPerBeat));

        for (int line = firstBeat * divisions;; ++line)
        {
            const int x = b.getX() + view.xForSeconds (line * secondsPerLine);
            if (x >= b.getRight())
                break;

            if (x < b.getX())
                continue;

            const bool onBeat = (line % divisions) == 0;
            const bool onHalfBeat = (line % (divisions / 2 > 0 ? divisions / 2 : 1)) == 0;   // 1/2 beat lines when divisions is 4

            g.setColour (colours::grid.withAlpha (onBeat ? 0.4f : (onHalfBeat ? 0.26f : 0.16f)));
            g.drawVerticalLine (x, (float) b.getY(), (float) b.getBottom());
        }
    }

    g.setColour (colours::grid);
    const int step = viewmath::barStep (secondsPerBar, view.pixelsPerSecond);
    int firstBar = juce::jmax (0, (int) std::floor ((view.scrollPixels / view.pixelsPerSecond) / secondsPerBar));
    firstBar -= firstBar % step;
    for (double s = firstBar * secondsPerBar;; s += step * secondsPerBar)
    {
        const int x = b.getX() + view.xForSeconds (s);
        if (x >= b.getRight())
            break;
        if (x >= b.getX())
            g.drawVerticalLine (x, (float) b.getY(), (float) b.getBottom());
    }

    auto mainLane = b.removeFromTop (mainLaneHeight());
    paintClips (g, mainLane);

    if (track().takesExpanded)
        paintTakeLanes (g, b, header.withTrimmedTop (mainLane.getHeight()));

    if (! track().available)
    {
        const int first = track().firstUsbIn + 1;
        const auto channels = track().numChannels == 2 ? juce::String (first) + "/" + juce::String (first + 1) : juce::String (first);

        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRect (getLocalBounds().withTrimmedLeft (headerWidth));
        g.setColour (colours::mutedText);
        g.setFont (13.0f);
        g.drawText ("Off: the audio device has no USB channel " + channels, getLocalBounds().withTrimmedLeft (headerWidth).reduced (12, 0),
                    juce::Justification::centredLeft);
    }

    g.setColour (colours::grid);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
}

void TrackRow::paintClips (juce::Graphics& g, juce::Rectangle<int> lane)
{
    const auto visible = g.getClipBounds().getIntersection (lane);

    if (visible.isEmpty() || view.sampleRate <= 0.0)
        return;

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (lane);

    const auto& clips = track().clips;

    for (size_t ci = 0; ci < clips.size(); ++ci)
    {
        const auto& clip = clips[ci];
        const bool isSelected = view.selectedTrack == index && view.selectedClip == (int) ci;
        const auto peaks = view.waveforms != nullptr ? view.waveforms->getPeaks (clip.file) : nullptr;

        drawClip (g, clip, peaks.get(), isSelected, false, lane, visible);
    }

    // The take being recorded right now on this track grows behind the playhead.
    if (view.capture != nullptr && view.capture->isChannelActive (track().firstUsbIn))
    {
        const auto startSample = view.capture->getStartSample();

        view.capture->readLivePeaks (track().firstUsbIn, [&] (const WaveformPeaks& peaks)
        {
            Clip live;
            live.timelineStart = startSample;
            live.length = peaks.numSamples;
            live.sourceLength = peaks.numSamples;

            drawClip (g, live, &peaks, false, true, lane, visible);
        });
    }
}

void TrackRow::paintTakeLanes (juce::Graphics& g, juce::Rectangle<int> lanes, juce::Rectangle<int> header)
{
    const auto& takes = track().takes;

    if (view.sampleRate <= 0.0)
        return;

    for (size_t i = 0; i < takes.size(); ++i)
    {
        const auto& take = takes[i];
        const int y = lanes.getY() + (int) i * takeLaneHeight;
        const juce::Rectangle<int> laneRect (lanes.getX(), y, lanes.getWidth(), takeLaneHeight);

        // The Takes block is lighter than the track, and indented: the left strip of the header stays dark.
        const auto headerRect = juce::Rectangle<int> (header.getX() + takeIndent, y, header.getWidth() - takeIndent - 1, takeLaneHeight);   // - 1: keeps the header's right border line
        g.setColour (colours::takeHeader);
        g.fillRect (headerRect);
        g.setColour (colours::border);
        g.drawVerticalLine (headerRect.getX(), (float) y, (float) headerRect.getBottom());
        g.drawHorizontalLine (headerRect.getBottom() - 1, (float) headerRect.getX(), (float) headerRect.getRight());

        g.setColour (colours::takeLane);
        g.fillRect (laneRect);
        g.setColour (colours::grid);
        g.drawHorizontalLine (laneRect.getBottom() - 1, (float) laneRect.getX(), (float) laneRect.getRight());

        g.setColour (colours::mutedText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (take.name, juce::Rectangle<int> (header.getX() + takeIndent + 10, y + 3, header.getWidth() - takeIndent - 20, 16),
                    juce::Justification::centredLeft);

        const auto visible = g.getClipBounds().getIntersection (laneRect);

        if (! visible.isEmpty())
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (laneRect);

            const auto peaks = view.waveforms != nullptr ? view.waveforms->getPeaks (take.clip.file) : nullptr;
            drawClip (g, take.clip, peaks.get(), false, false, laneRect, visible, take.name);

            // Where the comp lane uses this take (same file, same place in time): a bar along the top.
            g.setColour (colours::accent);

            for (const auto& c : track().clips)
            {
                if (c.file != take.clip.file
                    || c.timelineStart - c.sourceOffset != take.clip.timelineStart - take.clip.sourceOffset)
                    continue;

                const auto from = juce::jmax (c.timelineStart, take.clip.timelineStart);
                const auto to = juce::jmin (c.timelineEnd(), take.clip.timelineEnd());

                if (to <= from)
                    continue;

                const int x0 = laneRect.getX() + view.xForSeconds ((double) from / view.sampleRate);
                const int x1 = laneRect.getX() + view.xForSeconds ((double) to / view.sampleRate);
                g.fillRect (x0, laneRect.getY() + 1, juce::jmax (1, x1 - x0), 3);
            }

            // The range being swiped.
            if (swipeActive && swipeTake == (int) i)
            {
                const int x0 = laneRect.getX() + view.xForSeconds ((double) juce::jmin (swipeStart, swipeEnd) / view.sampleRate);
                const int x1 = laneRect.getX() + view.xForSeconds ((double) juce::jmax (swipeStart, swipeEnd) / view.sampleRate);

                g.setColour (colours::accent.withAlpha (0.25f));
                g.fillRect (x0, laneRect.getY(), juce::jmax (1, x1 - x0), laneRect.getHeight());
                g.setColour (colours::accent);
                g.drawVerticalLine (x0, (float) laneRect.getY(), (float) laneRect.getBottom());
                g.drawVerticalLine (x1, (float) laneRect.getY(), (float) laneRect.getBottom());
            }
        }
    }
}

/** Min and max of one bucket for one of the lane's channels. A mono file on a stereo track shows the same
    waveform twice (dual mono); a stereo file on a mono track shows the mix of its two channels. */
static void bucketMinMax (const WaveformPeaks& peaks, int bucket, int laneChannel, int laneChannels, float& lo, float& hi)
{
    if (peaks.numChannels == laneChannels || peaks.numChannels == 1)
    {
        const int c = peaks.numChannels == 1 ? 0 : laneChannel;
        lo = peaks.getMin (bucket, c);
        hi = peaks.getMax (bucket, c);
    }
    else
    {
        lo = 0.5f * (peaks.getMin (bucket, 0) + peaks.getMin (bucket, 1));
        hi = 0.5f * (peaks.getMax (bucket, 0) + peaks.getMax (bucket, 1));
    }
}

void TrackRow::drawClip (juce::Graphics& g, const Clip& clip, const WaveformPeaks* peaks,
                         bool isSelected, bool isRecording,
                         juce::Rectangle<int> lane, juce::Rectangle<int> visible, const juce::String& labelText)
{
    const int x0 = lane.getX() + view.xForSeconds ((double) clip.timelineStart / view.sampleRate);
    const int x1 = lane.getX() + view.xForSeconds ((double) clip.timelineEnd() / view.sampleRate);

    if (x1 < visible.getX() || x0 > visible.getRight())
        return;

    const juce::Rectangle<int> r (x0, lane.getY() + 3, juce::jmax (2, x1 - x0), lane.getHeight() - 7);

    g.setColour (isRecording ? colours::record.withAlpha (0.30f)
                             : (clip.locked ? (isSelected ? colours::clipLockedSelected : colours::clipLocked)
                                            : (isSelected ? colours::clipSelected : colours::clip)));
    g.fillRect (r);

    // Waveform: one min/max line per pixel column.
    if (peaks != nullptr && peaks->getNumPeaks() > 0)
    {
        const double samplesPerPixel = view.sampleRate / view.pixelsPerSecond;

        // A mono track draws one waveform; a stereo track draws the left channel above the right one.
        const int numCh = juce::jlimit (1, WaveformPeaks::maxChannels, track().numChannels);
        const float area = (float) (r.getHeight() - 6);
        const float half = area / (float) (2 * numCh);
        float mids[WaveformPeaks::maxChannels];

        for (int c = 0; c < numCh; ++c)
            mids[c] = (float) r.getY() + 3.0f + half * (float) (2 * c + 1);
        const int from = juce::jmax (r.getX() + 1, visible.getX());
        const int to = juce::jmin (r.getRight() - 1, visible.getRight());
        const int lastPeak = peaks->getNumPeaks() - 1;

        g.setColour (colours::waveform);

        for (int x = from; x < to; ++x)
        {
            const double a = (view.scrollPixels + (double) (x - lane.getX())) * samplesPerPixel;
            const double sa = juce::jmax ((double) clip.sourceOffset, a - (double) clip.timelineStart + (double) clip.sourceOffset);
            const double sb = juce::jmin ((double) (clip.sourceOffset + clip.length),
                                          a + samplesPerPixel - (double) clip.timelineStart + (double) clip.sourceOffset);

            if (sb <= sa)
                continue;

            const int p0 = (int) (sa / WaveformPeaks::samplesPerPeak);
            if (p0 > lastPeak)
                continue;   // not computed yet (the very end of a take that is still being recorded)

            const int p1 = juce::jmin (lastPeak, (int) ((sb - 1.0) / WaveformPeaks::samplesPerPeak));

            for (int c = 0; c < numCh; ++c)
            {
                float lo = 0.0f, hi = 0.0f;
                bucketMinMax (*peaks, p0, c, numCh, lo, hi);

                for (int p = p0 + 1; p <= p1; ++p)
                {
                    float l2 = 0.0f, h2 = 0.0f;
                    bucketMinMax (*peaks, p, c, numCh, l2, h2);
                    lo = juce::jmin (lo, l2);
                    hi = juce::jmax (hi, h2);
                }

                const float waveTop = mids[c] - hi * half;
                const float waveBottom = juce::jmax (waveTop + 1.0f, mids[c] - lo * half);
                g.drawVerticalLine (x, waveTop, waveBottom);
            }
        }
    }

    // Fades: the shaded triangle is the part of the clip that is turned down.
    const int fadeInPx = isRecording ? 0 : samplesToPixels (clip.fadeInSamples);
    const int fadeOutPx = isRecording ? 0 : samplesToPixels (clip.fadeOutSamples);
    const float top = (float) r.getY();
    const float bottom = (float) r.getBottom();

    if (fadeInPx > 0)
    {
        const float left = (float) r.getX();
        juce::Path p;
        p.startNewSubPath (left, bottom);
        p.lineTo (left, top);
        p.lineTo (left + (float) fadeInPx, top);
        p.closeSubPath();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillPath (p);
        g.setColour (colours::accent.withAlpha (0.8f));
        g.drawLine (left, bottom, left + (float) fadeInPx, top, 1.0f);
    }

    if (fadeOutPx > 0)
    {
        const float right = (float) r.getRight();
        juce::Path p;
        p.startNewSubPath (right, bottom);
        p.lineTo (right, top);
        p.lineTo (right - (float) fadeOutPx, top);
        p.closeSubPath();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillPath (p);
        g.setColour (colours::accent.withAlpha (0.8f));
        g.drawLine (right, bottom, right - (float) fadeOutPx, top, 1.0f);
    }

    g.setColour (isRecording ? colours::record
                             : (isSelected ? colours::clipBorderSelected : (clip.locked ? colours::clipBorderLocked : colours::clipBorder)));
    g.drawRect (r, isSelected ? 2 : 1);

    if (isSelected && ! isRecording && ! clip.locked && r.getWidth() >= minTrimmableWidth)   // a locked clip has no fade handles
    {
        g.setColour (colours::accent);
        g.fillRect ((float) (r.getX() + fadeInPx) - (float) fadeHandleSize * 0.5f, top + 1.0f,
                    (float) fadeHandleSize, (float) fadeHandleSize);
        g.fillRect ((float) (r.getRight() - fadeOutPx) - (float) fadeHandleSize * 0.5f, top + 1.0f,
                    (float) fadeHandleSize, (float) fadeHandleSize);
    }

    auto labelArea = r.getIntersection (lane).reduced (4, 1).removeFromTop (12);
    if (labelArea.getWidth() > 40)
    {
        g.setColour (colours::text.withAlpha (0.85f));
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (isRecording ? juce::String ("Recording")
                                : (labelText.isNotEmpty() ? labelText : clip.file.getParentDirectory().getFileName()),
                    labelArea, juce::Justification::centredLeft);
    }
}

void TrackRow::resized()
{
    auto h = getLocalBounds().removeFromLeft (headerWidth).reduced (10, 3);

    // Name (with the track height button at its right end), the level meter under it, then R / M / S and Takes.
    auto row1 = h.removeFromTop (20);
    expandButton.setBounds (row1.removeFromRight (20));
    row1.removeFromRight (4);
    nameLabel.setBounds (row1);

    h.removeFromTop (2);
    auto meterRow = h.removeFromTop (10);

    if (view.showMeters)
        meter.setBounds (meterRow);

    h.removeFromTop (4);
    auto row2 = h.removeFromTop (22);
    recButton.setBounds  (row2.removeFromLeft (26));  row2.removeFromLeft (4);
    muteButton.setBounds (row2.removeFromLeft (26));  row2.removeFromLeft (4);
    soloButton.setBounds (row2.removeFromLeft (26));  row2.removeFromLeft (8);
    takesButton.setBounds (row2);

    // Main track, expanded: the USB Output drop-down under R / M / S and Takes (above the take lanes)
    const bool showOutput = track().isMain && track().heightMultiplier == 2;
    outputLabel.setVisible (showOutput);
    outputBox.setVisible (showOutput);

    if (showOutput)
    {
        h.removeFromTop (6);
        auto row3 = h.removeFromTop (22);
        outputLabel.setBounds (row3.removeFromLeft (76));
        outputBox.setBounds (row3);
    }

    // Each take lane has its two buttons under the take's name.
    const int firstTakeY = mainLaneHeight();
    const bool takeLanesShown = track().takesExpanded;

    for (size_t i = 0; i < useTakeButtons.size(); ++i)
    {
        useTakeButtons[i]->setVisible (takeLanesShown);
        deleteTakeButtons[i]->setVisible (takeLanesShown);

        const int y = firstTakeY + (int) i * takeLaneHeight;
        useTakeButtons[i]->setBounds (takeIndent + 10, y + 21, 30, 20);
        deleteTakeButtons[i]->setBounds (takeIndent + 46, y + 21, 30, 20);
    }
}

/** Topmost clip (the last one in the list) under x, or -1. */
int TrackRow::clipAt (int x)
{
    if (x < headerWidth || view.sampleRate <= 0.0)
        return -1;

    const auto& clips = track().clips;

    for (int i = (int) clips.size() - 1; i >= 0; --i)
    {
        const int x0 = headerWidth + view.xForSeconds ((double) clips[(size_t) i].timelineStart / view.sampleRate);
        const int x1 = headerWidth + view.xForSeconds ((double) clips[(size_t) i].timelineEnd() / view.sampleRate);

        if (x >= x0 && x <= x1)
            return i;
    }

    return -1;
}

int TrackRow::edgeAt (int x, const Clip& clip) const
{
    const int x0 = headerWidth + view.xForSeconds ((double) clip.timelineStart / view.sampleRate);
    const int x1 = headerWidth + view.xForSeconds ((double) clip.timelineEnd() / view.sampleRate);

    if (x1 - x0 < minTrimmableWidth)   // too small to grab an edge safely: it can only be moved
        return 0;

    if (x - x0 <= edgeGrabWidth)
        return -1;

    if (x1 - x <= edgeGrabWidth)
        return 1;

    return 0;
}

int TrackRow::samplesToPixels (juce::int64 samples) const noexcept
{
    if (view.sampleRate <= 0.0)
        return 0;

    return (int) std::lround ((double) samples / view.sampleRate * view.pixelsPerSecond);
}

int TrackRow::fadeHandleAt (int x, int y, const Clip& clip) const
{
    const int x0 = headerWidth + view.xForSeconds ((double) clip.timelineStart / view.sampleRate);
    const int x1 = headerWidth + view.xForSeconds ((double) clip.timelineEnd() / view.sampleRate);

    if (x1 - x0 < minTrimmableWidth || y < 3 || y > 3 + fadeHandleZoneHeight)
        return 0;

    const int distIn = std::abs (x - (x0 + samplesToPixels (clip.fadeInSamples)));
    const int distOut = std::abs (x - (x1 - samplesToPixels (clip.fadeOutSamples)));

    if (distIn <= fadeHandleHitWidth && distIn <= distOut)
        return -1;

    if (distOut <= fadeHandleHitWidth)
        return 1;

    return 0;
}

void TrackRow::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
        return;

    if (e.y >= mainLaneHeight())   // over the take lanes
    {
        setMouseCursor (juce::MouseCursor::NormalCursor);
        return;
    }

    const int ci = clipAt (e.x);
    bool resizeCursor = false;

    if (ci >= 0)
    {
        const auto& clip = track().clips[(size_t) ci];
        resizeCursor = ! clip.locked && (edgeAt (e.x, clip) != 0 || (isClipSelected (ci) && fadeHandleAt (e.x, e.y, clip) != 0));
    }

    setMouseCursor (resizeCursor ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void TrackRow::mouseDownInTakeLane (const juce::MouseEvent& e)
{
    const int lane = takeLaneAt (e.y);

    if (lane < 0)
        return;

    if (e.mods.isPopupMenu())
        return;

    if (e.x < headerWidth)   // the take's header: a double click on its name edits the name
    {
        const int laneY = mainLaneHeight() + lane * takeLaneHeight;

        if (e.getNumberOfClicks() >= 2 && e.x >= takeIndent && e.y < laneY + 21)   // above the Use / Delete buttons
            beginRenameTake (lane);

        return;
    }

    const auto& takeClip = track().takes[(size_t) lane].clip;

    if (e.getNumberOfClicks() >= 2)   // double click: the whole take
    {
        compFromTake (lane, takeClip.timelineStart, takeClip.timelineEnd());
        return;
    }

    swipeTake = lane;
    swipeStart = swipeEnd = snapToSamples (samplesAtX (e.x), view.sampleRate, project.tempo, view.snap);
}

void TrackRow::compFromTake (int takeIndex, juce::int64 from, juce::int64 to)
{
    auto& t = track();

    if (! juce::isPositiveAndBelow (takeIndex, (int) t.takes.size()))
        return;

    // Locked clips are left alone: the take is comped over the rest of the range only.
    using Range = std::pair<juce::int64, juce::int64>;
    std::vector<Range> ranges { { from, to } };
    bool skippedLocked = false;

    for (const auto& c : t.clips)
    {
        if (! c.locked)
            continue;

        std::vector<Range> next;

        for (const auto& r : ranges)
        {
            if (c.timelineEnd() <= r.first || c.timelineStart >= r.second)
            {
                next.push_back (r);
                continue;
            }

            skippedLocked = true;

            if (c.timelineStart > r.first)
                next.push_back ({ r.first, c.timelineStart });

            if (c.timelineEnd() < r.second)
                next.push_back ({ c.timelineEnd(), r.second });
        }

        ranges = std::move (next);
    }

    const auto& take = t.takes[(size_t) takeIndex];
    const auto before = t.clips;
    auto comped = t.clips;
    bool anyComped = false;

    for (const auto& r : ranges)
    {
        Clip segment;

        if (! takeSegment (take.clip, r.first, r.second, segment))
            continue;

        comped = insertCompSegment (comped, segment, minCrossfadeSamples (view.sampleRate));
        anyComped = true;
    }

    t.clips = comped;

    if (t.clips != before && onClipsChanged != nullptr)
        onClipsChanged (index, before, "Comp from " + take.name);

    if (skippedLocked && onStatusMessage != nullptr)
        onStatusMessage (anyComped ? "Comped from " + take.name + ": the locked clip was left as it is"
                                   : "Nothing comped: the range is covered by locked clips");

    repaint();
}

void TrackRow::useTake (int takeIndex)
{
    auto& t = track();

    if (juce::isPositiveAndBelow (takeIndex, (int) t.takes.size()))
    {
        const auto& clip = t.takes[(size_t) takeIndex].clip;
        compFromTake (takeIndex, clip.timelineStart, clip.timelineEnd());
    }
}

void TrackRow::deleteTake (int takeIndex)
{
    auto& t = track();

    if (! juce::isPositiveAndBelow (takeIndex, (int) t.takes.size()))
        return;

    const auto takeFile = t.takes[(size_t) takeIndex].clip.file;

    for (const auto& c : t.clips)   // its clips go with it, so a locked one stops the delete
    {
        if (c.file == takeFile && c.locked)
        {
            if (onStatusMessage != nullptr)
                onStatusMessage ("Cannot delete " + t.takes[(size_t) takeIndex].name
                                 + ": its clip is locked (right-click the clip, then Unlock clip)");
            return;
        }
    }

    const auto clipsBefore = t.clips;
    const auto takesBefore = t.takes;
    const auto name = "Delete " + t.takes[(size_t) takeIndex].name;

    t.takes.erase (t.takes.begin() + takeIndex);

    // The clips of the track that play this take's audio go with it, so clips do not pile up on the track.
    t.clips.erase (std::remove_if (t.clips.begin(), t.clips.end(), [&takeFile] (const Clip& c) { return c.file == takeFile; }),
                   t.clips.end());

    if (onTakesChanged != nullptr)
        onTakesChanged (index, clipsBefore, takesBefore, name);
}

void TrackRow::showFadeMenu (int clipIndex)
{
    static const int lengthsMs[] = { 0, 10, 50, 100, 250, 500, 1000 };
    static constexpr int numLengths = (int) (sizeof (lengthsMs) / sizeof (lengthsMs[0]));

    auto label = [] (int ms) -> juce::String
    {
        if (ms == 0)
            return "None";

        return ms >= 1000 ? juce::String (ms / 1000) + " s" : juce::String (ms) + " ms";
    };

    const auto& clip = track().clips[(size_t) clipIndex];
    const bool locked = clip.locked;

    juce::PopupMenu fadeInMenu, fadeOutMenu, menu;

    for (int i = 0; i < numLengths; ++i)
    {
        const auto samples = (juce::int64) std::llround (lengthsMs[i] * 0.001 * view.sampleRate);
        fadeInMenu.addItem (100 + i, label (lengthsMs[i]), ! locked, clip.fadeInSamples == samples);
        fadeOutMenu.addItem (200 + i, label (lengthsMs[i]), ! locked, clip.fadeOutSamples == samples);
    }

    menu.addItem (400, locked ? "Unlock clip" : "Lock clip");
    menu.addSeparator();
    menu.addSubMenu ("Fade in", fadeInMenu, ! locked);
    menu.addSubMenu ("Fade out", fadeOutMenu, ! locked);
    menu.addSeparator();
    menu.addItem (300, "Clear fades", ! locked && (clip.fadeInSamples > 0 || clip.fadeOutSamples > 0));

    menu.showMenuAsync (juce::PopupMenu::Options(),
                        [safeThis = juce::Component::SafePointer<TrackRow> (this), clipIndex, sampleRate = view.sampleRate] (int result)
    {
        if (safeThis == nullptr || result == 0)
            return;

        auto& clips = safeThis->track().clips;

        if (! juce::isPositiveAndBelow (clipIndex, (int) clips.size()))
            return;

        const auto before = clips;
        auto& target = clips[(size_t) clipIndex];

        const bool wasLocked = target.locked;

        if (result == 400)
            target.locked = ! target.locked;
        else if (wasLocked)
            return;   // a locked clip's fades cannot change
        else if (result >= 100 && result < 100 + numLengths)
            target = withFadeIn (target, (juce::int64) std::llround (lengthsMs[result - 100] * 0.001 * sampleRate));
        else if (result >= 200 && result < 200 + numLengths)
            target = withFadeOut (target, (juce::int64) std::llround (lengthsMs[result - 200] * 0.001 * sampleRate));
        else if (result == 300)
            target.fadeInSamples = target.fadeOutSamples = 0;

        if (clips != before && safeThis->onClipsChanged != nullptr)
            safeThis->onClipsChanged (safeThis->index, before, result == 400 ? (wasLocked ? "Unlock clip" : "Lock clip") : "Set fade");

        safeThis->repaint();
    });
}

void TrackRow::mouseDown (const juce::MouseEvent& e)
{
    if (onSelected != nullptr)
        onSelected (index);

    if (e.eventComponent != this)   // the name label forwards its clicks here too
        return;

    dragActive = false;
    dragMode = DragMode::none;
    swipeTake = -1;
    swipeActive = false;

    if (e.y >= mainLaneHeight())    // in a take lane (or its header)
    {
        dragClip = -1;
        mouseDownInTakeLane (e);
        return;
    }

    dragClip = clipAt (e.x);

    if (dragClip >= 0 && e.mods.isPopupMenu())   // right click: select the clip and offer the fade presets
    {
        if (onClipSelected != nullptr)
            onClipSelected (index, dragClip);

        const int clipToEdit = dragClip;
        dragClip = -1;
        showFadeMenu (clipToEdit);
        return;
    }

    if (dragClip >= 0)
    {
        dragBefore = track().clips;
        dragOriginal = track().clips[(size_t) dragClip];

        // The fade handles only work on the selected clip, so a click near a corner of another clip just selects it.
        const int handle = isClipSelected (dragClip) && ! dragOriginal.locked ? fadeHandleAt (e.x, e.y, dragOriginal) : 0;

        if (handle != 0)
        {
            dragMode = handle < 0 ? DragMode::fadeIn : DragMode::fadeOut;
        }
        else
        {
            const int edge = edgeAt (e.x, dragOriginal);
            dragMode = edge < 0 ? DragMode::trimStart : (edge > 0 ? DragMode::trimEnd : DragMode::move);
        }

        // A locked clip is never trimmed, faded or moved. It can still be dragged onto another track, as a copy (Ctrl).
        if (dragOriginal.locked)
        {
            dragMode = DragMode::move;
            dragNewStart = dragOriginal.timelineStart;
        }
    }

    if (onClipSelected != nullptr)
        onClipSelected (index, dragClip);
}

void TrackRow::mouseDrag (const juce::MouseEvent& e)
{
    if (swipeTake >= 0 && e.eventComponent == this)
    {
        swipeEnd = snapToSamples (samplesAtX (e.x), view.sampleRate, project.tempo, view.snap);
        swipeActive = swipeActive || e.getDistanceFromDragStart() >= 4;
        repaint();
        return;
    }

    if (dragClip < 0 || e.eventComponent != this)
        return;

    if (! dragActive)
    {
        if (e.getDistanceFromDragStart() < 4)   // ignore small jitters while clicking
            return;

        dragActive = true;
    }

    const double deltaSeconds = (double) e.getDistanceFromDragStartX() / view.pixelsPerSecond;
    const auto deltaSamples = (juce::int64) std::llround (deltaSeconds * view.sampleRate);
    auto& clip = track().clips[(size_t) dragClip];

    switch (dragMode)
    {
        case DragMode::move:
        {
            const auto start = movedClipStart (dragOriginal.timelineStart, deltaSeconds, view.sampleRate,
                                               project.tempo, view.snap);

            if (dragOriginal.locked)
                dragNewStart = start;   // the clip stays: only a copy could land there
            else
                clip.timelineStart = start;

            // Dragged up or down onto another track: it is highlighted, and dropping the clip there moves it
            // (Ctrl: copies it).
            const int over = onTrackAtPoint != nullptr ? onTrackAtPoint (e.getPosition()) : -1;
            const int target = over >= 0 && over != index ? over : -1;

            if (target != hoverTrack)
            {
                hoverTrack = target;

                if (onDropTargetHover != nullptr)
                    onDropTargetHover (hoverTrack);
            }

            setMouseCursor (hoverTrack >= 0 && e.mods.isCtrlDown() ? juce::MouseCursor::CopyingCursor
                                                                     : juce::MouseCursor::NormalCursor);
            break;
        }

        case DragMode::trimStart:
            clip = trimClipStart (dragOriginal, snapToSamples (dragOriginal.timelineStart + deltaSamples,
                                                               view.sampleRate, project.tempo, view.snap));
            break;

        case DragMode::trimEnd:
            clip = trimClipEnd (dragOriginal, snapToSamples (dragOriginal.timelineEnd() + deltaSamples,
                                                             view.sampleRate, project.tempo, view.snap));
            break;

        case DragMode::fadeIn:
            clip = withFadeIn (dragOriginal, dragOriginal.fadeInSamples + deltaSamples);
            break;

        case DragMode::fadeOut:
            clip = withFadeOut (dragOriginal, dragOriginal.fadeOutSamples - deltaSamples);
            break;

        case DragMode::none:
            break;
    }

    repaint();
}

void TrackRow::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
        return;

    if (swipeTake >= 0)   // the swipe is over: comp the range from that take
    {
        const int takeIndex = swipeTake;
        const bool swiped = swipeActive;
        const auto from = juce::jmin (swipeStart, swipeEnd), to = juce::jmax (swipeStart, swipeEnd);

        swipeTake = -1;
        swipeActive = false;

        if (swiped)
            compFromTake (takeIndex, from, to);

        repaint();
        return;
    }

    if (dragActive && dragMode == DragMode::move && hoverTrack >= 0 && onClipDroppedOnTrack != nullptr)
    {
        // Dropped on another track. This row gets its clips back as they were; what happens next (move or copy,
        // the mono / stereo question, undo) is decided by the song.
        const int from = index, to = hoverTrack, clipIndex = dragClip;
        const auto newStart = dragOriginal.locked ? dragNewStart : track().clips[(size_t) clipIndex].timelineStart;
        const bool copy = e.mods.isCtrlDown();

        track().clips = dragBefore;
        hoverTrack = -1;
        dragActive = false;
        dragClip = -1;
        dragMode = DragMode::none;
        setMouseCursor (juce::MouseCursor::NormalCursor);

        if (onDropTargetHover != nullptr)
            onDropTargetHover (-1);

        repaint();
        onClipDroppedOnTrack (from, to, clipIndex, newStart, copy);   // last: it may refresh the rows
        return;
    }

    if (hoverTrack >= 0)
    {
        hoverTrack = -1;

        if (onDropTargetHover != nullptr)
            onDropTargetHover (-1);
    }

    if (dragActive && onClipsChanged != nullptr)
    {
        const char* name = dragMode == DragMode::move ? "Move clip"
                         : (dragMode == DragMode::fadeIn || dragMode == DragMode::fadeOut) ? "Change fade"
                         : "Trim clip";
        onClipsChanged (index, dragBefore, name);
    }

    dragActive = false;
    dragClip = -1;
    dragMode = DragMode::none;
}

void TrackRow::setDropTarget (bool isTarget)
{
    if (dropTarget == isTarget)
        return;

    dropTarget = isTarget;
    repaint();
}

void TrackRow::paintOverChildren (juce::Graphics& g)
{
    if (! dropTarget)
        return;

    g.setColour (colours::accent.withAlpha (0.12f));
    g.fillRect (getLocalBounds().withTrimmedLeft (headerWidth));
    g.setColour (colours::accent);
    g.drawRect (getLocalBounds(), 2);
}

void TrackRow::beginRenameTake (int lane)
{
    if (! juce::isPositiveAndBelow (lane, (int) track().takes.size()))
        return;

    finishRenameTake (false);
    renamingTake = lane;

    const int y = mainLaneHeight() + lane * takeLaneHeight;
    takeNameEditor.setBounds (takeIndent + 8, y + 1, headerWidth - takeIndent - 16, 20);
    takeNameEditor.setText (track().takes[(size_t) lane].name, false);
    takeNameEditor.setVisible (true);
    takeNameEditor.toFront (true);
    takeNameEditor.grabKeyboardFocus();
    takeNameEditor.selectAll();
}

void TrackRow::finishRenameTake (bool commit)
{
    if (renamingTake < 0)
        return;

    const int lane = renamingTake;
    renamingTake = -1;                                  // first: hiding the editor makes it lose the focus
    const auto text = takeNameEditor.getText().trim();
    takeNameEditor.setVisible (false);

    if (commit && text.isNotEmpty() && juce::isPositiveAndBelow (lane, (int) track().takes.size())
        && track().takes[(size_t) lane].name != text)
    {
        track().takes[(size_t) lane].name = text;

        if (onStatusMessage != nullptr)
            onStatusMessage ("Take renamed to \"" + text + "\"");
    }

    repaint();
}
} // namespace ts9
