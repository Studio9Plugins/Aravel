#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "project/Clip.h"
#include "project/Project.h"

namespace ts9
{
/** Undo/redo for clip edits. Every edit stores the clip list of one track before and
    after the change, so undoing is just putting the old list back. The audio files
    are never touched.

    Edits recorded between beginGroup() and endGroup() (for example the clips made
    by one recorded take on several tracks) are undone and redone together. */
class EditHistory
{
public:
    /** Call after the edit has been applied to the project. Clears the redo list.
        An edit that changed nothing is ignored. */
    void record (int track, std::vector<Clip> before, std::vector<Clip> after, const juce::String& name);

    /** The same, for an edit that also changes the track's takes (recording a take, deleting one). */
    void record (int track, std::vector<Clip> before, std::vector<Clip> after,
                 std::vector<Take> takesBefore, std::vector<Take> takesAfter, const juce::String& name);

    void beginGroup();
    void endGroup();

    bool canUndo() const noexcept   { return position > 0; }
    bool canRedo() const noexcept   { return position < steps.size(); }
    juce::String getUndoName() const;
    juce::String getRedoName() const;

    /** Reverts the latest edit (all of its steps if it was grouped).
        Returns the tracks that changed; empty when there is nothing to undo. */
    std::vector<int> undo (Project&);
    std::vector<int> redo (Project&);

    void clear();

private:
    struct Step
    {
        int track = 0;
        std::vector<Clip> before, after;
        std::vector<Take> takesBefore, takesAfter;
        bool withTakes = false;      // the step also restores the takes
        juce::String name;
        int group = 0;
    };

    void push (int track, std::vector<Clip> before, std::vector<Clip> after,
               std::vector<Take> takesBefore, std::vector<Take> takesAfter, bool withTakes, const juce::String& name);

    static constexpr size_t maxSteps = 500;

    std::vector<Step> steps;
    size_t position = 0;        // steps before this index are applied, the rest can be redone
    int nextGroup = 0;
    int currentGroup = 0;
    bool grouping = false;
};
} // namespace ts9
