#include "project/ProjectFile.h"
#include <algorithm>
#include <cstring>

namespace ts9::projectfile
{
static juce::File primarySongFile (const juce::File& folder)   { return folder.getChildFile (folder.getFileName() + songFileExtension); }

juce::File getProjectFile (const juce::File& folder)
{
    const auto primary = primarySongFile (folder);

    if (primary.existsAsFile() || ! folder.isDirectory())
        return primary;

    // The folder was renamed outside the app: use the one song file in it, if there is exactly one.
    juce::File only;
    int count = 0;

    for (const auto& f : folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + songFileExtension))
    {
        const auto name = f.getFileName();

        if (name.endsWithIgnoreCase (autosaveSuffix) || name.endsWithIgnoreCase (damagedSuffix))
            continue;

        only = f;
        ++count;
    }

    return count == 1 ? only : primary;
}

juce::File getAutosaveFile (const juce::File& folder)   { return folder.getChildFile (folder.getFileName() + autosaveSuffix); }

/** A folder got a new name (renamed, copied or moved): the song files inside take the new name too. */
static void renameSongFiles (const juce::File& folder, const juce::String& oldName)
{
    const auto newName = folder.getFileName();

    if (oldName == newName)
        return;

    for (const juce::String& suffix : { juce::String (songFileExtension), juce::String (songFileExtension) + ".bak", juce::String (autosaveSuffix) })
    {
        const auto from = folder.getChildFile (oldName + suffix);
        const auto to = folder.getChildFile (newName + suffix);

        if (from.existsAsFile() && ! to.exists())
            from.moveFileTo (to);
    }
}

juce::File getAudioFolder (const juce::File& folder)   { return folder.getChildFile (audioFolderName); }
bool isProjectFolder (const juce::File& folder)        { return folder != juce::File() && getProjectFile (folder).existsAsFile(); }

// ------------------------------------------------------------------ writing

static juce::String pathToString (const juce::File& file, const juce::File& folder)
{
    if (file == juce::File())
        return {};

    if (file.isAChildOf (folder))
        return file.getRelativePathFrom (folder).replaceCharacter ('\\', '/');

    return file.getFullPathName();
}

static juce::var stripToVar (const ChannelStripSettings& st)
{
    auto* o = new juce::DynamicObject();

    juce::Array<juce::var> enabled;
    for (const bool e : st.enabled)
        enabled.add (e);

    o->setProperty ("enabled", enabled);
    o->setProperty ("bypassAll", st.bypassAll);
    o->setProperty ("clipGainDb", (double) st.clipGainDb);
    o->setProperty ("phaseInvert", st.phaseInvert);
    o->setProperty ("tapeDriveDb", (double) st.tapeDriveDb);
    o->setProperty ("tapeTone", (double) st.tapeTone);
    o->setProperty ("gateThresholdDb", (double) st.gateThresholdDb);
    o->setProperty ("gateRatio", st.gateRatio);
    o->setProperty ("gateDetectorHighPass", st.gateDetectorHighPass);
    o->setProperty ("compThresholdDb", (double) st.compThresholdDb);
    o->setProperty ("compRatio", (double) st.compRatio);
    o->setProperty ("compAttackMs", (double) st.compAttackMs);
    o->setProperty ("compReleaseMs", (double) st.compReleaseMs);
    o->setProperty ("compMakeupDb", (double) st.compMakeupDb);
    o->setProperty ("eqHighPass", st.eqHighPass);
    o->setProperty ("limiterCeiling", st.limiterCeiling);

    for (size_t i = 0; i < st.eqFreqHz.size(); ++i)
    {
        o->setProperty (juce::Identifier ("eqFreqHz" + juce::String ((int) i)), (double) st.eqFreqHz[i]);
        o->setProperty (juce::Identifier ("eqGainDb" + juce::String ((int) i)), (double) st.eqGainDb[i]);
    }

    return juce::var (o);
}

