#include "project/SongTemplate.h"
#include "engine/AppPaths.h"
#include "project/NamedFiles.h"
#include "project/StripPreset.h"

namespace ts9::songtemplate
{
namespace
{
LoadResult fail (Problem p, const juce::String& message)
{
    LoadResult r;
    r.problem = p;
    r.error = message;
    return r;
}
} // namespace

SongTemplate capture (const Project& p)
{
    SongTemplate t;
    t.model = p.getModel();

    for (int i = 0; i < p.getNumTracks(); ++i)
    {
        TrackEntry e;
        e.name = p.getTrack (i).name;
        e.strip = p.getTrack (i).strip;
        e.strip.bypassAll = false;
        t.tracks.push_back (e);
    }

    return t;
}

juce::String toJsonString (const SongTemplate& t)
{
    juce::Array<juce::var> tracks;

    for (const auto& e : t.tracks)
    {
        auto* track = new juce::DynamicObject();
        track->setProperty ("name", e.name);
        track->setProperty ("strip", strippreset::stripToVar (e.strip));
        tracks.add (juce::var (track));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("format", juce::String (formatName));
    root->setProperty ("formatVersion", formatVersion);
    root->setProperty ("model", juce::String (DeviceProfile::get (t.model).key));
    root->setProperty ("tracks", tracks);

    return juce::JSON::toString (juce::var (root));
}

LoadResult fromJsonString (const juce::String& text)
{
    if (text.trim().isEmpty())
        return fail (Problem::damaged, "The file is empty.");

    juce::var root;
    const auto parsed = juce::JSON::parse (text, root);

    if (parsed.failed())
        return fail (Problem::damaged, "The file is damaged: its text is not readable template data (" + parsed.getErrorMessage() + ").");

    if (root.getDynamicObject() == nullptr)
        return fail (Problem::damaged, "The file is damaged: its text is not readable template data.");

    const auto format = root.getProperty ("format", juce::var());

    if (! format.isString() || format.toString() != formatName)
        return fail (Problem::notATemplate, "The file is not an Aravel song template (it has no \"" + juce::String (formatName) + "\" marker).");

    const auto version = root.getProperty ("formatVersion", juce::var());

    if (! (version.isInt() || version.isInt64()) || (juce::int64) version < 1)
        return fail (Problem::notATemplate, "The file does not say which template format it uses.");

    if ((juce::int64) version > formatVersion)
        return fail (Problem::newerVersion, "The template was saved by a newer version of Aravel (template format " + juce::String ((juce::int64) version)
                                            + "; this version reads format " + juce::String (formatVersion) + " and older). Update Aravel to use it.");

    const auto modelVar = root.getProperty ("model", juce::var());
    Model model = Model::model12;

    if (! modelVar.isString() || ! DeviceProfile::fromKey (modelVar.toString(), model))
        return fail (Problem::damaged, "The file is damaged or was changed by hand: the mixer model of the template is missing or unknown.");

    const auto tracksVar = root.getProperty ("tracks", juce::var());
    const auto* tracks = tracksVar.getArray();
    const int expected = DeviceProfile::get (model).numTracks;

    if (tracks == nullptr)
        return fail (Problem::notATemplate, "The file contains no track list.");

    if (tracks->size() != expected)
        return fail (Problem::damaged, "The file is damaged or was changed by hand: the " + juce::String (DeviceProfile::get (model).name)
                                       + " has " + juce::String (expected) + " tracks, but the template lists " + juce::String (tracks->size()) + ".");

    SongTemplate t;
    t.model = model;

    for (int i = 0; i < expected; ++i)
    {
        const auto& entry = tracks->getReference (i);
        const juce::String where = "track " + juce::String (i + 1);

        if (entry.getDynamicObject() == nullptr)
            return fail (Problem::damaged, "The file is damaged or was changed by hand: " + where + " is not an object.");

        const auto name = entry.getProperty ("name", juce::var());

        if (! name.isString())
            return fail (Problem::damaged, "The file is damaged or was changed by hand: " + where + " has no name.");

        if (name.toString().length() > maxTrackNameLength)
            return fail (Problem::damaged, "The file is damaged or was changed by hand: the name of " + where + " is far too long.");

        TrackEntry e;
        e.name = name.toString();
        juce::String problem;

        if (! strippreset::stripFromVar (entry.getProperty ("strip", juce::var()), e.strip, problem))
            return fail (Problem::damaged, "The file is damaged or was changed by hand: " + where + ": " + problem + ".");

        t.tracks.push_back (e);
    }

    LoadResult r;
    r.ok = true;
    r.tmpl = t;
    return r;
}

LoadResult load (const juce::File& file)
{
    if (! file.existsAsFile())
        return fail (Problem::missing, "The file does not exist (any more).");

    if (file.getSize() > maxFileBytes)
        return fail (Problem::notATemplate, "The file is far too large to be a song template.");

    return fromJsonString (file.loadFileAsString());
}

bool save (const SongTemplate& t, const juce::File& file, juce::String& error)
{
    if (! file.getParentDirectory().createDirectory().wasOk())
    {
        error = "The folder \"" + file.getParentDirectory().getFullPathName() + "\" cannot be created or written to.";
        return false;
    }

    // replaceWithText writes a temporary file and then swaps it in, so an old template stays intact if this fails.
    if (! file.replaceWithText (toJsonString (t), false, false, "\n"))
    {
        error = "The template file \"" + file.getFileName() + "\" cannot be written (is the disk full or write-protected?).";
        return false;
    }

    return true;
}

juce::String checkFits (const SongTemplate& t, const Project& p)
{
    if (t.model != p.getModel())
        return "The template was made for the TASCAM " + juce::String (DeviceProfile::get (t.model).name) + ", but this song is for the TASCAM "
               + juce::String (p.profile().name) + ". A template can only be loaded into a song of the same mixer model.";

    if ((int) t.tracks.size() != p.getNumTracks())
        return "The template has " + juce::String ((int) t.tracks.size()) + " tracks, but this song has " + juce::String (p.getNumTracks()) + ".";

    return {};
}

bool apply (const SongTemplate& t, Project& p)
{
    if (checkFits (t, p).isNotEmpty())
        return false;

    for (int i = 0; i < p.getNumTracks(); ++i)
    {
        auto& track = p.getTrack (i);
        const bool bypass = track.strip.bypassAll;   // not part of a template

        track.name = t.tracks[(size_t) i].name;
        track.strip = t.tracks[(size_t) i].strip;
        track.strip.bypassAll = bypass;
    }

    return true;
}

juce::String cleanName (const juce::String& typed)
{
    return namedfiles::cleanName (typed, apppaths::templateFileExtension);
}

juce::File getTemplateFile (const juce::File& folder, const juce::String& name)
{
    return folder.getChildFile (name + apppaths::templateFileExtension);
}

std::vector<juce::File> listTemplates (const juce::File& folder)
{
    return namedfiles::listFiles (folder, apppaths::templateFileExtension);
}

juce::String getDisplayName (const juce::File& file)
{
    return file.getFileNameWithoutExtension();
}
} // namespace ts9::songtemplate
