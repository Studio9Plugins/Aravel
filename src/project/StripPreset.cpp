#include "project/StripPreset.h"
#include "engine/AppPaths.h"
#include "project/NamedFiles.h"
#include <algorithm>
#include <cmath>

namespace ts9::strippreset
{
namespace
{
/** A value typed by hand (0.1) is a hair below the float 0.1f that the limits are made from. */
constexpr double tolerance = 1.0e-4;

juce::String quoted (const char* key)
{
    return "\"" + juce::String (key) + "\"";
}

bool readNumber (const juce::var& obj, const char* key, double lo, double hi, double& out, juce::String& problem)
{
    const auto v = obj.getProperty (juce::Identifier (key), juce::var());

    if (v.isVoid())
    {
        problem = "the value " + quoted (key) + " is missing";
        return false;
    }

    if (! (v.isInt() || v.isInt64() || v.isDouble()))
    {
        problem = "the value " + quoted (key) + " is not a number";
        return false;
    }

    const double d = (double) v;

    if (! std::isfinite (d) || d < lo - tolerance || d > hi + tolerance)
    {
        problem = "the value " + quoted (key) + " (" + juce::String (d) + ") is outside its range " + juce::String (lo) + " to " + juce::String (hi);
        return false;
    }

    out = juce::jlimit (lo, hi, d);
    return true;
}

bool readBool (const juce::var& obj, const char* key, bool& out, juce::String& problem)
{
    const auto v = obj.getProperty (juce::Identifier (key), juce::var());

    if (v.isVoid())
    {
        problem = "the value " + quoted (key) + " is missing";
        return false;
    }

    if (! v.isBool())
    {
        problem = "the value " + quoted (key) + " is not true or false";
        return false;
    }

    out = (bool) v;
    return true;
}

bool readInt (const juce::var& obj, const char* key, int lo, int hi, int& out, juce::String& problem)
{
    const auto v = obj.getProperty (juce::Identifier (key), juce::var());

    if (v.isVoid())
    {
        problem = "the value " + quoted (key) + " is missing";
        return false;
    }

    if (! (v.isInt() || v.isInt64()))
    {
        problem = "the value " + quoted (key) + " is not a whole number";
        return false;
    }

    const auto i = (juce::int64) v;

    if (i < lo || i > hi)
    {
        problem = "the value " + quoted (key) + " (" + juce::String (i) + ") is outside its range " + juce::String (lo) + " to " + juce::String (hi);
        return false;
    }

    out = (int) i;
    return true;
}

LoadResult fail (Problem p, const juce::String& message)
{
    LoadResult r;
    r.problem = p;
    r.error = message;
    return r;
}
} // namespace

juce::var stripToVar (const ChannelStripSettings& st)
{
    auto* strip = new juce::DynamicObject();

    juce::Array<juce::var> enabled;
    for (const bool e : st.enabled)
        enabled.add (e);

    strip->setProperty ("enabled", enabled);
    strip->setProperty ("clipGainDb", (double) st.clipGainDb);
    strip->setProperty ("phaseInvert", st.phaseInvert);
    strip->setProperty ("tapeDriveDb", (double) st.tapeDriveDb);
    strip->setProperty ("tapeTone", (double) st.tapeTone);
    strip->setProperty ("gateThresholdDb", (double) st.gateThresholdDb);
    strip->setProperty ("gateRatio", st.gateRatio);
    strip->setProperty ("gateDetectorHighPass", st.gateDetectorHighPass);
    strip->setProperty ("compThresholdDb", (double) st.compThresholdDb);
    strip->setProperty ("compRatio", (double) st.compRatio);
    strip->setProperty ("compAttackMs", (double) st.compAttackMs);
    strip->setProperty ("compReleaseMs", (double) st.compReleaseMs);
    strip->setProperty ("compMakeupDb", (double) st.compMakeupDb);
    strip->setProperty ("eqHighPass", st.eqHighPass);
    strip->setProperty ("limiterCeiling", st.limiterCeiling);

    for (size_t i = 0; i < st.eqFreqHz.size(); ++i)
    {
        strip->setProperty (juce::Identifier ("eqFreqHz" + juce::String ((int) i)), (double) st.eqFreqHz[i]);
        strip->setProperty (juce::Identifier ("eqGainDb" + juce::String ((int) i)), (double) st.eqGainDb[i]);
    }

    return juce::var (strip);
}

juce::String toJsonString (const ChannelStripSettings& st)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("format", juce::String (formatName));
    root->setProperty ("formatVersion", formatVersion);
    root->setProperty ("strip", stripToVar (st));