static juce::var clipToVar (const Clip& c, const juce::File& folder)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("file", pathToString (c.file, folder));
    o->setProperty ("timelineStart", c.timelineStart);
    o->setProperty ("sourceOffset", c.sourceOffset);
    o->setProperty ("length", c.length);
    o->setProperty ("sourceLength", c.sourceLength);
    o->setProperty ("fadeIn", c.fadeInSamples);
    o->setProperty ("fadeOut", c.fadeOutSamples);
    o->setProperty ("channels", c.numChannels);

    if (c.locked)
        o->setProperty ("locked", true);   // only written when set: songs without locked clips are saved as before

    return juce::var (o);
}

juce::String toJsonString (const Project& p, const juce::File& folder, double sampleRate)
{
    auto* root = new juce::DynamicObject();
    juce::var rootVar (root);

    root->setProperty ("format", "Aravel project");
    root->setProperty ("formatVersion", formatVersion);
    root->setProperty ("model", p.profile().key);
    root->setProperty ("sampleRate", sampleRate);

    auto* tempo = new juce::DynamicObject();
    tempo->setProperty ("bpm", p.tempo.bpm);
    tempo->setProperty ("numerator", p.tempo.signature.numerator);
    tempo->setProperty ("denominator", p.tempo.signature.denominator);
    root->setProperty ("tempo", juce::var (tempo));

    auto* markers = new juce::DynamicObject();
    markers->setProperty ("songStart", p.songStart);
    markers->setProperty ("songEnd", p.songEnd);
    markers->setProperty ("punchIn", p.punchIn);
    markers->setProperty ("punchOut", p.punchOut);
    markers->setProperty ("punchEnabled", p.punchEnabled);
    root->setProperty ("markers", juce::var (markers));

    juce::Array<juce::var> tracks;

    for (int i = 0; i < p.getNumTracks(); ++i)
    {
        const auto& t = p.getTrack (i);
        auto* o = new juce::DynamicObject();

        o->setProperty ("index", i);
        o->setProperty ("name", t.name);
        o->setProperty ("armed", t.recordArmed);
        o->setProperty ("muted", t.muted);
        o->setProperty ("soloed", t.soloed);
        o->setProperty ("listen", t.monitored);
        o->setProperty ("height", t.heightMultiplier);
        o->setProperty ("takesExpanded", t.takesExpanded);
        o->setProperty ("nextTakeNumber", t.nextTakeNumber);
        o->setProperty ("strip", stripToVar (t.strip));

        juce::Array<juce::var> clips;
        for (const auto& c : t.clips)
            clips.add (clipToVar (c, folder));
        o->setProperty ("clips", clips);

        juce::Array<juce::var> takes;
        for (const auto& take : t.takes)
        {
            auto* to = new juce::DynamicObject();
            to->setProperty ("number", take.number);
            to->setProperty ("name", take.name);
            to->setProperty ("clip", clipToVar (take.clip, folder));
            takes.add (juce::var (to));
        }
        o->setProperty ("takes", takes);

        tracks.add (juce::var (o));
    }

    root->setProperty ("tracks", tracks);
    return juce::JSON::toString (rootVar);
}

namespace
{
/** A small order-sensitive 64-bit hash (FNV-1a style with an extra mix). */
struct FingerprintHasher
{
    juce::uint64 h = 1469598103934665603ull;

    void addBits (juce::uint64 v) noexcept   { h ^= v; h *= 1099511628211ull; h ^= h >> 29; }
    void add (juce::int64 v) noexcept        { addBits ((juce::uint64) v); }
    void add (int v) noexcept                { addBits ((juce::uint64) (juce::int64) v); }
    void add (bool v) noexcept               { addBits (v ? 1u : 0u); }

    void add (double v) noexcept
    {
        juce::uint64 bits = 0;
        static_assert (sizeof (bits) == sizeof (v), "double is 64-bit");
        std::memcpy (&bits, &v, sizeof (bits));
        addBits (bits);
    }

