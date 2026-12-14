#include "engine/AppPaths.h"

namespace ts9::apppaths
{
static juce::File appDataRoot()   { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory); }
static juce::File documentsRoot() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory); }

juce::File getSettingsFolder()   { return appDataRoot().getChildFile (productName); }
juce::File getSettingsFile()     { return getSettingsFolder().getChildFile ("settings.xml"); }
juce::File getSongsFolder()          { return documentsRoot().getChildFile (productName).getChildFile ("Song"); }
juce::File getPresetsFolder()        { return documentsRoot().getChildFile (productName).getChildFile ("Presets"); }
juce::File getTemplatesFolder()      { return documentsRoot().getChildFile (productName).getChildFile ("Templates"); }
juce::File getExportFolder()          { return documentsRoot().getChildFile (productName).getChildFile ("Export"); }
juce::File getScratchProjectFolder() { return getSongsFolder().getChildFile ("Untitled"); }

MigrationResult migrateLegacyData (const juce::File& appData)
{
    MigrationResult result;

    const auto newSettings = appData.getChildFile (productName).getChildFile ("settings.xml");

    if (newSettings.exists())
        return result;

    for (const char* legacy : legacyProductNames)
    {
        const auto oldSettings = appData.getChildFile (legacy).getChildFile ("settings.xml");

        if (oldSettings.existsAsFile() && newSettings.getParentDirectory().createDirectory().wasOk())
        {
            result.settingsCopied = oldSettings.copyFileTo (newSettings);
            break;
        }
    }

    return result;
}

MigrationResult migrateLegacyData()
{
    return migrateLegacyData (appDataRoot());
}
} // namespace ts9::apppaths
