#include "ui/SongTemplateMenu.h"
#include "engine/AppPaths.h"

namespace ts9
{
namespace
{
enum MenuId { menuSave = 1, menuOpenFolder = 2, menuNothing = 3,
              menuLoadBase = 100,        // 100 ... 299: load template i
              menuDeleteBase = 1000 };   // 1000 ... 1199: delete template i

constexpr int maxTemplatesInMenu = 200;

void showWarning (const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, message);
}

juce::String problemTitle (songtemplate::Problem p)
{
    switch (p)
    {
        case songtemplate::Problem::missing:       return "Template not found";
        case songtemplate::Problem::damaged:       return "Template file is damaged";
        case songtemplate::Problem::notATemplate:  return "Not a matching template";
        case songtemplate::Problem::newerVersion:  return "Template is from a newer Aravel";
        case songtemplate::Problem::none:          break;
    }

    return "Template cannot be loaded";
}
} // namespace

SongTemplateMenu::SongTemplateMenu (Project& p) : project (p) {}

void SongTemplateMenu::report (const juce::String& message)
{
    if (onStatusMessage)
        onStatusMessage (message);
}

juce::PopupMenu SongTemplateMenu::createMenu (int idBase)
{
    juce::PopupMenu menu;
    menu.addItem (idBase + menuSave, "Save Song Template As...");
    menu.addSeparator();

    menuFiles = songtemplate::listTemplates (apppaths::getTemplatesFolder());

    const bool loadAllowed = ! (isRecording && isRecording());
    juce::PopupMenu deleteMenu;
    const int shown = juce::jmin ((int) menuFiles.size(), maxTemplatesInMenu);

    if (shown == 0)
    {
        menu.addItem (idBase + menuNothing, "(no song templates saved yet)", false, false);
    }
    else
    {
        for (int i = 0; i < shown; ++i)
        {
            const auto name = songtemplate::getDisplayName (menuFiles[(size_t) i]);
            menu.addItem (idBase + menuLoadBase + i, name, loadAllowed);
            deleteMenu.addItem (idBase + menuDeleteBase + i, name);
        }

        if ((int) menuFiles.size() > shown)
            menu.addItem (idBase + menuNothing, "... " + juce::String ((int) menuFiles.size() - shown) + " more in the templates folder", false, false);
    }

    menu.addSeparator();
    menu.addSubMenu ("Delete Song Template", deleteMenu, shown > 0);
    menu.addItem (idBase + menuOpenFolder, "Open Templates Folder");
    return menu;
}

void SongTemplateMenu::handleMenuResult (int id)
{
    if (id == menuSave)
    {
        askName (songtemplate::capture (project), lastName, {});
    }
    else if (id == menuOpenFolder)
    {
        openFolder();
    }
    else if (id >= menuLoadBase && id < menuLoadBase + maxTemplatesInMenu)
    {
        const auto index = (size_t) (id - menuLoadBase);

        if (isRecording && isRecording())
            report ("Stop recording before loading a song template");
        else if (index < menuFiles.size())
            loadFile (menuFiles[index]);
    }
    else if (id >= menuDeleteBase && id < menuDeleteBase + maxTemplatesInMenu)
    {
        const auto index = (size_t) (id - menuDeleteBase);

        if (index < menuFiles.size())
            askDelete (menuFiles[index]);
    }
}

/** Step 1 of Save As: the name. `problem` (when not empty) says why the last name could not be used. */
void SongTemplateMenu::askName (const songtemplate::SongTemplate& snapshot, const juce::String& initialName, const juce::String& problem)
{
    juce::String message = "Save the channel strip settings and the names of all " + juce::String ((int) snapshot.tracks.size())
                         + " tracks of this song as a song template in\n" + apppaths::getTemplatesFolder().getFullPathName()
                         + "\n\nThe Channel Strip on/off switches are not stored in a template.";

    if (problem.isNotEmpty())
        message = problem + "\n\n" + message;

    auto* window = new juce::AlertWindow ("Save Song Template", message, problem.isNotEmpty() ? juce::MessageBoxIconType::WarningIcon
                                                                                              : juce::MessageBoxIconType::QuestionIcon);
    window->addTextEditor ("name", initialName, "Template name:");

    if (auto* editor = window->getTextEditor ("name"))
    {
        editor->setInputRestrictions (64);
        editor->selectAll();
    }

    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<juce::AlertWindow> safeWindow (window);

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([self = juce::WeakReference<SongTemplateMenu> (this), safeWindow, snapshot] (int result)
        {
            if (self.get() == nullptr || safeWindow == nullptr || result != 1)
                return;

            self->saveNamed (snapshot, safeWindow->getTextEditorContents ("name"));
        }),
        true);
}