    void add (const juce::String& s) noexcept
    {
        addBits ((juce::uint64) s.length());
        addBits ((juce::uint64) s.hashCode64());
    }
};

void addClip (FingerprintHasher& f, const Clip& c, const juce::File& folder)
{
    f.add (pathToString (c.file, folder));
    f.add (c.timelineStart);
    f.add (c.sourceOffset);
    f.add (c.length);
    f.add (c.sourceLength);
    f.add (c.fadeInSamples);
    f.add (c.fadeOutSamples);
    f.add (c.numChannels);
    f.add (c.locked);
}
} // namespace

/** Hashes exactly what toJsonString() saves (same fields, same order), without building the JSON text: the app
    checks it twice a second for unsaved changes. When a field is added to the file, add it here too (the test
    "the fingerprint follows every saved change" checks each field). */
juce::int64 fingerprint (const Project& p, const juce::File& folder)
{
    FingerprintHasher f;

    f.add (formatVersion);
    f.add (juce::String (p.profile().key));
    f.add (p.tempo.bpm);
    f.add (p.tempo.signature.numerator);
    f.add (p.tempo.signature.denominator);
    f.add (p.songStart);
    f.add (p.songEnd);
    f.add (p.punchIn);
    f.add (p.punchOut);
    f.add (p.punchEnabled);

    for (int i = 0; i < p.getNumTracks(); ++i)
    {
        const auto& t = p.getTrack (i);

        f.add (i);
        f.add (t.name);
        f.add (t.recordArmed);
        f.add (t.muted);
        f.add (t.soloed);
        f.add (t.monitored);
        f.add (t.heightMultiplier);
        f.add (t.takesExpanded);
        f.add (t.nextTakeNumber);

        for (const bool e : t.strip.enabled)
            f.add (e);

        f.add (t.strip.bypassAll);
        f.add ((double) t.strip.clipGainDb);
        f.add (t.strip.phaseInvert);
        f.add ((double) t.strip.tapeDriveDb);
        f.add ((double) t.strip.tapeTone);
        f.add ((double) t.strip.gateThresholdDb);
        f.add (t.strip.gateRatio);
        f.add (t.strip.gateDetectorHighPass);
        f.add ((double) t.strip.compThresholdDb);
        f.add ((double) t.strip.compRatio);
        f.add ((double) t.strip.compAttackMs);
        f.add ((double) t.strip.compReleaseMs);
        f.add ((double) t.strip.compMakeupDb);
        f.add (t.strip.eqHighPass);
        f.add (t.strip.limiterCeiling);

        for (size_t i = 0; i < t.strip.eqFreqHz.size(); ++i)
        {
            f.add ((double) t.strip.eqFreqHz[i]);
            f.add ((double) t.strip.eqGainDb[i]);
        }

        f.add ((int) t.clips.size());
        for (const auto& c : t.clips)
            addClip (f, c, folder);

        f.add ((int) t.takes.size());
        for (const auto& take : t.takes)
        {
            f.add (take.number);
            f.add (take.name);
            addClip (f, take.clip, folder);
        }
    }

    return (juce::int64) f.h;
}

// ------------------------------------------------------------------ reading

static juce::File stringToFile (const juce::String& s, const juce::File& folder)
{
    if (s.isEmpty())
        return {};

    if (juce::File::isAbsolutePath (s))
        return juce::File (s);

    return folder.getChildFile (s.replaceCharacter ('\\', '/'));
}

static juce::int64 getInt64 (const juce::var& obj, const char* key, juce::int64 fallback)
{
    const auto v = obj.getProperty (juce::Identifier (key), juce::var());
    return (v.isInt() || v.isInt64() || v.isDouble() || v.isBool()) ? (juce::int64) v : fallback;
}

static double getDouble (const juce::var& obj, const char* key, double fallback)
{
    const auto v = obj.getProperty (juce::Identifier (key), juce::var());
    return (v.isInt() || v.isInt64() || v.isDouble()) ? (double) v : fallback;
}

