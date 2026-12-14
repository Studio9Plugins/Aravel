#pragma once
#include <juce_core/juce_core.h>

namespace ts9
{
/** The product name and where the app keeps its files. The product was called TapeStudio9 until 0.0.19 and
    Aravel-12 from 0.0.20 to 0.0.24; since 0.0.25 it is Aravel (by Studio9).

    Documents/Aravel/
        Song/<Name>/<Name>.aravel    one folder per song (see projectfile)
        Presets/<Name>.preset       channel strip presets (JSON text, see project/StripPreset.h)
        Templates/<Name>.template   song templates: channel strip settings and names of all tracks (project/SongTemplate.h)
        Export/<Name>.wav           the suggested folder of File > Export Main Mix (the user may pick any other) */
namespace apppaths
{
inline constexpr const char* productName = "Aravel";

/** The extension of a channel strip preset file (the content is JSON). */
inline constexpr const char* presetFileExtension = ".preset";

/** The extension of a song template file (the content is JSON). */
inline constexpr const char* templateFileExtension = ".template";

/** Earlier names, newest first. Only their settings are carried over (see migrateLegacyData). */
inline constexpr const char* legacyProductNames[] = { "Aravel-12", "TapeStudio9" };

/** <user application data>/Aravel */
juce::File getSettingsFolder();

/** <user application data>/Aravel/settings.xml */
juce::File getSettingsFile();

/** <Documents>/Aravel/Song : one folder per song; where new songs are suggested. */
juce::File getSongsFolder();

/** <Documents>/Aravel/Presets : the channel strip presets, one <Name>.preset file each (the folder is created when the
    first preset is saved). */
juce::File getPresetsFolder();

/** <Documents>/Aravel/Templates : the song templates, one <Name>.template file each (the folder is created when the
    first template is saved). */
juce::File getTemplatesFolder();

/** <Documents>/Aravel/Export : where File > Export Main Mix suggests to save (the folder is created by the export). */
juce::File getExportFolder();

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