    return juce::JSON::toString (juce::var (root));
}

bool stripFromVar (const juce::var& strip, ChannelStripSettings& out, juce::String& problem)
{
    ChannelStripSettings s;
    bool ok = true;

    const auto flt = [&] (const char* key, float lo, float hi, float& dest)
    {
        double d = 0.0;

        if (ok && readNumber (strip, key, (double) lo, (double) hi, d, problem))
            dest = (float) d;
        else
            ok = false;
    };

    const auto flag = [&] (const char* key, bool& dest)
    {
        bool b = false;

        if (ok && readBool (strip, key, b, problem))
            dest = b;
        else
            ok = false;
    };

    const auto whole = [&] (const char* key, int lo, int hi, int& dest)
    {
        int i = 0;

        if (ok && readInt (strip, key, lo, hi, i, problem))
            dest = i;
        else
            ok = false;
    };

    const auto enabledVar = strip.getProperty ("enabled", juce::var());
    const auto* enabledArray = enabledVar.getArray();

    if (enabledArray == nullptr)
    {
        ok = false;
        problem = "the list \"enabled\" is missing";
    }
    else if (enabledArray->size() != numStripModules)
    {
        ok = false;
        problem = "the list \"enabled\" should have " + juce::String (numStripModules) + " entries, not " + juce::String (enabledArray->size());
    }
    else
    {
        for (size_t i = 0; i < s.enabled.size(); ++i)
        {
            const auto& e = enabledArray->getReference ((int) i);

            if (! e.isBool())
            {
                ok = false;
                problem = "entry " + juce::String ((int) i + 1) + " of the list \"enabled\" is not true or false";
                break;
            }

            s.enabled[i] = (bool) e;
        }
    }

    flt ("clipGainDb", ChannelStripSettings::clipGainMinDb, ChannelStripSettings::clipGainMaxDb, s.clipGainDb);
    flag ("phaseInvert", s.phaseInvert);
    flt ("tapeDriveDb", ChannelStripSettings::tapeDriveMinDb, ChannelStripSettings::tapeDriveMaxDb, s.tapeDriveDb);
    flt ("tapeTone", 0.0f, 1.0f, s.tapeTone);
    flt ("gateThresholdDb", ChannelStripSettings::gateThresholdMinDb, ChannelStripSettings::gateThresholdMaxDb, s.gateThresholdDb);
    whole ("gateRatio", ChannelStripSettings::gateRatioLow, ChannelStripSettings::gateRatioHigh, s.gateRatio);
    flag ("gateDetectorHighPass", s.gateDetectorHighPass);
    flt ("compThresholdDb", ChannelStripSettings::compThresholdMinDb, ChannelStripSettings::compThresholdMaxDb, s.compThresholdDb);
    flt ("compRatio", ChannelStripSettings::compRatioMin, ChannelStripSettings::compRatioMax, s.compRatio);
    flt ("compAttackMs", ChannelStripSettings::compAttackMinMs, ChannelStripSettings::compAttackMaxMs, s.compAttackMs);
    flt ("compReleaseMs", ChannelStripSettings::compReleaseMinMs, ChannelStripSettings::compReleaseMaxMs, s.compReleaseMs);
    flt ("compMakeupDb", ChannelStripSettings::compMakeupMinDb, ChannelStripSettings::compMakeupMaxDb, s.compMakeupDb);
    flag ("eqHighPass", s.eqHighPass);
    whole ("limiterCeiling", 0, (int) ChannelStripSettings::limiterCeilingDb.size() - 1, s.limiterCeiling);

    for (size_t i = 0; i < s.eqFreqHz.size(); ++i)
    {
        const juce::String freqKey = "eqFreqHz" + juce::String ((int) i);
        const juce::String gainKey = "eqGainDb" + juce::String ((int) i);

        flt (freqKey.toRawUTF8(), ChannelStripSettings::eqFreqMinHz[i], ChannelStripSettings::eqFreqMaxHz[i], s.eqFreqHz[i]);
        flt (gainKey.toRawUTF8(), ChannelStripSettings::eqGainMinDb, ChannelStripSettings::eqGainMaxDb, s.eqGainDb[i]);
    }

    if (! ok)
        return false;

    s.bypassAll = false;
    out = s;
    return true;
}