static bool getBool (const juce::var& obj, const char* key, bool fallback)
{
    const auto v = obj.getProperty (juce::Identifier (key), juce::var());
    return (v.isBool() || v.isInt() || v.isInt64()) ? (bool) v : fallback;
}

static juce::String getString (const juce::var& obj, const char* key)
{
    const auto v = obj.getProperty (juce::Identifier (key), juce::var());
    return v.isString() ? v.toString() : juce::String();
}

/** A missing or damaged "strip" object gives the default settings. */
static ChannelStripSettings stripFromVar (const juce::var& v)
{
    ChannelStripSettings st;

    if (! v.isObject())
        return st;

    if (auto* enabled = v.getProperty ("enabled", juce::var()).getArray())
        for (size_t i = 0; i < st.enabled.size() && (int) i < enabled->size(); ++i)
        {
            const auto& e = enabled->getReference ((int) i);
            st.enabled[i] = (e.isBool() || e.isInt() || e.isInt64()) ? (bool) e : st.enabled[i];
        }

    st.bypassAll = getBool (v, "bypassAll", false);
    st.clipGainDb = (float) juce::jlimit ((double) ChannelStripSettings::clipGainMinDb, (double) ChannelStripSettings::clipGainMaxDb,
                                          getDouble (v, "clipGainDb", 0.0));
    st.phaseInvert = getBool (v, "phaseInvert", false);
    st.tapeDriveDb = (float) juce::jlimit ((double) ChannelStripSettings::tapeDriveMinDb, (double) ChannelStripSettings::tapeDriveMaxDb,
                                           getDouble (v, "tapeDriveDb", ChannelStripSettings::tapeDriveDefaultDb));
    st.tapeTone = (float) juce::jlimit (0.0, 1.0, getDouble (v, "tapeTone", ChannelStripSettings::tapeToneDefault));
    st.gateThresholdDb = (float) juce::jlimit ((double) ChannelStripSettings::gateThresholdMinDb, (double) ChannelStripSettings::gateThresholdMaxDb,
                                               getDouble (v, "gateThresholdDb", ChannelStripSettings::gateThresholdDefaultDb));
    st.gateRatio = juce::jlimit (ChannelStripSettings::gateRatioLow, ChannelStripSettings::gateRatioHigh,
                                 (int) getDouble (v, "gateRatio", ChannelStripSettings::gateRatioMid));
    st.gateDetectorHighPass = getBool (v, "gateDetectorHighPass", false);

    const auto limited = [&v] (const char* key, float lo, float hi, float fallback)
    {
        return (float) juce::jlimit ((double) lo, (double) hi, getDouble (v, key, (double) fallback));
    };

    st.compThresholdDb = limited ("compThresholdDb", ChannelStripSettings::compThresholdMinDb, ChannelStripSettings::compThresholdMaxDb, ChannelStripSettings::compThresholdDefaultDb);
    st.compRatio = limited ("compRatio", ChannelStripSettings::compRatioMin, ChannelStripSettings::compRatioMax, ChannelStripSettings::compRatioDefault);
    st.compAttackMs = limited ("compAttackMs", ChannelStripSettings::compAttackMinMs, ChannelStripSettings::compAttackMaxMs, ChannelStripSettings::compAttackDefaultMs);
    st.compReleaseMs = limited ("compReleaseMs", ChannelStripSettings::compReleaseMinMs, ChannelStripSettings::compReleaseMaxMs, ChannelStripSettings::compReleaseDefaultMs);
    st.compMakeupDb = limited ("compMakeupDb", ChannelStripSettings::compMakeupMinDb, ChannelStripSettings::compMakeupMaxDb, ChannelStripSettings::compMakeupDefaultDb);
    st.eqHighPass = getBool (v, "eqHighPass", false);
    st.limiterCeiling = juce::jlimit (0, 2, (int) getDouble (v, "limiterCeiling", (double) ChannelStripSettings::limiterCeilingDefault));

    for (size_t i = 0; i < st.eqFreqHz.size(); ++i)
    {
        const juce::String freqKey = "eqFreqHz" + juce::String ((int) i);
        const juce::String gainKey = "eqGainDb" + juce::String ((int) i);
        st.eqFreqHz[i] = limited (freqKey.toRawUTF8(), ChannelStripSettings::eqFreqMinHz[i], ChannelStripSettings::eqFreqMaxHz[i], ChannelStripSettings::eqFreqDefaultHz[i]);
        st.eqGainDb[i] = limited (gainKey.toRawUTF8(), ChannelStripSettings::eqGainMinDb, ChannelStripSettings::eqGainMaxDb, 0.0f);
    }
    return st;
}

