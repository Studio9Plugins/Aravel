#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "dsp/StripSettings.h"
#include "engine/DeviceProfile.h"
#include "project/Project.h"

namespace ts9
{
/** Song templates: the channel strip settings and the names of ALL tracks of a song, saved as one file in
    Documents/Aravel/Templates/<Name>.template. Loading a template into a song sets the names and the strips of its
    tracks; clips, takes, tempo, markers and the arm / mute / solo state are not touched.

    A template is for one mixer model (the tracks differ per model): it can only be loaded into a song of the same
    model. Like a strip preset, a template does not store the Channel Strip on/off switch (bypassAll): loading keeps
    each track's switch as it is.

        {
          "format": "aravel-song-template",
          "formatVersion": 1,
          "model": "model12",
          "tracks": [ { "name": "Vocal", "strip": { ... } }, ... ]      one entry per track, Main last
        }

    The "strip" objects are those of strip presets (project/StripPreset.h). Loading is strict, like presets: a damaged
    or foreign file, a newer format, or a value that is missing, mistyped or out of range refuses the whole file. */
namespace songtemplate
{
constexpr int formatVersion = 1;
inline constexpr const char* formatName = "aravel-song-template";
constexpr int maxTrackNameLength = 200;
constexpr juce::int64 maxFileBytes = 1024 * 1024;

enum class Problem
{
    none,
    missing,        // the file does not exist (any more)
    damaged,        // empty, not valid JSON, or a value is missing, of the wrong type or out of range
    notATemplate,   // valid JSON, but not an Aravel song template
    newerVersion    // written by a newer version of Aravel
};

struct TrackEntry
{
    juce::String name;
    ChannelStripSettings strip;   // bypassAll is always false (not stored)
};

struct SongTemplate
{
    Model model = Model::model12;
    std::vector<TrackEntry> tracks;   // all tracks of the model, Main last
};

struct LoadResult
{
    bool ok = false;
    Problem problem = Problem::none;
    juce::String error;
    SongTemplate tmpl;   // when ok
};

/** The names and strips of every track of the song (a hidden Main included). */
SongTemplate capture (const Project&);

juce::String toJsonString (const SongTemplate&);
LoadResult fromJsonString (const juce::String& text);
LoadResult load (const juce::File& file);

/** Writes the file (the folder is created when it is missing); an existing file is replaced through a temporary file. */
bool save (const SongTemplate&, const juce::File& file, juce::String& error);

/** Empty when the template can be loaded into this song; otherwise why not (another mixer model). */
juce::String checkFits (const SongTemplate&, const Project&);

/** Sets the name and the strip of every track (a track keeps its Channel Strip on/off switch). Call only when
    checkFits is empty; returns false (and changes nothing) otherwise. */
bool apply (const SongTemplate&, Project&);

/** See namedfiles: <folder>/<Name>.template, the listing, and the name the user sees. */
juce::String cleanName (const juce::String& typed);
juce::File getTemplateFile (const juce::File& folder, const juce::String& name);
std::vector<juce::File> listTemplates (const juce::File& folder);
juce::String getDisplayName (const juce::File& file);
} // namespace songtemplate
} // namespace ts9
