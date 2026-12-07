#pragma once
#include <juce_core/juce_core.h>

namespace ts9
{
/** The product name and where the app keeps its files. The product was called TapeStudio9 until 0.0.19 and
    Aravel-12 from 0.0.20 to 0.0.24; since 0.0.25 it is Aravel (by Studio9).

    Documents/Aravel/
        Song/<Name>/<Name>.aravel    one folder per song (see projectfile)
        Preset/<Name>.json          planned: presets
        Template/<Name>.json        planned: templates                                                           */
namespace apppaths
{
inline constexpr const char* productName = "Aravel";

/** Earlier names, newest first. Only their settings are carried over (see migrateLegacyData). */
inline constexpr const char* legacyProductNames[] = { "Aravel-12", "TapeStudio9" };

/** <user application data>/Aravel */
juce::File getSettingsFolder();

/** <user application data>/Aravel/settings.xml */
juce::File getSettingsFile();

/** <Documents>/Aravel/Song : one folder per song; where new songs are suggested. */
juce::File getSongsFolder();

/** <Documents>/Aravel/Preset : planned (nothing is stored there yet): <Name>.json files. */
juce::File getPresetsFolder();

/** <Documents>/Aravel/Template : planned (nothing is stored there yet): <Name>.json files. */
juce::File getTemplatesFolder();

/** <Documents>/Aravel/Song/Untitled : the song the app starts with when there is no earlier one. Saving it under
    another name moves it, so no unnamed folders are left behind. */
juce::File getScratchProjectFolder();

struct MigrationResult
{
    bool settingsCopied = false;   // settings.xml was copied from the settings folder of an earlier name
};

/** One-time carry-over of the app settings (audio device, latency, pre-roll ...) from the settings folder of an
    earlier product name (the newest one that has a settings.xml), in the given application data folder. It copies
    only when <appData>/Aravel/settings.xml does not exist yet, never overwrites, and leaves the old folder alone,
    so it is safe to call at every start. Songs are NOT moved: they were test projects. */
MigrationResult migrateLegacyData (const juce::File& appDataRoot);

/** The same, in the real user application data folder. */
MigrationResult migrateLegacyData();
} // namespace apppaths
} // namespace ts9