static bool clipFromVar (const juce::var& v, const juce::File& folder, Clip& c)
{
    if (! v.isObject())
        return false;

    c.file = stringToFile (getString (v, "file"), folder);
    c.timelineStart = juce::jmax ((juce::int64) 0, getInt64 (v, "timelineStart", 0));
    c.sourceOffset = juce::jmax ((juce::int64) 0, getInt64 (v, "sourceOffset", 0));
    c.length = getInt64 (v, "length", 0);
    c.sourceLength = juce::jmax ((juce::int64) 0, getInt64 (v, "sourceLength", 0));
    c.fadeInSamples = juce::jmax ((juce::int64) 0, getInt64 (v, "fadeIn", 0));
    c.fadeOutSamples = juce::jmax ((juce::int64) 0, getInt64 (v, "fadeOut", 0));
    c.numChannels = (int) juce::jlimit ((juce::int64) 1, (juce::int64) 2, getInt64 (v, "channels", 1));
    c.locked = getBool (v, "locked", false);

    if (c.file == juce::File() || c.length <= 0)
        return false;

    c.fadeInSamples = juce::jmin (c.fadeInSamples, c.length);
    c.fadeOutSamples = juce::jmin (c.fadeOutSamples, c.length);
    return true;
}

LoadResult fromJsonString (const juce::String& text, const juce::File& folder, Project& out)
{
    LoadResult r;

    if (text.trim().isEmpty())
    {
        r.error = "The project file is empty.";
        return r;
    }

    juce::var root;
    const auto parsed = juce::JSON::parse (text, root);

    if (parsed.failed() || ! root.isObject())
    {
        r.error = "The project file is damaged (it is not valid JSON).";
        return r;
    }

    const int version = (int) getInt64 (root, "formatVersion", 0);

    if (version < 1)
    {
        r.error = "This is not an Aravel project file.";
        return r;
    }

    if (version > formatVersion)
    {
        r.error = "This project was made by a newer version of Aravel (file format " + juce::String (version)
                    + "; this version reads up to " + juce::String (formatVersion) + "). Please update the app.";
        return r;
    }

    // The model comes first: it decides the tracks. A file without it was made for the Model 12.
    Model model = Model::model12;
    const auto modelKey = getString (root, "model");

    if (modelKey.isNotEmpty() && ! DeviceProfile::fromKey (modelKey, model))
    {
        r.error = "This project is for \"" + modelKey + "\", a mixer model that this version of Aravel does not know. "
                  "Please update the app.";
        return r;
    }

    out = Project (model);
    out.name = folder.getFileName();
    r.sampleRate = juce::jmax (0.0, getDouble (root, "sampleRate", 0.0));

    // Tempo
    const auto tempo = root.getProperty ("tempo", juce::var());
    const double bpm = getDouble (tempo, "bpm", 120.0);
    const int numerator = (int) getInt64 (tempo, "numerator", 4);
    const int denominator = (int) getInt64 (tempo, "denominator", 4);
    out.tempo.bpm = Tempo::isValidBpm (bpm) ? bpm : 120.0;
    out.tempo.signature = Tempo::isValidSignature (numerator, denominator) ? TimeSignature { numerator, denominator }
                                                                           : TimeSignature { 4, 4 };

    // Markers
    const auto markers = root.getProperty ("markers", juce::var());
    out.songStart = juce::jmax ((juce::int64) 0, getInt64 (markers, "songStart", 0));
    out.songEnd = getInt64 (markers, "songEnd", -1);

    if (out.songEnd < 0 || out.songEnd <= out.songStart)
        out.songEnd = -1;

    const auto punchIn = getInt64 (markers, "punchIn", -1);
    const auto punchOut = getInt64 (markers, "punchOut", -1);
    const bool punchValid = punchIn >= 0 && punchOut > punchIn;
    out.punchIn = punchValid ? punchIn : -1;
    out.punchOut = punchValid ? punchOut : -1;
    out.punchEnabled = punchValid && getBool (markers, "punchEnabled", false);

    // Tracks
    auto noteMissing = [&r] (const juce::File& f)
    {
        if (! f.existsAsFile() && std::find (r.missingFiles.begin(), r.missingFiles.end(), f) == r.missingFiles.end())
            r.missingFiles.push_back (f);
    };

    const auto tracksVar = root.getProperty ("tracks", juce::var());

    if (auto* array = tracksVar.getArray())
    {
        const int count = juce::jmin ((int) array->size(), out.getNumTracks());

        for (int i = 0; i < count; ++i)
        {
            const auto& tv = array->getReference (i);
            auto& t = out.getTrack (i);

            const auto name = getString (tv, "name").trim();
            if (name.isNotEmpty())
                t.name = name.substring (0, 64);

            t.recordArmed = getBool (tv, "armed", false);
            t.muted = getBool (tv, "muted", false);
            t.soloed = getBool (tv, "soloed", false);
            t.monitored = getBool (tv, "listen", t.isMain);   // songs from before the monitor output: Main
            t.heightMultiplier = getInt64 (tv, "height", 1) == 2 ? 2 : 1;
            t.takesExpanded = getBool (tv, "takesExpanded", false);
            t.strip = stripFromVar (tv.getProperty ("strip", juce::var()));
            t.clips.clear();
            t.takes.clear();

            if (auto* clips = tv.getProperty ("clips", juce::var()).getArray())
            {
                for (const auto& cv : *clips)
                {
                    Clip c;

                    if (clipFromVar (cv, folder, c))
                    {
                        noteMissing (c.file);
                        t.clips.push_back (c);
                    }
                    else
                        ++r.skippedClips;
                }
            }

            int highestTake = 0;

            if (auto* takes = tv.getProperty ("takes", juce::var()).getArray())
            {
                for (const auto& tkv : *takes)
                {
                    Take take;
                    take.number = (int) getInt64 (tkv, "number", 0);
                    take.name = getString (tkv, "name");

                    if (! tkv.isObject() || take.number < 1 || ! clipFromVar (tkv.getProperty ("clip", juce::var()), folder, take.clip)
                        || (int) t.takes.size() >= maxTakesPerTrack)
                    {
                        ++r.skippedClips;
                        continue;
                    }

                    if (take.name.isEmpty())
                        take.name = "Take " + juce::String (take.number);

                    noteMissing (take.clip.file);
                    highestTake = juce::jmax (highestTake, take.number);
                    t.takes.push_back (take);
                }
            }

            t.nextTakeNumber = juce::jmax ((int) getInt64 (tv, "nextTakeNumber", 1), highestTake + 1, 1);
        }
    }

    r.ok = true;
    return r;
}

