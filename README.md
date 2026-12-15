# Aravel

By Studio9.

> **Aravel by Studio9 - multitrack recorder for TASCAM Model 12/16/24.** 

A deliberately small, DAW-less multitrack recorder and editor for the **TASCAM Model 12/16/24**.

Aravel records the mixer's USB channels to tracks, plays them back into the mixer's channel strips, and (planned) can follow the unit's own transport. It is meant as an improved, extended take on the onboard SD card recorder, without the setup of a full DAW.

> **Status: version 0.3.3 Beta.** (0.3.3: the setup check (audio ping test) first shows a warning with Ready and Cancel buttons: make sure the mixer is set up as in the Quick Start Guide, a loud ping is sent to all channels and a wrong setup may damage speakers or hearing; Cancel sends nothing, Run again asks again. 0.3.2: the transport (buttons, clock, bars, BPM, time signature) moved 220 px to the right, and a new **All Channel Strips** switch (same picture as the track's Channel Strip switch, on by default) sits where the transport started: off bypasses the Channel Strip of every track (playback, monitoring and the Main export), on gives every track its own Channel Strip setting back; the tracks' own switches are not changed, the selected track's switch shows off and is locked meanwhile; the choice is not saved with the song. 0.3.1: the Export Main Mix window no longer reports a missing START flag (the START flag always exists, at 0:00 until moved), a Real time export now plays Main through its USB output while it renders (the other tracks are silenced for the export and play normally afterwards; Offline is silent), and the selected track is much easier to see (lighter blue header and lane, orange bar at the left edge). 0.3.0: **File > Export Main Mix...** renders the Main track as a stereo WAV song mixdown, see [Export Main Mix](#export-main-mix). 0.2.0: a take can be renamed (double-click its name in the Takes block, Enter saves, Escape cancels); a clip can be locked or unlocked from its right-click menu: a locked clip is shown in a red shade and cannot be moved, trimmed, faded, split, merged or deleted, a comp skips it, its take cannot be deleted, and a copy of it (copy, paste, duplicate, Ctrl-drag) is unlocked; locked clips are saved with the song. 0.1.14: 0.1.14: a clip can be dragged from one track to another: it moves (the clip is only reassigned), or with Ctrl held it is copied and the copy is a new take of the destination track; a mono clip on a stereo track and a stereo clip on a mono track ask first; one Undo reverses both tracks. 0.1.13: the ruler shows the time under each bar number (HH:mm.ss zoomed out, mm.ss.mmm with milliseconds zoomed in from 100% zoom; left out where the bars are too close), the START and END flags show their time, and a time flag follows the playhead; deleting a take lane also deletes the clips on the track that play that take (Undo brings both back); lower CPU use: Tape Saturation has a cheap path for quiet signals (idle inputs), the track gains use whole-block operations when they are not moving, and denormal numbers are flushed in the audio callback. 0.1.12: the Punch button moved to the header toolbar (left of Snap, with PunchOn / PunchOff pictures) and a new Loop button (LoopOn / LoopOff) records the punch region again and again until the take limit; new Options menu (Punch, Loop) right of Edit; the tracks panel shows the word PUNCH where the button was. 0.1.11: the Channel Strip panel shows the preset of the selected track ("Preset: Vocals", "Preset: None" for a song that was just opened); zoomed in, the lane grid also shows 1/2 and 1/4 beat lines; the top-left corner of the tracks panel says SONG; CI: macOS build for 10.13 and later (Intel), the macOS .dmg is delivered inside a .zip, the Linux package is a .zip. 0.1.10: File > Song Templates saves and loads the channel strip settings and the track names of all tracks (`Documents/Aravel/Templates/<Name>.template`); the Presets button sits to the right of the CHANNEL STRIP heading; every second track lane has a hint of yellow; the Settings screen and the setup check no longer complain that the device is "not a Model 12" (all Model mixers use the driver "Model Mixer ASIO"). 0.1.9: channel strip user presets: a Presets button under the Channel Strip switch and File > Channel Strip Presets save, load and delete presets in `Documents/Aravel/Presets/` (`<Name>.preset`, JSON); saving over an existing preset asks first, and a damaged, foreign or newer-format preset file is refused with an explanation. 0.1.8: the song file is now `<Name>.aravel` (still JSON inside; autosave `<Name>.autosave.aravel`, backup `<Name>.aravel.bak`; earlier `.json` songs are not opened); the logo reads "ARAVEL - MTR by Studio9"; smaller Channel Strip switches and 1 px module outlines; the Settings device page no longer overlaps. 0.1.7: new Duplicate Clip toolbar button (between Paste and Delete); each Channel Strip module sits in a rounded orange outline; the enable checkboxes are now picture switches (ToggleOn / ToggleOff) with the text to the right; names: Channel Strip (was Bypass all), Track Gain, Phase, High Pass (gate detector), EQ, Low Cut (EQ high-pass). 0.1.6: the header toolbar is Undo | Redo | Snap on/off | Grid size | Copy | Paste | Duplicate | Delete | Split | Merge | Zoom in | Zoom out | Zoom fit, with a vertical bar between the groups; Copy, Paste and the three Zoom buttons are new pictures buttons (the zoom buttons moved from the bottom of the track headers; the zoom percentage stays there); the Takes block is lighter than the track and indented. 0.1.5: in the track headers the level meter sits under the track name (more room for a long name); the track height button, the Takes button (picture plus the take count as N/16) and the Use Take / Delete Take buttons show pictures with tooltips instead of text. 0.1.4: the header toolbar is Snap on/off | Snap grid | Split | Merge | Delete | Undo | Redo; the buttons show pictures with tooltips instead of text, and Snap on/off is a toggle button (SnapOn / SnapOff picture) instead of a checkbox. 0.1.1: the window opens at 1200 x 700; the EQ frequency boxes show one unit; the Snap value is active at start, with a Snap checkbox and the N key; R starts recording. Beta label: CI builds for Linux, Windows and macOS added; no feature changes since 0.0.39.) A working recorder and editor prototype: it records armed tracks to disk (crash-safe, with a live waveform), plays clips back to the mixer, and edits clips (move, trim, split, copy, paste, duplicate, fades, delete, undo/redo). Recording now follows the Model 12's real channel format (6 mono, 2 stereo pairs, Main); projects are saved in a project folder (0.0.21); the five channel strip modules, Tape Saturation (0.0.32), Gain (0.0.33: Clip Gain and Phase Invert), Gate/Expander (0.0.34), Compressor (0.0.35, gain reduction meters and a scrolling strip panel in 0.0.36) the 5 Band EQ (0.0.37) and the Limiter (0.0.38), are in, which completes the channel strip modules; the other strip modules and sync are still to come. See the [roadmap](#roadmap).

## Goals

- Record and play back on tracks over USB, with no DAW to configure.
- Edit clips easily: trim, split, delete, copy, paste, duplicate and move, with snap to a bar/beat grid and undo/redo.
- Support takes and comping per track.
- Give each track a simple channel strip with a bypass on every module.
- Run on Linux, macOS and Windows. Free software under the GNU GPL version 3 (see [License](#license)).

## Supported device

Aravel supports the **TASCAM Model 12, Model 16 and Model 24** (since 0.0.27). The **first start** asks which model you record with (or lets you open an existing project). **File > New Project** asks for the model (12, 16 or 24, the last one used is the default) and creates the project with that model's mono and stereo tracks. **The model is fixed when the project is created**: the Project settings page shows it read-only, Save As keeps it, and opening a project of another model switches the tracks and the audio engine to that model. A project file without a model field (all earlier projects) is a Model 12 project. 

**Track layouts per model** (USB record channels / returns):

| Model | Mono tracks | Stereo tracks | Main (stereo) | USB record | USB returns |
|---|---|---|---|---|---|
| 12 | 1-6 | 7/8, 9/10 | 11/12 | 12 | 10 |
| 16 | 1-8 | 9/10, 11/12, 13/14 | 15/16 | 16 | 14 |
| 24 | 1-12 | 13/14, 15/16, 17/18, 19/20, 21/22 | 23/24 | 24 | 22 |

The Main bus is recorded but has no return channel of its own.

**Audio interfaces with fewer channels (since 0.0.28).** If the connected audio interface has fewer USB inputs and outputs than the project's model, the app simply uses the available channels for the first tracks and **disables the remaining tracks** (they cannot be armed, recorded or played; their clips stay in the project), and shows a message saying how many channels the interface offers and which tracks are disabled. For example a basic 8-in/8-out interface gives tracks 1 to 6 and the stereo track 7/8 on a Model 12 project; track 9/10 and Main 11/12 are disabled. A disabled track is dimmed ("Off: the audio device has no USB channel ..."), cannot be armed, recorded, muted or soloed; the header shows how many tracks are off. A Main output pair that the interface does not have is ignored (Main then has no USB output). The tracks come back as soon as a device with enough channels is selected.

The tracks follow the mixer's own channel format (Model 12 shown; the other models are in the table above):

| Track | Format | USB in | USB out |
|-------|--------|--------|---------|
| 1 to 6 | mono | 1 to 6 | 1 to 6 |
| 7/8 | stereo (linked pair) | 7/8 | 7/8 |
| 9/10 | stereo (linked pair) | 9/10 | 9/10 |
| Main 11/12 | stereo | 11/12 | none |

- The **Main** track records the mixer's main mix when it is armed. It has no USB output by default, so it is not played back. A **Main USB output** option (None by default, then each stereo pair of the model: 7/8 or 9/10 on the Model 12, 9/10, 11/12 or 13/14 on the Model 16, 13/14 to 21/22 on the Model 24; remembered per model) lets you listen to Main on one of the mixer's stereo channels: Main then plays to that pair after its channel strip, the track normally on that pair is switched off, and Main's Mute and Solo become active like any track's. Main has its own channel strip, which is also used when the Main track is exported.
- Stereo tracks (7/8, 9/10 and Main 11/12) are left/right in that order.
- The Main track can be shown or hidden (shown by default). A hidden Main track is never recorded.
- A stereo track is one stereo WAV file and one clip. Its two channels are always edited together.
- USB audio is 12 in / 10 out. The sample rate follows the device (44.1 or 48 kHz).

> Since 0.0.11 the app shows these nine tracks and records them (a stereo track is recorded as one stereo WAV file). Stereo tracks play back to USB outputs 7/8 and 9/10 and draw their left channel above the right one.

## Features

**Working now**

- **Project tab (Settings):** the project **name** with a **Rename** button (renames the project folder; the project is saved first and reopened from its new place, so the undo history starts again; names with characters that are illegal in file names, or that exist next to the project, are refused with a message), the **location** with a **Show folder** button, the **tempo and time signature** (the same editor as the footer's double-click), and read-only information: the sample rate of the recordings, the number of takes and clips, and the number and size of the audio files.
- **Clean Unused Files (File menu):** lists the `.wav` files in the project's `audio/` folder that no clip and no take uses (deleted clips, deleted takes, the sources of a merge ...) and, after you confirm, deletes them for good (this cannot be undone) and removes the take folders that become empty. Deleting a clip never deletes its file by itself. The project is saved first if it has unsaved changes (so the saved project never needs a deleted file), and the undo history is cleared (it could bring back a clip whose file is gone). Only `.wav` files inside the project's audio folder are ever touched; files elsewhere and other file types are left alone. Not available while recording.
- **Autosave (File > Autosave):** Off, every minute, 2 (default), 5 or 10 minutes. While there are unsaved changes, a copy of the song is written to `<Name>.autosave.aravel` in the song folder once the interval has passed (it starts with the first change after a save). The song file `<Name>.aravel` is only ever written by Save, so an autosave never replaces what you saved. Not while recording. Save, "Don't save" and undoing back to the saved state delete the autosave file. If the app closed unexpectedly, the next time the project is opened it asks "Recover unsaved changes?": Recover loads the autosaved state (shown as changed, press Save to keep it), Discard deletes it. The interval is an app setting, not part of the project.
- **Projects (File menu):** a project (a "song") is a folder with a JSON file of the same name and an `audio/` folder: `Documents/Aravel/Song/Let It Be/Let It Be.aravel`. **New Project**, **Open Project**, **Save**, **Save As** and **Show Project Folder** are in the File menu (native menu on macOS, a menu bar at the top of the window elsewhere); `Ctrl+N`, `Ctrl+O`, `Ctrl+S`, `Ctrl+Shift+S` (`Cmd` on macOS). The window title shows the project name, with a `*` when there are unsaved changes (undoing back to the saved state clears it). Closing the app, or opening or creating another project, asks "Save changes?" (Save / Don't save / Cancel). Saved: tempo and time signature, song and punch markers, track names, arm/mute/solo, track heights, clips with fades, takes (and the comp lane). Not saved: the undo history, the zoom and scroll position, and the app settings (device, Main shown, Main output ...), which stay in the app's own settings file. At the first start the app opens an empty project called "Untitled" in `Documents/Aravel/Song/Untitled/`; the next starts open the project of the last run. **Save As** on "Untitled" moves it to the name you choose (no "Untitled" is left behind); Save As on any other project makes a full copy, audio included, and opens the copy. Recordings and Merge Clips write into the project's `audio/` folder. When a project is opened, audio files that are missing are listed (the clips stay and play silence until the files are back), and a warning appears if the project's sample rate differs from the device's. The song file is written safely and the previous version is kept as `<Name>.aravel.bak`. If you rename a song folder in your file manager, the one `.aravel` file in it is still found, and the next save gives it the right name.
- Settings window (header "Settings" button): audio device, driver, sample rate, buffer size and channels (JUCE's device selector), where Main plays to, latency compensation, a **Project** tab, a Recording tab (pre-roll) and the Interface tab (Main track shown, meters). The choices are kept between runs; on the first run the Model 12 is picked if it is connected (ASIO first).
- Setup check (Settings > Run setup check): a short test pulse is played on each of the 10 USB outputs in turn and recorded back from Main 11/12. It checks the device (is it the Model 12, 12 in / 10 out active, 44.1 or 48 kHz / 24-bit), tells you for each track whether the pulse arrived ("No signal: set channel N MODE to PC", "Low level: check channel N fader and pan"), measures the round-trip latency and can copy the report. For the test, put the channels in PC mode, with the faders up and Main on.
- Takes and comping: every recording pass on a track is a **take** (up to 16 per track; recording is refused when a track is full, delete one first). A new take also goes on top of the track's own lane (the **comp lane**, which is what plays), crossfaded with what was there. The **Takes N** button in the track header shows the take lanes under the track, newest last. To comp, drag across a take lane: that range of the take replaces the comp lane over the same range (cut with a crossfade of at least 10 ms at each end). Every take lane has a **Use Take** button (the whole take replaces the comp lane over its length) and a **Delete Take** button; double-clicking a take lane also uses the whole take. A bar along the top of a take lane shows where the comp lane uses it. Deleting a take keeps the audio file, and comp clips made from it keep playing. All of it can be undone.
- **Merge Clips** (header button, Merge picture): joins all the clips of the selected track into one new WAV file, rendered as they play (fades, crossfades, later clips on top, a mono clip on a stereo track as dual mono). The track then holds that one clip, which is also kept as a new take.
- **Song markers:** "Set Start" and "Set End" (above the track headers) put the song start and end markers at the playhead, and the markers can be dragged on the ruler (right-click a marker to clear it). Rewind goes to the song start, and the playhead stops at the song end marker, also while recording (the take is closed and saved). The lanes outside the song are dimmed.
- **Horizontal zoom:** the zoom in / zoom out / zoom fit buttons in the header toolbar, **Ctrl+wheel** (zooms around the mouse), or the `-` and `+` keys; the percentage is shown between the buttons (100% = 30 pixels per second). The buttons keep the playhead where it is on the screen. **Fit** shows the song (start to end marker) when an end marker is set, otherwise everything recorded so far. Zoomed out, the bar marks thin out (every 2nd, 4th ... bar); zoomed in, beat lines appear in the lanes.
- **BPM and time signature:** double-click the tempo in the footer to change them (BPM 20 to 300, time signature from 1/2 to 16/16). Clips, markers and the punch marks stay in place in time: only the bar ruler, the grid lines, the snap grid and the pre-roll (which is counted in bars) follow the new tempo. Not while recording.
- **Punch in/out:** **IN** and **OUT** (second row above the track headers) put the punch marks at the playhead, **CLR** clears both marks, and the red IN / OUT flags on the ruler can be dragged (right-click clears one). When both are set, punch recording is on (the **Punch** button in the header toolbar, to the left of Snap, and Options > Punch switch it off and on; the word PUNCH above the IN / OUT / CLR buttons is only a label). Arm the tracks and press Record: the playback plays in and the armed tracks record **only between the marks**, exactly from the punch-in sample to the punch-out sample. You can put the playhead anywhere before the punch-in first (a longer or shorter lead-in); if it is at or after the punch-in, Record starts from the **pre-roll** position. The armed tracks are heard (what is already on them) until the punch-in, and again after the punch-out. At the punch-out the recording stops and the playhead goes back to the pre-roll position, ready for the next go. The pre-roll is 2 bars by default (None, 1, 2, 4 or 8 bars in Settings > Recording, in bars of the project tempo). The punch recording is a new take and goes on the comp lane like any other.
- **Loop (punch region):** the **Loop** button right of the Punch button (and Options > Loop) is only available while Punch is on (turning Punch off turns Loop off). With Loop on, when the punch-out is reached the next take starts at once from the pre-roll position, so the pre-roll and the punch region play and record again and again, one new take per pass. It stops by itself when a track that is being recorded has the maximum number of takes (the message says which track), or when you press Stop. Without Loop, Punch works as before (one take, then the playhead returns to the pre-roll position). Loop is not saved in the song: it is off when a song is opened.
- Record safety: a level meter with a clip indicator in every track header: while a track is armed it shows the **input** level (so you can set the gain on the mixer, also before recording), and otherwise the **playback** level after the channel strip (so you can set the strip gain); click the red indicator to clear it, and a disk meter in the footer ("Disk: 2 h 14 min left (3 channels)", orange under 10 minutes, red under 2 minutes). Recording is refused with under a minute of disk left, and a take is stopped and saved when under 15 seconds are left. While a track is recording, its Rec, Mute and Solo buttons are locked. The meters and clip indicators can be switched off in Settings > Interface.
- Latency compensation: with Auto, a recorded take is shifted by the measured round-trip latency so it lines up with the playback; with Manual you type the value in milliseconds.
- Multitrack recording of the armed tracks, crash-safe (the WAV headers are updated about once a second), with the clip and its waveform drawn live while recording.
- Nine tracks in the Model 12's format. The Main track can be shown or hidden (Settings > Interface). It is shown by default, and a hidden Main is never recorded.
- Playback of clips to the mixer's USB outputs (mono on 1 to 6, stereo on 7/8 and 9/10), with mute and solo. Main plays only when it is given a USB output (Settings > Device & audio).
- Clips can go on any track. A mono clip pasted onto a stereo track plays the same audio on both channels (dual mono); a stereo clip pasted onto a mono track plays the mix of its two channels. The audio files are never changed.
- While a track is recording, its Rec, Mute and Solo buttons are locked until the recording stops.
- Clips with waveforms, horizontal and vertical scrolling, the playhead follows while playing.
- Click or drag the ruler to move the playhead. Hold the fast-rewind / fast-forward buttons to move it at 2x speed.
- Clip editing: select, move (snap to Off, Bar, Beat, 1/2 beat or 1/4 beat), trim by dragging an edge, split at the playhead, copy, paste (at the playhead, on the selected track), duplicate, delete (the WAV file is kept), undo and redo.
- Clip fades: every clip has its own fade-in and fade-out. Select the clip and drag the square handles at its top corners, or right-click the clip for presets (None, 10 ms, 50 ms, 100 ms, 250 ms, 500 ms, 1 s) and "Clear fades".
- Crossfades: where a later clip overlaps an earlier one, it crossfades in and out over at least 10 ms (equal power). A longer fade-in or fade-out on that clip makes the crossfade longer. Clips that only touch, such as the two halves of a split, are not changed.

**Next (v1)**

- Mix capture: record the Main track (11/12) while playing back.
- Setup check: a pulse test per track that spots silent tracks or the wrong USB audio mode, plus automatic latency compensation.
- Record safety: disk-space and time-remaining meters, clip indicators and a record-safe lock per track.
- Export: stereo mix, and per-track stems with or without strip processing.
- Channel Strip switch off = bypass all, for A/B comparison.

**Later (v1.x)**

- Copy strip settings to other tracks.
- Named markers with jump-to.
- Take rating and renaming, and flatten comp to a single clip.
- Repeat clip x N on the bar grid.
- Project notes.
- Import WAV by drag-and-drop.

**Not planned (to protect the limits)**

Plugin hosting, automation, pitch or time-stretch, MIDI tracks, a full mixer view with faders, click or count-in (the mixer handles those), and support for other TASCAM models.

## Design principles

Aravel keeps its limits on purpose, to keep the creative process going:

- The tracks are the mixer's channels: mono tracks, stereo pairs and the Main mix, nothing more.
- No plugin hosting (no VST).
- No automation and no tempo map: one project BPM and time signature.
- A capped number of takes per track.
- Fixed channel strip order.

### Channel strip

Playback signal order, per track:

`Tape Saturation -> Gain -> Gate/Expander -> Compressor -> EQ -> Soft Clip Limiter`

- The first five modules can each be enabled or disabled. The strip also has one "Channel Strip" switch (off = bypass all).
- **Presets:** below the Channel Strip switch the panel shows the preset of the selected track ("Preset: None" until one is loaded or saved; it is not stored in the song). The **Presets** button to the right of the CHANNEL STRIP heading (and File > Channel Strip Presets) saves the settings of the shown track's strip as a preset, loads a saved preset into it, deletes a preset, or opens the presets folder. Presets are text files named `<Name>.preset` in `Documents/Aravel/Presets/` (JSON inside), so they can be copied to another computer. Saving under an existing name asks before it replaces the old preset. A preset file that is damaged, was not made by Aravel or comes from a newer version of Aravel is refused with an explanation and changes nothing. The Channel Strip on/off switch is not part of a preset: loading keeps it as it is. Loading a preset cannot be undone with Undo, so save the current settings first if you want to keep them.
- **Song Templates** (File > Song Templates): save the channel strip settings and the names of all tracks of the song as a template, load one into a song, delete one, or open the folder. Templates are text files named `<Name>.template` in `Documents/Aravel/Templates/` (JSON inside). A template is for one mixer model and can only be loaded into a song of the same model. Loading replaces the names and strip settings of all tracks (it asks first, and cannot be undone with Undo); clips, recordings, tempo and the Rec / Mute / Solo state are not touched, and neither is each track's Channel Strip on/off switch. Replacing an existing template, and damaged, foreign or newer-format files, are warned about like presets.
- The strip processes **mono** on tracks 1 to 6 and **stereo** on tracks 7/8 and 9/10. A stereo track has one stereo-linked strip: the gate and compressor share one detector and one gain reduction, so the stereo image does not shift.
- The **Soft Clip Limiter** is the last module. It is always on, has no bypass of its own (only the "Channel Strip" switch bypasses it), and its ceiling is fixed at -1 dBFS. A **Clip** LED lights when the signal reaches the ceiling and goes out 2 seconds after the last time it did.
- Recording is always dry and untouched. Processing applies on playback only.

Only Clip Gain is implemented so far; But has no component exposed to the user. The rest is milestone 5.

## Transport and sync

- **No sync.** The app uses its own transport and the playhead can be moved with the mouse. This is the only mode, and the plan for now.
- **Following the Model 12's transport is dropped for now.** Tests with a MIDI monitor showed: the Mackie/HUI control surface only works in the Model 12's *DAW mode*, and in that mode the unit does not do the 12-in/10-out USB audio the app needs, so it cannot be used. In the normal (audio interface) mode the unit only sends MIDI Timecode, Song Position Pointer and MIDI Clock (on MIDI in/out 2), and only while a song is loaded on its multitrack recorder. That is too limited to build a reliable sync on. It can be reconsidered if a future firmware changes this.
- Do **not** use the Model 12's DAW control mode (MCU/HUI) with this app: it stops the unit returning the 10 USB channels.

## BPM and time signature

BPM and time signature are project settings, edited by double-clicking them in the footer (not built yet). They drive the bar ruler and the snap grid, so clips can be lined up in sync.

## Interface

- **Header:** Snap on/off button (`N`), Snap grid drop-down, Split, Merge, Delete, Undo and Redo picture buttons (each with a tooltip; pictures in `Resources/assets/`), and the device label.
- **Left panel:** the channel strip for the selected track. The panel is resizable within a minimum and maximum width. (A placeholder today.)
- **Track area:** ruler, track headers (name, level meter, REC / MUTE / SOLO and Takes) and audio clips. The area scrolls vertically, and a scroll bar at the bottom scrolls the timeline horizontally.
- **Track height:** each track can expand to 2x its minimum height with the height button at the right of the track name (picture TrackExpand when normal, TrackNormal when expanded).
- **Footer:** transport buttons (rewind, fast-rewind, fast-forward, stop, play, record), time (HH:MM:SS.mmm), bars/beats, BPM, time signature and an info line.

### Mouse and keyboard

| Action | How |
|--------|-----|
| Move the playhead | Click or drag on the ruler |
| Fast-rewind / fast-forward | Hold `<<` / `>>` (2x speed, silent) |
| Play / pause | `Space` (also ends a recording) |
| Select a clip | Click it |
| Move a clip | Drag it (horizontal only, snaps to the grid) |
| Trim a clip | Drag its left or right edge |
| Comp from a take | Drag across a take lane (shown by the **Takes** button); double-click, or the **Use Take** button, for the whole take |
| Move a song marker | Drag its flag on the ruler (right-click clears it) |
| Zoom | zoom buttons (in, out, fit) or `-` / `+` keys, `Ctrl`+wheel |
| Change BPM / time signature | Double-click the tempo in the footer |
| Fade in / fade out | Drag the square handle at the top-left / top-right of the selected clip, or right-click the clip |
| Split at the playhead | `S` or the Split button |
| Delete a clip (the WAV file stays) | `Delete` or `Backspace`, or the Delete button |
| Undo / redo | `Ctrl+Z` / `Ctrl+Shift+Z` or `Ctrl+Y` (`Cmd` on macOS) |
| Scroll the timeline | Scroll bar, `Shift` + wheel, horizontal wheel, or the wheel over the ruler |
| Copy, paste, duplicate | `Ctrl+C`, `Ctrl+V` (at the playhead, on the selected track), `Ctrl+D` (right after the clip) |

## Export Main Mix

File > Export Main Mix... writes the Main track (the clips that play on it, after Main's channel strip) as a stereo WAV file.

- **Checks first:** the Main track must have at least one clip on its main lane whose audio file exists; otherwise a message says what is missing (for example "Use Take" when there are takes but no clip on the lane). Clips whose file is missing are listed as a warning and come out silent.
- **Range:** from the song START flag (always present, 0:00 until moved) to the song END flag. Without an END flag the export ends where the last Main clip ends; the window warns about that and you can still export.
- **Channel Strip:** the window says whether Main's Channel Strip is ENABLED (and which modules run) or DISABLED (the switch is off: the mix is exported unprocessed).
- **Options:** folder and file name (`<song> - Main Mix.wav` is suggested; an existing file asks before it is replaced), Offline (as fast as possible, silent) or Real time (paced to the clock; Main plays through its USB output while it renders, the other tracks are silenced meanwhile and restored afterwards; silent when no Main output is chosen in Settings) render, sample rate 44.1 or 48 kHz (converted with a Kaiser-windowed sinc resampler when it differs from the song's rate), bit depth 16 or 24 (16-bit with TPDF dither, switchable). The options are remembered.
- The file is written under a temporary name and only replaces the target when it is complete; Stop cancels without leaving a file. When it is done the window shows length, peak level and any clipping.
- Not yet: MP3, FLAC and Ogg Vorbis (see HANDOVER.md for the licensing research).

## Input monitoring

The USB output of a track always comes after its channel strip. What goes into the strip depends on the track's **route**, which Aravel switches by itself:

| Route | When | Into the strip | Track meter |
|---|---|---|---|
| Idle | the transport is stopped | the track's USB input | the input (before the strip) |
| Play | the transport plays or records, and this track is not being recorded | the playback of the track's clips | the output (after the strip) |
| Rec | this track is being recorded (also only between punch in and punch out) | the USB input, which also goes to the recorder | the input (before the strip) |

So the strip can be heard live while the app is idle and while a track is recorded, and the playback takes over when the transport plays. The route switches with a short cross-fade (about 5 ms). Main is never monitored (its input is the mixer's own main mix, which would feed back), and a muted or not soloed track is silent. Tracks whose USB channels the audio device does not have are skipped.

**Input monitoring** (Settings > Device) is on by default and switches the pass-through off for all tracks. It is always off while the setup check runs.

How it fits the TASCAM mixers (all models): the analog input, after A/D conversion, always goes to the USB send, whatever the channel's input mode. The USB return then continues down the channel, so the computer acts like an insert point.
- **LIVE:** the input also goes down the channel directly (zero latency, live monitoring). With Aravel's monitoring on you would hear the direct signal and the delayed signal from the computer together: switch input monitoring off, or use PC.
- **PC:** the channel takes the signal from the USB return: you hear the input through Aravel with the USB send/return latency (about the audio buffer twice). Under about 5 ms that is negligible, so a channel strip with no latency of its own can be used for live mixing too.
- **MTR:** the channel takes the SD card recorder; the USB return is not heard.

## Monitor output

To listen somewhere else than the mixer, click the **monitor device** at the top right of the main window (or Settings > Device > Monitor output) and choose one of this computer's outputs: the speakers, a headset, another audio interface. This works on macOS, Windows (the mixer on ASIO, the monitor on Windows Audio) and Linux (ALSA), and can be changed at any time, also while playing or recording: the mixer gets exactly what it got before and is never interrupted.

- The list follows devices that are plugged in and out (on Linux: when the menu is opened). When the chosen device is unplugged the monitor is silent, it never jumps to another device; when the device is back it plays again.
- The monitor has its own level (Settings, -60 to 0 dB, default -6 dB). A mono track plays on both sides, 3 dB down on each, so that it is balanced with the stereo tracks.
- Two devices never run at exactly the same speed. Aravel keeps them in step by resampling the monitor signal (never the mixer's signal or a recording). This adds about two audio buffers of delay: good for listening, not for playing along. Bluetooth headsets add a delay of their own.
- The mixer itself is not in the list, because its own mix would go back into it (feedback). On macOS Aggregate Devices are left out too, as they may contain the mixer.

While there is a monitor, every track header shows a **headphone** (listen) button next to R / M / S:

- The monitor plays **exactly the tracks whose headphone is on**, after their channel strips, whatever their Mute and Solo. So a track can be muted on the mixer and still be heard on the speakers. No headphone on: silence.
- **Main** is on by default. It plays the mixer's **live main mix** (whatever the Input monitoring setting), and its recording while the transport plays, if it has one. The live mix only goes to the monitor output, never back to the mixer. It already contains the other tracks, so use Main alone or the other tracks without it.
- The headphone buttons are saved with the song, like Mute and Solo.

During a real-time export the monitor plays only Main's recording, if Main's headphone is on.

If the mixer's own device has more outputs than the mixer (a macOS Aggregate Device with the mixer **first**), its extra pairs are in the menu as well, for example **Out 11/12** with a Model 12. macOS then keeps the devices in step, with less delay.

## How it works with the mixer

- **Audio:** USB at the device's sample rate (default 48 kHz / 24-bit), with the mixer in its default multi-channel USB mode.
- **Routing:** The mixer owns it. Set each channel's MODE switch to **LIVE** while recording it, and to **PC** to hear the app's playback.
- **Send point:** Leave the MTR/USB SEND POINT setting at **PRE COMP** (default) so recordings stay raw.

## Folders and project format

Everything the app stores for you lives in `Documents/Aravel/`:

```
Documents/Aravel/
  Song/<Name>/<Name>.json     one folder per song (below)
  Presets/<Name>.preset       channel strip presets (JSON text; the folder is created by the first save)
  Templates/<Name>.template   song templates: strip settings and names of all tracks (JSON text; created by the first save)
```

A song (project) is a folder of WAV files (mono and stereo) plus a JSON edit list named like the folder:

```
Let It Be/
  Let It Be.aravel         (versioned: "formatVersion": 1)
  Let It Be.aravel.bak     (the version before the last save)
  Let It Be.autosave.json  (only while there are unsaved, autosaved changes)
  audio/
    take-<date>-<time>/    one folder per recording pass
    merge-<date>-<time>/   Merge Clips results
```

Clip files inside the project folder are stored relative to it, so the folder can be moved or copied as a whole; files elsewhere keep their full path. Editing is non-destructive and supports undo/redo (the history is not saved). Deleting a clip never deletes its WAV file; a "Clean Unused Files" menu option will remove the files nothing uses. A song file from a newer version of the app is refused with a message, and invalid values in a hand-edited file are replaced by safe defaults. Inside `take-...` the files are named `track-01.wav` to `track-06.wav`, `track-07-08.wav`, `track-09-10.wav` and `main-11-12.wav` (Model 16: `track-01.wav` ... `track-08.wav`, `track-09-10.wav` ... `track-13-14.wav`, `main-15-16.wav`; Model 24: `track-01.wav` ... `track-12.wav`, `track-13-14.wav` ... `track-21-22.wav`, `main-23-24.wav`). The song file stores `"model": "model12" | "model16" | "model24"`.

**Coming from an earlier name (TapeStudio9 or Aravel-12):** on the first start the app copies the old `settings.xml` (device, Main output, latency, pre-roll ...) from the settings folder of the earlier name (the newest one found) to the `Aravel` one. Nothing that already exists under the new name is overwritten, and the old settings folder is left in place (delete it when you like). Songs are not moved: all projects so far were test projects (the last-song path in the old settings is dropped).

## Planned stack

- C++ with [JUCE](https://juce.com/) and CMake
- Modules: `engine`, `dsp`, `transport`, `project`, `ui`
- Platforms: Linux, macOS (10.13 High Sierra and later on Intel, 11 Big Sur and later on Apple Silicon), Windows (ASIO, WASAPI and DirectSound drivers)

## Roadmap

1. **Audio engine:** capture and playback (done). The rest of it moved to 1b.
1b. **Setup check, latency and device setup:** audio device selection, USB channel check, pulse test per track, latency compensation (through Main 11/12) (done in 0.0.14); record safety (disk and time-remaining meter, input meters with clip indicators, record-safe lock) done in 0.0.15.
2. **Internal transport:** (done) on-screen transport, ruler click, fast-rewind/forward, Space.
3. **Timeline and clips:** lanes, scroll, snap grid, move, trim, split, delete, undo/redo (done). Copy, paste, duplicate, fades and crossfades, horizontal zoom and BPM editing (done), horizontal zoom, BPM editing.
3b. **Track layout:** the Model 12's real channel format (6 mono, 2 stereo pairs, Main). 0.0.11: data model, stereo capture, old multi-model code removed (done). 0.0.12: stereo playback and waveform drawing (done).
4. **Takes and comping:** take stacks and comp lane, Use/Delete Take buttons, Merge Clips and song markers (done in 0.0.16 and 0.0.17); punch in/out with pre-roll (done in 0.0.18). Loop recording of the punch region is in since 0.1.12.
5b. **Input monitoring:** done in 0.0.31 (see "Input monitoring"). The first idea, a Monitor (M) button on every track, was replaced by automatic routing and one global on/off setting.
5. **Channel strip DSP:** the six modules (including the Soft Clip Limiter), mono and stereo, bypass all.
6. **MIDI transport spike:** done by hand (see "Transport and sync"): only MTC, SPP and Clock arrive in the normal mode, and only with a song loaded on the unit.
7. **Model 12 sync follower:** dropped for now (see "Transport and sync"). The code has an unused placeholder only.
8a. **Rename to Aravel:** done in 0.0.25 (product name "Aravel" by Studio9, tagline at the top; the settings of the earlier names are carried over).
8b. **Model selection (planned; layouts in "Supported device"):** at the first start the app asks the user to choose the model (12, 16 or 24) or to open an existing project; File > New Project asks for the model too. The project is created with that model's mono and stereo tracks, the model is stored in `project.json` and is fixed for the life of the project; the track layout, the capture and playback mapping and the setup check become data-driven per model. With an audio interface that has fewer USB inputs and outputs than the model, the app uses the first tracks that fit and disables the rest (see "Supported device"). Needs the Model 16/24 USB channel layouts.
8. **Projects and export:** project folder with New/Open/Save/Save As, dirty mark and quit confirmation (done in 0.0.21); autosave (done in 0.0.22); Clean Unused Files (done in 0.0.24); still to do: stereo mix and stem export.
9. **Main track (11/12):** mix capture during playback and the mix export.
10. **Release prep:** CI builds, user guide, beta.
11. **v1.x:** (strip presets are in since 0.1.9) markers, take tools, repeat clip, notes, drag-and-drop import.

## Building

Requirements: CMake 3.22 or newer and a C++17 compiler.

JUCE is taken from a local copy when one exists: `~/JUCE` on Linux and macOS, `C:/JUCE` on Windows. Use `-DTS9_JUCE_DIR=<path>` for another location. If no local copy is found, CMake downloads the JUCE tag set by `TS9_JUCE_TAG` (this is what CI uses); turn that off with `-DTS9_FETCH_JUCE=OFF`.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Linux also needs the JUCE development packages:

```
sudo apt-get install libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev \
  libxrender-dev libgl1-mesa-dev
```

Options: `-DTS9_BUILD_APP=OFF` builds only the tests, `-DTS9_BUILD_TESTS=OFF` skips them.

The version number comes from `project(Aravel VERSION ...)` in `CMakeLists.txt`; the release stage ("Beta") comes from `TS9_VERSION_LABEL`. Both are shown in the window title.

## Continuous integration and releases

`.github/workflows/build.yml` builds and tests on Linux (x64), Windows (x64, static runtime) and macOS (universal arm64 + x86_64). Every run keeps the packages as workflow artifacts. Pushing a tag such as `v0.1.0-beta` also creates a GitHub pre-release with the packages: `.zip` (Linux), `.zip` (Windows) and a `.zip` that contains the signed, notarised `.dmg` (macOS).

macOS signing and notarisation need these repository secrets (Settings > Secrets and variables > Actions). Without them the macOS build is still made, as an unsigned `.zip`.

| Secret | Content |
| --- | --- |
| `MACOS_CERTIFICATE_P12_BASE64` | "Developer ID Application" certificate with its private key, exported from Keychain Access as `.p12`, then `base64 -i cert.p12 \| pbcopy` |
| `MACOS_CERTIFICATE_PASSWORD` | the password chosen when exporting the `.p12` |
| `MACOS_SIGNING_IDENTITY` | full certificate name, e.g. `Developer ID Application: Your Name (TEAMID)` |
| `APPLE_ID` | the Apple ID e-mail of the developer account |
| `APPLE_TEAM_ID` | the 10-character Team ID (developer.apple.com > Membership) |
| `APPLE_APP_SPECIFIC_PASSWORD` | an app-specific password made at account.apple.com (Sign-In and Security) |

Hardened-runtime entitlements are in `packaging/macos/Entitlements.plist` (audio input).

**macOS version:** the app is built for macOS 10.13 (High Sierra) and later on Intel Macs; Apple Silicon Macs need macOS 11 (Big Sur) or later anyway, so the arm64 part of the universal app is built for 11.0 (`CMAKE_OSX_DEPLOYMENT_TARGET` is set before `project()` in `CMakeLists.txt` and again in the workflow; a CI step checks both parts with `otool`). CI cannot run the app on an old macOS, so test on an older system when you can. If 10.13 does not build or run, set `CMAKE_OSX_DEPLOYMENT_TARGET` back to `11.0` in `CMakeLists.txt` and the workflow, and change the Intel value in the `otool` check.

**macOS channels:** macOS can open the Model 12 (16, 24) as a 2-channel device; Settings then lists only *Front Left* and *Front Right*. Open Audio MIDI Setup (Applications > Utilities), select the mixer, set its Input and Output format to the multi-channel one and restart Aravel. Settings and the setup check say so when the device offers too few channels.

**Windows ASIO:** the app lists every driver type JUCE finds: ASIO, Windows Audio (shared, exclusive and low-latency) and DirectSound. ASIO needs the Steinberg ASIO SDK, which is included in `third_party/ASIOSDK/` (used under its GPLv3 option, see [License](#license)). CMake finds it by itself on Windows; use `-DTS9_ASIO_SDK_DIR=<folder with common/asio.h>` for another location. The CMake output says `ASIO: enabled` or `ASIO: disabled`. No secrets are needed for ASIO in CI.

## Project layout

```
src/engine/     device profile, audio engine, capture (record) engine, playback engine, WAV writer, setup check, app settings, app paths (names, folders, migration)
src/transport/  Transport interface, internal transport, Model 12 sync placeholder (unused: sync is dropped for now)
src/project/    project and tracks, song folder (`<Name>/<Name>.aravel`), clips, clip editing, clip fades and crossfades, undo history, BPM / time signature / snap maths, waveform peaks
src/dsp/        channel strip (only Clip Gain is implemented so far)
src/ui/         main window, channel strip panel, track area, track rows, waveform cache, splitter
tests/          unit tests (juce::UnitTest)
docs/           startup plan
```

## License

Aravel is free software: you can redistribute it and modify it under the terms of the **GNU General Public License, version 3** (SPDX: `GPL-3.0-only`) as published by the Free Software Foundation. The full text is in the [LICENSE](LICENSE) file. Aravel is distributed in the hope that it will be useful, but **without any warranty**, without even the implied warranty of merchantability or fitness for a particular purpose.

Copyright (C) 2026 Studio9.

**Third-party software**

| Component | Used under | Where |
| --- | --- | --- |
| [JUCE](https://juce.com/) 8 | GNU Affero General Public License v3 (the open-source option of JUCE) | downloaded at build time |
| Steinberg ASIO SDK 2.3 (Windows builds) | GNU General Public License v3 (the open-source option of the dual licence) | `third_party/ASIOSDK/`, with its own `LICENSE.txt` |

GPLv3 and AGPLv3 code may be combined. A program that contains JUCE is therefore also covered by the AGPLv3 terms for the JUCE parts; as the complete source code is public, both are met. If you distribute a build of Aravel, you must also make its source code available under the same terms.

## Trademarks and disclaimer

Aravel is an independent project and is not affiliated with, authorised, sponsored or endorsed by TEAC Corporation, TASCAM, Steinberg, Apple, Microsoft or any other company named here. All product names, trademarks and registered trademarks are the property of their respective owners and are used only to say what the software works with.

- TASCAM is a registered trademark of TEAC Corporation. TASCAM Model 12, Model 16 and Model 24 are product names of TEAC Corporation.
- ASIO is a trademark and software of Steinberg Media Technologies GmbH.
- JUCE is a trademark of Raw Material Software Limited.
- Microsoft, Windows, DirectSound and WASAPI are trademarks of the Microsoft group of companies.
- Apple, macOS, Apple Silicon, Keychain and Developer ID are trademarks of Apple Inc., registered in the U.S. and other countries.
- Intel is a trademark of Intel Corporation or its subsidiaries.
- Linux is the registered trademark of Linus Torvalds in the U.S. and other countries.
- GitHub and GitHub Actions are trademarks of GitHub, Inc.
