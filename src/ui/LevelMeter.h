#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <functional>
#include "ui/Colours.h"

namespace ts9
{
/** A small level meter for a track header: one bar for a mono track, two thin bars (left over right) for a stereo
    track, and a clip indicator at the right end that stays lit until it is clicked. */
class LevelMeter : public juce::Component
{
public:
    std::function<void()> onClipClicked;

    void setNumChannels (int channels)   { numChannels = juce::jlimit (1, 2, channels); }

    /** Linear levels 0..1 (right is ignored for a mono track). */
    void setLevels (float newLeft, float newRight, bool newClipped, bool newShowClip)
    {
        const float l = toFraction (newLeft), r = toFraction (newRight);

        if (std::abs (l - left) < 0.004f && std::abs (r - right) < 0.004f && newClipped == clipped && newShowClip == showClip)
            return;

        left = l;
        right = r;
        clipped = newClipped;
        showClip = newShowClip;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        auto indicator = showClip ? b.removeFromRight (8.0f) : juce::Rectangle<float>();

        if (showClip)
            b.removeFromRight (2.0f);

        const float gap = 1.0f;
        const float barHeight = (b.getHeight() - gap * (float) (numChannels - 1)) / (float) numChannels;

        for (int c = 0; c < numChannels; ++c)
        {
            const auto bar = juce::Rectangle<float> (b.getX(), b.getY() + (float) c * (barHeight + gap), b.getWidth(), barHeight);
            const float level = c == 0 ? left : right;

            g.setColour (colours::grid);
            g.fillRect (bar);

            drawZone (g, bar, 0.0f, juce::jmin (level, greenTop), juce::Colour (0xff4caf7d));
            drawZone (g, bar, greenTop, juce::jmin (level, yellowTop), colours::solo);
            drawZone (g, bar, yellowTop, level, colours::record);
        }

        if (showClip)
        {
            g.setColour (clipped ? colours::record : colours::grid);
            g.fillRect (indicator);
        }
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        if (onClipClicked != nullptr)
            onClipClicked();
    }

private:
    static constexpr float greenTop = 0.7f;    // -18 dBFS on a -60..0 dB scale
    static constexpr float yellowTop = 0.9f;   // -6 dBFS

    static float toFraction (float level)
    {
        const float db = level > 1.0e-6f ? 20.0f * std::log10 (level) : -120.0f;
        return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    }

    static void drawZone (juce::Graphics& g, juce::Rectangle<float> bar, float from, float to, juce::Colour colour)
    {
        if (to <= from)
            return;

        g.setColour (colour);
        g.fillRect (bar.getX() + bar.getWidth() * from, bar.getY(), bar.getWidth() * (to - from), bar.getHeight());
    }

    int numChannels = 1;
    float left = 0.0f, right = 0.0f;
    bool clipped = false, showClip = true;
};
} // namespace ts9