// ------------------------------------------------------------------ files and folders

bool save (const Project& p, const juce::File& folder, double sampleRate, juce::String& error)
{
    if (! folder.createDirectory().wasOk() || ! getAudioFolder (folder).createDirectory().wasOk())
    {
        error = "The folder \"" + folder.getFullPathName() + "\" cannot be created or written to.";
        return false;
    }

    const auto file = primarySongFile (folder);
    const auto existing = getProjectFile (folder);   // the same file, or a song file with another name (folder renamed outside the app)

    if (existing.existsAsFile())
        existing.copyFileTo (folder.getChildFile (file.getFileName() + ".bak"));   // the previous version; best effort

    if (! file.replaceWithText (toJsonString (p, folder, sampleRate), false, false, "\n"))
    {
        error = "The song file \"" + file.getFileName() + "\" cannot be written (is the disk full or write-protected?).";
        return false;
    }

    if (existing != file && existing.existsAsFile())
        existing.deleteFile();   // superseded by the file with the right name

    getAutosaveFile (folder).deleteFile();   // the saved project is the newest state now
    return true;
}

bool saveAutosave (const Project& p, const juce::File& folder, double sampleRate, juce::String& error)
{
    if (! folder.createDirectory().wasOk()
        || ! getAutosaveFile (folder).replaceWithText (toJsonString (p, folder, sampleRate), false, false, "\n"))
    {
        error = "The autosave file cannot be written in \"" + folder.getFullPathName() + "\".";
        return false;
    }

    return true;
}