LoadResult fromJsonString (const juce::String& text)
{
    if (text.trim().isEmpty())
        return fail (Problem::damaged, "The file is empty.");

    juce::var root;
    const auto parsed = juce::JSON::parse (text, root);

    if (parsed.failed())
        return fail (Problem::damaged, "The file is damaged: its text is not readable preset data (" + parsed.getErrorMessage() + ").");

    if (root.getDynamicObject() == nullptr)
        return fail (Problem::damaged, "The file is damaged: its text is not readable preset data.");

    const auto format = root.getProperty ("format", juce::var());

    if (! format.isString() || format.toString() != formatName)
        return fail (Problem::notAPreset, "The file is not an Aravel channel strip preset (it has no \"" + juce::String (formatName) + "\" marker).");

    const auto version = root.getProperty ("formatVersion", juce::var());

    if (! (version.isInt() || version.isInt64()) || (juce::int64) version < 1)
        return fail (Problem::notAPreset, "The file does not say which preset format it uses.");

    if ((juce::int64) version > formatVersion)
        return fail (Problem::newerVersion, "The preset was saved by a newer version of Aravel (preset format " + juce::String ((juce::int64) version)
                                            + "; this version reads format " + juce::String (formatVersion) + " and older). Update Aravel to use it.");

    const auto strip = root.getProperty ("strip", juce::var());

    if (strip.getDynamicObject() == nullptr)
        return fail (Problem::notAPreset, "The file contains no channel strip settings.");

    ChannelStripSettings s;
    juce::String problem;

    if (! stripFromVar (strip, s, problem))
        return fail (Problem::damaged, "The file is damaged or was changed by hand: " + problem + ".");

    LoadResult r;
    r.ok = true;
    r.strip = s;
    return r;
}

LoadResult load (const juce::File& file)
{
    if (! file.existsAsFile())
        return fail (Problem::missing, "The file does not exist (any more).");

    if (file.getSize() > maxFileBytes)
        return fail (Problem::notAPreset, "The file is far too large to be a channel strip preset.");

    return fromJsonString (file.loadFileAsString());
}

bool save (const ChannelStripSettings& st, const juce::File& file, juce::String& error)
{
    if (! file.getParentDirectory().createDirectory().wasOk())
    {
        error = "The folder \"" + file.getParentDirectory().getFullPathName() + "\" cannot be created or written to.";
        return false;
    }

    // replaceWithText writes a temporary file and then swaps it in, so an old preset stays intact if this fails.
    if (! file.replaceWithText (toJsonString (st), false, false, "\n"))
    {
        error = "The preset file \"" + file.getFileName() + "\" cannot be written (is the disk full or write-protected?).";
        return false;
    }

    return true;
}

juce::String cleanName (const juce::String& typed)
{
    return namedfiles::cleanName (typed, apppaths::presetFileExtension);
}

juce::File getPresetFile (const juce::File& folder, const juce::String& name)
{
    return folder.getChildFile (name + apppaths::presetFileExtension);
}

std::vector<juce::File> listPresets (const juce::File& folder)
{
    return namedfiles::listFiles (folder, apppaths::presetFileExtension);
}

juce::String getDisplayName (const juce::File& file)
{
    return file.getFileNameWithoutExtension();
}
} // namespace ts9::strippreset
