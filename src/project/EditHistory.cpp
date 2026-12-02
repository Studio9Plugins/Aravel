#include "project/EditHistory.h"
#include <cstddef>

namespace ts9
{
void EditHistory::record (int track, std::vector<Clip> before, std::vector<Clip> after, const juce::String& name)
{
    push (track, std::move (before), std::move (after), {}, {}, false, name);
}

void EditHistory::record (int track, std::vector<Clip> before, std::vector<Clip> after,
                          std::vector<Take> takesBefore, std::vector<Take> takesAfter, const juce::String& name)
{
    push (track, std::move (before), std::move (after), std::move (takesBefore), std::move (takesAfter), true, name);
}

void EditHistory::push (int track, std::vector<Clip> before, std::vector<Clip> after,
                        std::vector<Take> takesBefore, std::vector<Take> takesAfter, bool withTakes, const juce::String& name)
{
    if (before == after && (! withTakes || takesBefore == takesAfter))
        return;

    steps.erase (steps.begin() + (std::ptrdiff_t) position, steps.end());   // a new edit ends the redo list

    Step s;
    s.track = track;
    s.before = std::move (before);
    s.after = std::move (after);
    s.takesBefore = std::move (takesBefore);
    s.takesAfter = std::move (takesAfter);
    s.withTakes = withTakes;
    s.name = name;
    s.group = grouping ? currentGroup : ++nextGroup;
    steps.push_back (std::move (s));

    if (steps.size() > maxSteps)
        steps.erase (steps.begin(), steps.begin() + (std::ptrdiff_t) (steps.size() - maxSteps));

    position = steps.size();
}

void EditHistory::beginGroup()
{
    grouping = true;
    currentGroup = ++nextGroup;
}

void EditHistory::endGroup()
{
    grouping = false;
}

juce::String EditHistory::getUndoName() const
{
    return canUndo() ? steps[position - 1].name : juce::String();
}

juce::String EditHistory::getRedoName() const
{
    return canRedo() ? steps[position].name : juce::String();
}

std::vector<int> EditHistory::undo (Project& project)
{
    std::vector<int> changed;

    if (! canUndo())
        return changed;

    const int group = steps[position - 1].group;

    while (position > 0 && steps[position - 1].group == group)
    {
        --position;
        project.getTrack (steps[position].track).clips = steps[position].before;

        if (steps[position].withTakes)
            project.getTrack (steps[position].track).takes = steps[position].takesBefore;

        changed.push_back (steps[position].track);
    }

    return changed;
}

std::vector<int> EditHistory::redo (Project& project)
{
    std::vector<int> changed;

    if (! canRedo())
        return changed;

    const int group = steps[position].group;

    while (position < steps.size() && steps[position].group == group)
    {
        project.getTrack (steps[position].track).clips = steps[position].after;

        if (steps[position].withTakes)
            project.getTrack (steps[position].track).takes = steps[position].takesAfter;

        changed.push_back (steps[position].track);
        ++position;
    }

    return changed;
}

void EditHistory::clear()
{
    steps.clear();
    position = 0;
}
} // namespace ts9