LoadResult loadAutosave (const juce::File& folder, Project& out)
{
    const auto file = getAutosaveFile (folder);

    if (! file.existsAsFile())
    {
        LoadResult r;
        r.error = "There is no autosave in \"" + folder.getFullPathName() + "\".";
        return r;
    }

    return fromJsonString (file.loadFileAsString(), folder, out);
}

void discardAutosave (const juce::File& folder)
{
    getAutosaveFile (folder).deleteFile();
}

bool hasRecoverableAutosave (const juce::File& folder)
{
    if (! getAutosaveFile (folder).existsAsFile())
        return false;

    Project autosaved, saved;

    if (! loadAutosave (folder, autosaved).ok || ! load (folder, saved).ok)
        return false;

    return fingerprint (autosaved, folder) != fingerprint (saved, folder);
}

Summary summarize (const Project& p, const juce::File& folder)
{
    Summary s;

    for (int i = 0; i < p.getNumTracks(); ++i)
    {
        s.clips += (int) p.getTrack (i).clips.size();
        s.takes += (int) p.getTrack (i).takes.size();
    }

    for (const auto& f : getAudioFolder (folder).findChildFiles (juce::File::findFiles, true, "*.wav"))
    {
        ++s.audioFiles;
        s.audioBytes += f.getSize();
    }

    return s;
}

UnusedFiles findUnusedFiles (const Project& p, const juce::File& folder)
{
    std::vector<juce::File> used;

    for (int i = 0; i < p.getNumTracks(); ++i)
    {
        for (const auto& c : p.getTrack (i).clips)
            used.push_back (c.file);

        for (const auto& t : p.getTrack (i).takes)
            used.push_back (t.clip.file);
    }

    const auto found = getAudioFolder (folder).findChildFiles (juce::File::findFiles, true, "*.wav");
    std::vector<juce::File> all (found.begin(), found.end());
    std::sort (all.begin(), all.end(), [] (const juce::File& a, const juce::File& b) { return a.getFullPathName() < b.getFullPathName(); });

    UnusedFiles result;

    for (const auto& f : all)
    {
        if (std::find (used.begin(), used.end(), f) == used.end())
        {
            result.files.push_back (f);
            result.bytes += f.getSize();
        }
    }

    return result;
}

