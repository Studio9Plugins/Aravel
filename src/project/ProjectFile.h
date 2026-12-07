#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "project/Project.h"

namespace ts9
{
/** The song (project) folder: saving and loading. A song is a folder with

        <Name>.aravel   the edit list (versioned JSON), named like the folder: tempo, markers, tracks, clips, takes
        <Name>.aravel.bak the version before the last save
        <Name>.autosave.aravel the autosave (see saveAutosave)
        audio/          the recorded WAV files (take-.../, merge-.../)

    The audio files are never changed or deleted by saving. Clip files inside the project folder are stored relative to
    it (with "/"), so the folder can be moved or copied as a whole; files elsewhere are stored with their full path.
    The undo history is not saved. Whether Main is shown, and where Main plays to, are app settings (not in the file). */
namespace projectfile
{
constexpr int formatVersion = 1;   // the "model" field is optional (a file without it is a Model 12 project)
inline constexpr const char* songFileExtension = ".aravel";            // the content is JSON; earlier .json song files are not read
inline constexpr const char* autosaveSuffix = ".autosave.aravel";
inline constexpr const char* damagedSuffix = ".damaged.aravel";
inline constexpr const char* audioFolderName = "audio";

/** <folder>/<folder name>.aravel. When that file is missing (the folder was renamed outside the app) and the folder
    holds exactly one other .aravel file (not an autosave or a damaged copy), that file is returned instead; a save
    then writes the right name and removes the old one. */
juce::File getProjectFile (const juce::File& folder);
juce::File getAudioFolder (const juce::File& folder);
/** <folder>/<folder name>.autosave.aravel */
juce::File getAutosaveFile (const juce::File& folder);

/** True when the folder holds a song file (see getProjectFile). */
bool isProjectFolder (const juce::File& folder);

/** The project as the text of the song file. `sampleRate` is the rate that the clip positions are in. */
juce::String toJsonString (const Project&, const juce::File& folder, double sampleRate);

/** A number that changes whenever anything that is saved changes (used for the "unsaved changes" mark). */
juce::int64 fingerprint (const Project&, const juce::File& folder);

struct LoadResult
{
    bool ok = false;
    juce::String error;                    // when !ok: what is wrong, in words for the user
    double sampleRate = 0.0;               // the rate of the clip positions (0 = not stored)
    int skippedClips = 0;                  // clips or takes with invalid data that were left out
    std::vector<juce::File> missingFiles;  // audio files that do not exist (the clips are kept)
};

/** Reads the text of a song file into `out` (a fresh Project). Invalid values are replaced by defaults, so a file that was
    edited by hand cannot put the project in a state that the editor cannot handle. */
LoadResult fromJsonString (const juce::String& text, const juce::File& folder, Project& out);

/** Writes <Name>.aravel (and the audio folder). The previous file is kept as <Name>.aravel.bak. A successful save
    also deletes the autosave file: the saved project is the newest state again. */
bool save (const Project&, const juce::File& folder, double sampleRate, juce::String& error);

LoadResult load (const juce::File& folder, Project& out);

/** Autosave: the same content as the song file, written to <Name>.autosave.aravel next to it. The song file itself is
    only ever written by an explicit save, so the autosave can offer to recover work after a crash without
    replacing what the user saved. */
bool saveAutosave (const Project&, const juce::File& folder, double sampleRate, juce::String& error);
LoadResult loadAutosave (const juce::File& folder, Project& out);
void discardAutosave (const juce::File& folder);

/** True when there is an autosave that can be read and that differs from the saved project. */
bool hasRecoverableAutosave (const juce::File& folder);

/** What the Project settings page shows about a project. */
struct Summary
{
    int clips = 0;               // clips on the comp lanes of all tracks
    int takes = 0;               // takes of all tracks
    int audioFiles = 0;          // .wav files in the project's audio folder (and below)
    juce::int64 audioBytes = 0;  // their total size
};
Summary summarize (const Project&, const juce::File& folder);

/** Clean Unused Files: the .wav files in the project's audio folder (and below) that no clip and no take of the
    project uses, sorted by path. Files outside the audio folder and files that are not .wav are never listed. */
struct UnusedFiles
{
    std::vector<juce::File> files;
    juce::int64 bytes = 0;
};
UnusedFiles findUnusedFiles (const Project&, const juce::File& folder);

struct CleanResult
{
    int deleted = 0;
    int failed = 0;              // could not be deleted, or were not allowed to be (outside the audio folder, not .wav)
    juce::int64 bytesFreed = 0;
};

/** Deletes the given files for good (only .wav files inside the project's audio folder) and removes the folders in
    the audio folder that are left empty. */
CleanResult deleteUnusedFiles (const std::vector<juce::File>& files, const juce::File& folder);

/** Renaming a project means renaming its folder. Returns an error text, or an empty string when `name` is fine:
    not empty, no characters that are illegal in file names, no leading or trailing dot, and no other file or folder
    with that name next to the project. The project's own name is always fine. */
juce::String validateProjectName (const juce::String& name, const juce::File& currentFolder);

/** Renames the project folder to `newName` (validated as above). `renamed` is the new folder. */
bool renameFolder (const juce::File& from, const juce::String& newName, juce::File& renamed, juce::String& error);

/** Makes the folder, its audio folder and an empty song file for a mixer model (fixed from now on). */
bool createEmptyProject (const juce::File& folder, Model model, juce::String& error);

/** Clip and take files inside oldFolder now point to the same place inside newFolder. */
void relocateFiles (Project&, const juce::File& oldFolder, const juce::File& newFolder);

/** Copies (keepOriginal) or moves the whole project folder. `to` must not exist. A move is a rename when possible,
    otherwise a copy followed by deleting the original. */
bool relocateFolder (const juce::File& from, const juce::File& to, bool keepOriginal, juce::String& error);
} // namespace projectfile
} // namespace ts9
