#include "project/Project.h"

namespace ts9
{
Project::Project (Model projectModel) : model (projectModel)
{
    const auto& p = profile();
    tracks.resize ((size_t) p.numTracks);

    for (int i = 0; i < p.numTracks; ++i)
    {
        const auto& layout = p.getTrack (i);
        auto& t = tracks[(size_t) i];

        t.index = i;
        t.name = p.getDefaultTrackName (i);
        t.numChannels = layout.numChannels;
        t.firstUsbIn = layout.firstUsbIn;
        t.firstUsbOut = layout.firstUsbOut;
        t.isMain = layout.isMain;
        t.monitored = layout.isMain;   // the monitor output plays the mixer's mix until something else is chosen
    }
}

bool Project::applyDeviceChannels (int activeInputs, int activeOutputs)
{
    bool changed = false;

    for (int i = 0; i < (int) tracks.size(); ++i)
    {
        auto& t = tracks[(size_t) i];
        const bool ok = profile().isTrackAvailable (i, activeInputs, activeOutputs);

        if (t.available != ok)
        {
            t.available = ok;
            changed = true;
        }

        if (! ok)
            t.recordArmed = false;
    }

    return changed;
}

int Project::getNumUnavailableTracks() const noexcept
{
    int count = 0;

    for (const auto& t : tracks)
        if (! t.available)
            ++count;

    return count;
}

TrackInfo& Project::getTrack (int index)
{
    jassert (juce::isPositiveAndBelow (index, (int) tracks.size()));
    return tracks[(size_t) juce::jlimit (0, (int) tracks.size() - 1, index)];
}

const TrackInfo& Project::getTrack (int index) const
{
    jassert (juce::isPositiveAndBelow (index, (int) tracks.size()));
    return tracks[(size_t) juce::jlimit (0, (int) tracks.size() - 1, index)];
}
} // namespace ts9
