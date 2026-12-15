#include "engine/DeviceProfile.h"

namespace ts9
{
static const TrackLayout layout12[] =
{
    { "1",    "track-01",    1, 0,  0,  false },
    { "2",    "track-02",    1, 1,  1,  false },
    { "3",    "track-03",    1, 2,  2,  false },
    { "4",    "track-04",    1, 3,  3,  false },
    { "5",    "track-05",    1, 4,  4,  false },
    { "6",    "track-06",    1, 5,  5,  false },
    { "7/8",  "track-07-08", 2, 6,  6,  false },
    { "9/10", "track-09-10", 2, 8,  8,  false },
    { "Main", "main-11-12",  2, 10, -1, true  },
};

static const TrackLayout layout16[] =
{
    { "1",     "track-01",    1, 0,  0,  false },
    { "2",     "track-02",    1, 1,  1,  false },
    { "3",     "track-03",    1, 2,  2,  false },
    { "4",     "track-04",    1, 3,  3,  false },
    { "5",     "track-05",    1, 4,  4,  false },
    { "6",     "track-06",    1, 5,  5,  false },
    { "7",     "track-07",    1, 6,  6,  false },
    { "8",     "track-08",    1, 7,  7,  false },
    { "9/10",  "track-09-10", 2, 8,  8,  false },
    { "11/12", "track-11-12", 2, 10, 10, false },
    { "13/14", "track-13-14", 2, 12, 12, false },
    { "Main",  "main-15-16",  2, 14, -1, true  },
};

static const TrackLayout layout24[] =
{
    { "1",     "track-01",    1, 0,  0,  false },
    { "2",     "track-02",    1, 1,  1,  false },
    { "3",     "track-03",    1, 2,  2,  false },
    { "4",     "track-04",    1, 3,  3,  false },
    { "5",     "track-05",    1, 4,  4,  false },
    { "6",     "track-06",    1, 5,  5,  false },
    { "7",     "track-07",    1, 6,  6,  false },
    { "8",     "track-08",    1, 7,  7,  false },
    { "9",     "track-09",    1, 8,  8,  false },
    { "10",    "track-10",    1, 9,  9,  false },
    { "11",    "track-11",    1, 10, 10, false },
    { "12",    "track-12",    1, 11, 11, false },
    { "13/14", "track-13-14", 2, 12, 12, false },
    { "15/16", "track-15-16", 2, 14, 14, false },
    { "17/18", "track-17-18", 2, 16, 16, false },
    { "19/20", "track-19-20", 2, 18, 18, false },
    { "21/22", "track-21-22", 2, 20, 20, false },
    { "Main",  "main-23-24",  2, 22, -1, true  },
};

static const DeviceProfile profile12 { Model::model12, "Model 12", "model12", 12, 10, 9,  layout12 };
static const DeviceProfile profile16 { Model::model16, "Model 16", "model16", 16, 14, 12, layout16 };
static const DeviceProfile profile24 { Model::model24, "Model 24", "model24", 24, 22, 18, layout24 };

const DeviceProfile& DeviceProfile::get (Model m)
{
    switch (m)
    {
        case Model::model16: return profile16;
        case Model::model24: return profile24;
        case Model::model12: break;
    }

    return profile12;
}

bool DeviceProfile::fromKey (const juce::String& key, Model& result)
{
    for (auto m : { Model::model12, Model::model16, Model::model24 })
    {
        if (key == get (m).key)
        {
            result = m;
            return true;
        }
    }

    return false;
}

const TrackLayout& DeviceProfile::getTrack (int index) const
{
    jassert (juce::isPositiveAndBelow (index, numTracks));
    return layout[juce::jlimit (0, numTracks - 1, index)];
}

juce::String DeviceProfile::getDefaultTrackName (int index) const
{
    const auto& t = getTrack (index);
    return t.isMain ? juce::String ("Main") : "Track " + juce::String (t.label);
}

int DeviceProfile::getNumMainOutputChoices() const
{
    return 1 + usbOutputs / 2;          // none, then every stereo pair of the USB outputs
}

int DeviceProfile::clampMainOutputChoice (int choice) const
{
    return juce::jlimit (0, getNumMainOutputChoices() - 1, choice);
}

int DeviceProfile::getMainOutputChannel (int choice) const
{
    if (choice <= 0 || choice >= getNumMainOutputChoices())
        return -1;

    return 2 * (choice - 1);
}

juce::String DeviceProfile::getMainOutputLabel (int choice) const
{
    const int first = getMainOutputChannel (choice);

    if (first < 0)
        return "None";

    return "USB " + juce::String (first + 1) + "/" + juce::String (first + 2);
}

juce::String DeviceProfile::getMonitorLabel (int choice) const
{
    const int first = getMonitorChannel (choice);

    if (first < 0)
        return "Off";

    return "Out " + juce::String (first + 1) + "/" + juce::String (first + 2);
}

bool DeviceProfile::isMixerName (const juce::String& deviceName)
{
    for (const char* part : { "model 12", "model 16", "model 24", "model mixer", "tascam" })
        if (deviceName.containsIgnoreCase (part))
            return true;

    return false;
}

bool DeviceProfile::isTrackAvailable (int index, int activeInputs, int activeOutputs) const
{
    const auto& t = getTrack (index);

    if (t.firstUsbIn + t.numChannels > activeInputs)
        return false;

    return t.firstUsbOut < 0 || t.firstUsbOut + t.numChannels <= activeOutputs;
}

juce::String DeviceProfile::getMainLabel() const
{
    const int first = layout[numTracks - 1].firstUsbIn;
    return juce::String (first + 1) + "/" + juce::String (first + 2);
}
} // namespace ts9
