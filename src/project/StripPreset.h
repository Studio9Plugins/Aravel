#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "dsp/StripSettings.h"

namespace ts9
{
/** Channel strip user presets: the settings of one strip saved as a file in Documents/Aravel/Presets/.

    A preset is a JSON text file with the extension .preset. The name of the preset is the name of the file.

        {
          "format": "aravel-strip-preset",
          "formatVersion": 1,
          "strip": { "enabled": [...], "clipGainDb": 0.0, "tapeDriveDb": 6.0, ... }
        }

    The "strip" object uses the same keys as the "strip" object of a song file, except that "bypassAll" (the Channel
    Strip on/off switch) is NOT part of a preset: loading a preset never changes it.

    Loading is strict. A file that is not valid JSON, is not an Aravel strip preset, comes from a newer file format,
    or has a missing, mistyped or out-of-range value is refused as a whole (with the reason in words for the user), so
    a damaged or foreign file can never put a strip in a half-loaded state. Values that the file does not know
    (extra keys) are ignored. */
namespace strippreset
{
constexpr int formatVersion = 1;
inline constexpr const char* formatName = "aravel-strip-preset";
constexpr int maxNameLength = 64;   // see namedfiles::maxNameLength
constexpr juce::int64 maxFileBytes = 1024 * 1024;   // a real preset is about 1 KB; a bigger file is not one

enum class Problem
{
    none,
    missing,        // the file does not exist (any more)
    damaged,        // empty, not valid JSON, or a value is missing, of the wrong type or out of range
    notAPreset,     // valid JSON, but not an Aravel strip preset (wrong or missing format marker, no strip settings)
    newerVersion    // written by a newer version of Aravel
};

struct LoadResult
{
    bool ok = false;
    Problem problem = Problem::none;
    juce::String error;                // when !ok: what is wrong, in words for the user
    ChannelStripSettings strip;        // when ok; bypassAll is always false (not stored in presets)
};

/** The "strip" object of a preset (and of a song template): every setting except bypassAll. */
juce::var stripToVar (const ChannelStripSettings&);

/** Reads such an object strictly: every value must be there, of the right type and in range (extra keys are
    ignored). `out` is only changed when it works (bypassAll is then false). Otherwise `problem` says which value is
    wrong, in words ("the value \"compRatio\" is missing"). */
bool stripFromVar (const juce::var& strip, ChannelStripSettings& out, juce::String& problem);

/** The text of a preset file for these settings (bypassAll is left out). */
juce::String toJsonString (const ChannelStripSettings&);

/** Reads the text of a preset file. Nothing is returned for a file that is not entirely valid (see above). */
LoadResult fromJsonString (const juce::String& text);

/** Reads a preset file. */
LoadResult load (const juce::File& file);

/** Writes a preset file (the folder is created when it is missing). An existing file is replaced; the new text is
    written to a temporary file first, so a failure cannot leave a half-written preset. */
bool save (const ChannelStripSettings&, const juce::File& file, juce::String& error);

/** What the user typed as a preset name, made usable as a file name: trimmed, illegal characters removed, a typed
    ".preset" removed, at most maxNameLength characters. Empty when nothing usable is left (also for names that
    Windows reserves, like "CON"). */
juce::String cleanName (const juce::String& typed);

/** <folder>/<name>.preset */
juce::File getPresetFile (const juce::File& folder, const juce::String& name);

/** The .preset files in the folder (hidden files left out), sorted by name. Empty when the folder does not exist. */
std::vector<juce::File> listPresets (const juce::File& folder);

/** The name that the user sees for a preset file: the file name without the extension. */
juce::String getDisplayName (const juce::File& file);
} // namespace strippreset
} // namespace ts9
