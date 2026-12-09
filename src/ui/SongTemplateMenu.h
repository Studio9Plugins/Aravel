#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>
#include "project/Project.h"
#include "project/SongTemplate.h"

namespace ts9
{
/** The File > Song Templates menu (no buttons): save the channel strip settings and the track names of all tracks as a
    song template in Documents/Aravel/Templates, load one into the song, delete one, open the folder. See
    project/SongTemplate.h for what a template holds and when it can be loaded.

    The owner shows `createMenu` in a menu and hands the chosen item to `handleMenuResult`. Every question and every
    warning (replace a template, damaged or foreign file, wrong mixer model, delete) is a dialog of this class. */
class SongTemplateMenu
{
public:
    explicit SongTemplateMenu (Project&);

    /** A short message for the status line. */
    std::function<void (const juce::String&)> onStatusMessage;

    /** The names and strips of the tracks were replaced: the owner refreshes the screen and the audio engine. */
    std::function<void()> onApplied;

    /** True while recording: a template is then not loaded (the track rows are made again). */
    std::function<bool()> isRecording;

    /** The menu, built from the files in the templates folder right now. Its item IDs are idBase + 1 ... idBase + 1999. */
    juce::PopupMenu createMenu (int idBase);

    /** Does what the chosen item says (ID relative to the idBase of createMenu; 0 does nothing). */
    void handleMenuResult (int relativeId);

private:
    void askName (const songtemplate::SongTemplate& snapshot, const juce::String& initialName, const juce::String& problem);
    void saveNamed (const songtemplate::SongTemplate& snapshot, const juce::String& typedName);
    void write (const songtemplate::SongTemplate& snapshot, const juce::File& file);
    void loadFile (const juce::File& file);
    void askDelete (const juce::File& file);
    void openFolder();
    void report (const juce::String& message);

    Project& project;
    std::vector<juce::File> menuFiles;     // the templates of the menu that was built last (menu IDs index it)
    juce::String lastName;                 // suggested as the name of the next Save As

    JUCE_DECLARE_WEAK_REFERENCEABLE (SongTemplateMenu)
};
} // namespace ts9
