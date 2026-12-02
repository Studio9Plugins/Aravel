#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <functional>
#include "project/Tempo.h"

namespace ts9
{
/** The BPM and time signature editor: a small panel that opens from the footer (double-click the tempo).
    Every change is applied at once through `onChange`. */
class TempoEditor : public juce::Component
{
public:
    TempoEditor (const Tempo& current, std::function<void (double bpm, int numerator, int denominator)> onChangeToUse)
        : bpm (current.bpm), onChange (std::move (onChangeToUse))
    {
        bpmLabel.setText ("BPM", juce::dontSendNotification);
        signatureLabel.setText ("Time signature", juce::dontSendNotification);
        slash.setText ("/", juce::dontSendNotification);
        slash.setJustificationType (juce::Justification::centred);

        bpmEditor.setInputRestrictions (6, "0123456789.");
        bpmEditor.setJustification (juce::Justification::centredRight);
        bpmEditor.setText (formatBpm (bpm), juce::dontSendNotification);
        bpmEditor.onReturnKey = [this] { commitBpm(); };
        bpmEditor.onFocusLost = [this] { commitBpm(); };

        for (int n = 1; n <= 16; ++n)
            numeratorBox.addItem (juce::String (n), n);

        static const int denominators[] = { 2, 4, 8, 16 };
        for (int d : denominators)
            denominatorBox.addItem (juce::String (d), d);

        numeratorBox.setSelectedId (current.signature.numerator, juce::dontSendNotification);
        denominatorBox.setSelectedId (current.signature.denominator, juce::dontSendNotification);
        numeratorBox.onChange = [this] { apply(); };
        denominatorBox.onChange = [this] { apply(); };

        for (auto* c : { (juce::Component*) &bpmLabel, (juce::Component*) &signatureLabel, (juce::Component*) &slash,
                         (juce::Component*) &bpmEditor, (juce::Component*) &numeratorBox, (juce::Component*) &denominatorBox })
            addAndMakeVisible (c);

        setSize (270, 96);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (14, 12);

        auto row = b.removeFromTop (28);
        bpmLabel.setBounds (row.removeFromLeft (110));
        bpmEditor.setBounds (row.removeFromLeft (80));

        b.removeFromTop (10);
        row = b.removeFromTop (28);
        signatureLabel.setBounds (row.removeFromLeft (110));
        numeratorBox.setBounds (row.removeFromLeft (56));
        slash.setBounds (row.removeFromLeft (16));
        denominatorBox.setBounds (row.removeFromLeft (56));
    }

    /** Shows another tempo (it was changed elsewhere), without calling `onChange`. */
    void setCurrent (const Tempo& t)
    {
        bpm = t.bpm;
        bpmEditor.setText (formatBpm (bpm), juce::dontSendNotification);
        numeratorBox.setSelectedId (t.signature.numerator, juce::dontSendNotification);
        denominatorBox.setSelectedId (t.signature.denominator, juce::dontSendNotification);
    }

    /** "120", or "120.5" when it is not a whole number. */
    static juce::String formatBpm (double bpm)
    {
        return std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String ((int) std::lround (bpm)) : juce::String (bpm, 1);
    }

private:
    void commitBpm()
    {
        const double typed = bpmEditor.getText().getDoubleValue();

        if (Tempo::isValidBpm (typed))
            bpm = typed;

        bpmEditor.setText (formatBpm (bpm), juce::dontSendNotification);   // a value out of range goes back to the last good one
        apply();
    }

    void apply()
    {
        const int numerator = numeratorBox.getSelectedId(), denominator = denominatorBox.getSelectedId();

        if (onChange != nullptr && Tempo::isValidSignature (numerator, denominator))
            onChange (bpm, numerator, denominator);
    }

    double bpm;
    std::function<void (double, int, int)> onChange;

    juce::Label bpmLabel, signatureLabel, slash;
    juce::TextEditor bpmEditor;
    juce::ComboBox numeratorBox, denominatorBox;
};
} // namespace ts9
