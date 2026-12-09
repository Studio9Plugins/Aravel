#include "project/NamedFiles.h"
#include <algorithm>

namespace ts9::namedfiles
{
namespace
{
bool isReservedWindowsName (const juce::String& name)
{
    static const char* reserved[] = { "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
                                      "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9" };

    for (const char* r : reserved)
        if (name.equalsIgnoreCase (r))
            return true;

    return false;
}
} // namespace

juce::String cleanName (const juce::String& typed, const juce::String& extension)
{
    auto name = typed.trim();

    if (extension.isNotEmpty() && name.endsWithIgnoreCase (extension))
        name = name.dropLastCharacters (extension.length()).trim();

    name = juce::File::createLegalFileName (name).trim();

    while (name.startsWithChar ('.'))
        name = name.substring (1).trim();

    while (name.endsWithChar ('.'))
        name = name.dropLastCharacters (1).trim();

    if (name.length() > maxNameLength)
        name = name.substring (0, maxNameLength).trim();

    if (isReservedWindowsName (name))
        return {};

    return name;
}

std::vector<juce::File> listFiles (const juce::File& folder, const juce::String& extension)
{
    std::vector<juce::File> result;

    if (! folder.isDirectory())
        return result;

    const auto found = folder.findChildFiles (juce::File::findFiles | juce::File::ignoreHiddenFiles, false, "*" + extension);

    for (const auto& f : found)
        result.push_back (f);

    std::sort (result.begin(), result.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFileName().compareIgnoreCase (b.getFileName()) < 0;
    });

    return result;
}
} // namespace ts9::namedfiles
