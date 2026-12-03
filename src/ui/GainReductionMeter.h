#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/Colours.h"

namespace ts9
{
/** A horizontal gain reduction meter: 0 dB at the right edge, the full range (for example -60 dB) at the left edge, the
    bar grows from right to left as the gain goes down. The value in dB is written to the right of the bar. */
class GainReductionMeter : public juce::Component
{
public:
    explicit GainReductionMeter (float rangeDbToShow) : rangeDb (rangeDbToShow) {}

    /** reductionDb is 0 or negative. The bar follows a deeper reduction at once and comes back with a short fall. */
    void setReduction (float reductionDb)
    {
        reductionDb = juce::jlimit (-rangeDb * 2.0f, 0.0f, reductionDb);

        if (reductionDb < shown)
            shown = reductionDb;
        else
            shown += (reductionDb - shown) * 0.35f;

        if (std::abs (reductionDb - shown) < 0.05f)
            shown = reductionDb;

        const float rounded = std::round (shown * 10.0f) / 10.0f;
        const float barFraction = juce::jlimit (0.0f, 1.0f, -shown / rangeDb);

        if (rounded != paintedValue || std::abs (barFraction - paintedFraction) > 0.002f)
        {
            paintedValue = rounded;
            paintedFraction = barFraction;
            repaint();
        }
    }

    float getShownReduction() const noexcept   { return shown; }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds();
        auto textArea = area.removeFromRight (valueWidth);
        auto bar = area.withSizeKeepingCentre (area.getWidth() - 4, 10).toFloat();

        g.setColour (colours::grid);
        g.fillRoundedRectangle (bar, 2.0f);

        const float fill = bar.getWidth() * paintedFraction;

        if (fill > 0.5f)
        {
            g.setColour (colours::accent);
            g.fillRoundedRectangle (bar.withLeft (bar.getRight() - fill), 2.0f);
        }

        g.setColour (colours::border);
        g.drawRoundedRectangle (bar, 2.0f, 1.0f);

        const bool none = paintedValue > -0.05f;
        g.setColour (none ? colours::mutedText : colours::text);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (none ? juce::String ("0.0 dB") : juce::String (paintedValue, 1) + " dB",
                    textArea, juce::Justification::centredRight);
    }

private:
    static constexpr int valueWidth = 64;

    float rangeDb;
    float shown = 0.0f;
    float paintedValue = 0.0f;
    float paintedFraction = 0.0f;
};
} // namespace ts9