CleanResult deleteUnusedFiles (const std::vector<juce::File>& files, const juce::File& folder)
{
    CleanResult result;
    const auto audio = getAudioFolder (folder);

    for (const auto& f : files)
    {
        if (! f.isAChildOf (audio) || ! f.hasFileExtension ("wav") || ! f.existsAsFile())
        {
            ++result.failed;
            continue;
        }

        const auto size = f.getSize();

        if (! f.deleteFile())
        {
            ++result.failed;
            continue;
        }

        ++result.deleted;
        result.bytesFreed += size;

        // The folder of a take or a merge is removed when nothing is left in it (never the audio folder itself).
        auto dir = f.getParentDirectory();

        while (dir != audio && dir.isAChildOf (audio) && dir.isDirectory()
               && dir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
        {
            if (! dir.deleteFile())
                break;

            dir = dir.getParentDirectory();
        }
    }

    return result;
}

juce::String validateProjectName (const juce::String& name, const juce::File& currentFolder)
{
    const auto n = name.trim();

    if (n.isEmpty())
        return "Type a name for the project.";

    if (n != juce::File::createLegalFileName (n) || n.startsWithChar ('.') || n.endsWithChar ('.'))
        return "The name cannot contain  \\ / : * ? \" < > |  and cannot start or end with a dot.";

    if (n.length() > 100)
        return "The name is too long.";

    if (n == currentFolder.getFileName())
        return {};

    const bool onlyCapitalsDiffer = ! juce::File::areFileNamesCaseSensitive() && n.equalsIgnoreCase (currentFolder.getFileName());

    if (currentFolder.getSiblingFile (n).exists() && ! onlyCapitalsDiffer)
        return "There is already a file or folder called \"" + n + "\" next to the project.";

    return {};
}

bool renameFolder (const juce::File& from, const juce::String& newName, juce::File& renamed, juce::String& error)
{
    error = validateProjectName (newName, from);

    if (error.isNotEmpty())
        return false;

    const auto n = newName.trim();

    if (n == from.getFileName())
    {
        renamed = from;
        return true;
    }

    if (! from.isDirectory())
    {
        error = "The project folder does not exist.";
        return false;
    }

    const auto to = from.getSiblingFile (n);

    if (! from.moveFileTo (to))
    {
        error = "The folder could not be renamed. Is a file in it open in another program?";
        return false;
    }

    renameSongFiles (to, from.getFileName());
    renamed = to;
    return true;
}

LoadResult load (const juce::File& folder, Project& out)
{
    const auto file = getProjectFile (folder);

    if (! file.existsAsFile())
    {
        LoadResult r;
        r.error = "There is no song file (" + file.getFileName() + ") in \"" + folder.getFullPathName() + "\".";
        return r;
    }

    return fromJsonString (file.loadFileAsString(), folder, out);
}

bool createEmptyProject (const juce::File& folder, Model model, juce::String& error)
{
    Project empty (model);
    return save (empty, folder, 0.0, error);
}

static void relocateClip (Clip& c, const juce::File& oldFolder, const juce::File& newFolder)
{
    if (c.file.isAChildOf (oldFolder))
        c.file = newFolder.getChildFile (c.file.getRelativePathFrom (oldFolder));
}

void relocateFiles (Project& p, const juce::File& oldFolder, const juce::File& newFolder)
{
    for (int i = 0; i < p.getNumTracks(); ++i)
    {
        auto& t = p.getTrack (i);

        for (auto& c : t.clips)
            relocateClip (c, oldFolder, newFolder);

        for (auto& take : t.takes)
            relocateClip (take.clip, oldFolder, newFolder);
    }
}

bool relocateFolder (const juce::File& from, const juce::File& to, bool keepOriginal, juce::String& error)
{
    if (! from.isDirectory())
    {
        error = "The project folder does not exist.";
        return false;
    }

    if (to.exists())
    {
        error = "\"" + to.getFileName() + "\" already exists.";
        return false;
    }

    if (to.isAChildOf (from))
    {
        error = "The new project folder cannot be inside the current one.";
        return false;
    }

    if (! to.getParentDirectory().createDirectory().wasOk())
    {
        error = "The folder \"" + to.getParentDirectory().getFullPathName() + "\" cannot be created.";
        return false;
    }

    const auto oldName = from.getFileName();

    if (! keepOriginal && from.moveFileTo (to))
    {
        renameSongFiles (to, oldName);
        return true;
    }

    if (! from.copyDirectoryTo (to))
    {
        to.deleteRecursively();
        error = "The project folder could not be copied (is the disk full?).";
        return false;
    }

    if (! keepOriginal)
        from.deleteRecursively();

    renameSongFiles (to, oldName);
    return true;
}
} // namespace ts9::projectfile
