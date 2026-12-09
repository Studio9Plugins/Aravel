#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace ts9::namedfiles
{
/** Shared by the strip presets and the song templates: user files that are named by the user and kept in one
    folder, <folder>/<Name><extension>. */

constexpr int maxNameLength = 64;

/** What the user typed as a name, made usable as a file name: trimmed, illegal characters removed, a typed
    `extension` (like ".preset") removed, no leading or trailing dots, at most maxNameLength characters. Empty when
    nothing usable is left (also for names that Windows reserves, like "CON"). */
juce::String cleanName (const juce::String& typed, const juce::String& extension);

/** The files with this extension in the folder (hidden files left out), sorted by name. Empty when the folder does
    not exist. */
std::vector<juce::File> listFiles (const juce::File& folder, const juce::String& extension);
} // namespace ts9::namedfiles