/** Step 2 of Save As: check the name, warn before an existing template is replaced. */
void SongTemplateMenu::saveNamed (const songtemplate::SongTemplate& snapshot, const juce::String& typed)
{
    const auto name = songtemplate::cleanName (typed);

    if (name.isEmpty())
    {
        askName (snapshot, typed, "\"" + typed.trim() + "\" cannot be used as a template name. Please type a name made of letters, "
                                  "digits or spaces (not only dots or characters that file names do not allow).");
        return;
    }

    const auto file = songtemplate::getTemplateFile (apppaths::getTemplatesFolder(), name);

    if (! file.exists())
    {
        write (snapshot, file);
        return;
    }

    auto* window = new juce::AlertWindow ("Replace song template?",
                                          "A song template named \"" + name + "\" already exists.\n\n"
                                          "If you replace it, its saved settings and track names are lost for good.",
                                          juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Replace", 1);
    window->addButton ("Choose another name", 2);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([self = juce::WeakReference<SongTemplateMenu> (this), snapshot, file, name] (int result)
        {
            if (self.get() == nullptr)
                return;

            if (result == 1)
                self->write (snapshot, file);
            else if (result == 2)
                self->askName (snapshot, name, {});
        }),
        true);
}

void SongTemplateMenu::write (const songtemplate::SongTemplate& snapshot, const juce::File& file)
{
    juce::String error;

    if (! songtemplate::save (snapshot, file, error))
    {
        showWarning ("Song template not saved", error);
        return;
    }

    lastName = songtemplate::getDisplayName (file);
    report ("Song template \"" + lastName + "\" saved");
}

/** Reads and checks the file first (every problem is shown at once), then asks before it replaces anything. */
void SongTemplateMenu::loadFile (const juce::File& file)
{
    const auto name = songtemplate::getDisplayName (file);
    const auto result = songtemplate::load (file);

    if (! result.ok)
    {
        showWarning (problemTitle (result.problem),
                     "The song template \"" + name + "\" was not loaded.\n\n" + result.error
                     + "\n\nThe tracks of this song were not changed.");
        return;
    }

    const auto doesNotFit = songtemplate::checkFits (result.tmpl, project);

    if (doesNotFit.isNotEmpty())
    {
        showWarning ("Template does not match this song",
                     "The song template \"" + name + "\" was not loaded.\n\n" + doesNotFit
                     + "\n\nThe tracks of this song were not changed.");
        return;
    }

    auto* window = new juce::AlertWindow ("Load song template?",
                                          "Load the song template \"" + name + "\"?\n\nThe names and the channel strip settings of all "
                                          + juce::String ((int) result.tmpl.tracks.size()) + " tracks of this song are replaced. "
                                          "Clips and recordings are not changed. This cannot be undone with Undo.",
                                          juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Load", 1);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([self = juce::WeakReference<SongTemplateMenu> (this), tmpl = result.tmpl, name] (int choice)
        {
            if (self.get() == nullptr || choice != 1)
                return;

            if (self->isRecording && self->isRecording())
            {
                self->report ("Stop recording before loading a song template");
                return;
            }

            if (! songtemplate::apply (tmpl, self->project))
            {
                showWarning ("Template does not match this song", "The song changed while the question was open; the template was not loaded.");
                return;
            }

            self->lastName = name;

            if (self->onApplied)
                self->onApplied();

            self->report ("Song template \"" + name + "\" loaded");
        }),
        true);
}

void SongTemplateMenu::askDelete (const juce::File& file)
{
    const auto name = songtemplate::getDisplayName (file);

    auto* window = new juce::AlertWindow ("Delete song template?",
                                          "Delete the song template \"" + name + "\"?\n\nThe file is deleted for good. Songs that already use it keep their settings.",
                                          juce::MessageBoxIconType::WarningIcon);
    window->addButton ("Delete", 1);
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([self = juce::WeakReference<SongTemplateMenu> (this), file, name] (int result)
        {
            if (self.get() == nullptr || result != 1)
                return;

            if (! file.existsAsFile())
            {
                showWarning ("Template not found", "The song template \"" + name + "\" does not exist any more.");
                return;
            }

            if (! file.deleteFile())
            {
                showWarning ("Template not deleted", "The template file \"" + file.getFileName() + "\" cannot be deleted (is it write-protected?).");
                return;
            }

            self->report ("Song template \"" + name + "\" deleted");
        }),
        true);
}

void SongTemplateMenu::openFolder()
{
    const auto folder = apppaths::getTemplatesFolder();

    if (! folder.createDirectory().wasOk())
    {
        showWarning ("Templates folder", "The folder \"" + folder.getFullPathName() + "\" cannot be created.");
        return;
    }

    folder.revealToUser();
}
} // namespace ts9
