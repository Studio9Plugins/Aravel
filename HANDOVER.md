# Aravel by Studio9 (was Aravel-12 until 0.0.24, TapeStudio9 until 0.0.19) - Handover after version 0.0.38

Use this file as the first document of the next session. **0.0.20 (the rename) built and passed the tests on Vatche's machine** (he also checked the name "Aravel-12": no close references or conflicts). **0.0.21 (project folder) built and passed the tests on Vatche's machine (after fix1).** **0.0.22 (autosave, punch CLR button) built and passed the tests on Vatche's machine.** **0.0.23 (Project settings page) built and passed the tests on Vatche's machine.** **0.0.24 (Clean Unused Files) built and passed the tests on Vatche's machine.** **0.0.25 (rename to "Aravel") built and passed the tests on Vatche's machine, with 2 issues that 0.0.26 fixes.** **0.0.26 (take-lane buttons fix, song folder layout) was delivered; 0.0.27 (Model 12/16/24 selection, section 1c) built and passed the tests on Vatche's machine; 0.0.28 (fewer-channel interfaces, section 1d) was delivered; 0.0.29 (performance, section 1e) built and tested OK; 0.0.30 (lazy rings, section 1g) built and tested OK; 0.0.31 (input monitoring, section 1f) and 0.0.32 (Tape Saturation, section 1h) were built and tested OK on Vatche's machine; 0.0.33 (Gain, section 1i) was built and tested OK on Vatche's machine; 0.0.34 (Gate/Expander, section 1j) was built and tested OK on Vatche's machine as far as he has said (he moved on to the next module); 0.0.35 (Compressor, section 1k) was built and tested OK on Vatche's machine; 0.0.36 (gain reduction meters, scrolling strip panel, section 1l) was built and tested OK on Vatche's machine; 0.0.37 (5 Band EQ, section 1m) was built and tested OK on Vatche's machine; 0.0.38 (Limiter, section 1n) is delivered but not yet built (nothing is compiled in the sandbox).** NOTE: Vatche deletes all project folders after each version test, so there are **no backwards-compatibility concerns** for project files or folders (do not write migrations for them).

**Before anything else:** the files in the Claude project are still the old **0.0.8** sources. Ask Vatche to upload the current repository (`src/`, `tests/`, `CMakeLists.txt`, `README.md`, this file) to the project, so the code can be read from `/mnt/project/`. Otherwise work from the zips of this session (`Aravel-0.0.26-update.zip` holds only the files changed by 0.0.26, not the whole tree).

## 0. Project instructions (paste into the project)

You are helping Vatche build **Aravel by Studio9** (earlier names: TapeStudio9 until 0.0.19, Aravel-12 until 0.0.24; the product name is now just "Aravel", see section 1a; internal names stay `ts9`), a deliberately small multitrack recorder and editor for the **TASCAM Model 12** mixer today (Linux, macOS, Windows; JUCE/C++, CMake). The plan is to support the **Model 12, 16 and 24** (section 1b). "Aravel-12" means "Plus-12" (Vatche's name; decided at the end of the 0.0.19 session).

Working rules:

- **Do not compile or build code in the sandbox.** Always provide new or updated files for download; Vatche builds locally (JUCE in `~/JUCE` on Linux Mint, `C:/JUCE` on Windows). Every step so far built and passed the tests on his machines, apart from compile errors he reported and I fixed.
- Deliver each code step as a **zip with only the changed and new files in their sub-folders** (unzip over the repo root), named `<Product>-<version>-update.zip`. Bump the version in `CMakeLists.txt` after every step. Update `README.md` and this handover in the same zip. A zip may be cumulative when earlier fixes were not yet confirmed.
- Keep the app's limits: no plugin hosting, no automation, no tempo map, no MIDI tracks, no full mixer view, no click or count-in, no other TASCAM models, **no loop recording (dropped by Vatche)**.
- Vatche knows the Model 12 very well (he runs the RecordingStudio9.com YouTube channel; 40+ videos on the unit). Ask him to confirm hardware behaviour instead of assuming.
- Ask few, focused questions, and not when a sensible default exists. Keep answers concise. End each step with: what changed, known limits, what comes next.
- **Lessons from this session (avoid repeating):**
  1. Check every JUCE class's module. Missing includes/links caused two build breaks: `AudioDeviceSelectorComponent` is in `juce_audio_utils`, `PropertiesFile` is in `juce_data_structures` (the test target links juce_core, juce_data_structures, juce_audio_basics, juce_audio_formats only: logic code must not need other modules).
  2. When patching `tests/TestMain.cpp` with scripts, **never slice between two markers without checking that both markers are in the same struct**. In 0.0.13 a slice silently removed the `ClipFadeTests` struct and the `snapToSamples` test; it was only noticed and restored in 0.0.18. After editing the test file, count `beginTest(` and `struct ...Tests` before and after.
  3. (0.0.21-fix1) Vatche uses **JUCE 9.0.5** (not 8). `juce::PopupMenu::Item` has no `setSecondaryText`: the shortcut text is the member `shortcutKeyDescription`. Parameter or local names that equal a member of `MainComponent` or of `juce::Component` (`title`, `flags` ...) give `-Wshadow` warnings: use other names.
  4. The tests are only built with `-DTS9_BUILD_TESTS=ON` (default OFF). Ask Vatche to confirm that he runs them.

## 1a. DONE in 0.0.25: the product is now called "Aravel" by Studio9

- **Why:** the app is to support the Model 12, 16 and 24 (see 1b), so a "12" in the name did not fit. **Tagline:** "Aravel by Studio9 - multitrack recorder for TASCAM Model 12/16/24" (README, About text, store/website text; the window title is "Aravel v<version>").
- **Vatche's own to-do:** the earlier trademark/domain checks were for "Aravel-12"; search plain "Aravel" again (USPTO, EUIPO, WIPO, app stores, domains, social handles). The earlier quick web search found only a dead 1964 USPTO registration (ARAVEL, Aravel Records, class 9), which is not a legal clearance.
- **What was done (0.0.25):** `CMakeLists.txt`: `project(Aravel ...)`, target `Aravel`, `PRODUCT_NAME "Aravel"`, `BUNDLE_ID "com.studio9.aravel"`; build output is now `build/Aravel_artefacts/<config>/Aravel` (use a fresh build directory: the project/target name changed). `AppPaths`: `productName` = "Aravel"; folders `<appdata>/Aravel/settings.xml` and `Documents/Aravel/Projects/...`; `legacyProductNames` = {"Aravel-12", "TapeStudio9"}. Strings: setup check heading, project file `format` tag ("Aravel project") and its error messages, class `AravelApplication`. Zip names are now `Aravel-<version>-update.zip`. Internal names (`namespace ts9`, `ts9_tests`, `TS9_*`) unchanged.
- **Migration (simplified on purpose, Vatche's note: project folders are deleted after every test):** only `settings.xml` is copied, from the newest earlier name that has one (Aravel-12 wins over TapeStudio9), and only when `<appdata>/Aravel/settings.xml` does not exist; the old folder is left alone. **Projects and `Documents/Aravel-12` are NOT moved** (the earlier plan to move them and to rewrite `lastProjectFolder` was dropped). A stale `lastProjectFolder` in the copied settings is harmless: `openStartupProject()` falls back to a new "Untitled". Vatche can delete the old `Aravel-12` settings and `Documents/Aravel-12` folders by hand.
- **Tests:** `AppPathsTests` rewritten (still 5 tests: names; nothing to migrate; copied from the newest earlier name; second run changes nothing; TapeStudio9 only). `beginTest(` stays 136, structs 19.

## 1c. DONE in 0.0.27: Model 12 / 16 / 24 (built and tested OK)

- **`engine/DeviceProfile`** is now data per model: `enum class Model { model12, model16, model24 }`, `DeviceProfile::get(Model)` (instance with `usbInputs`, `usbOutputs`, `numTracks`, `getTrack(i)`, `mainTrackIndex()`, `getDefaultTrackName`, `getNumMainOutputChoices/getMainOutputChannel/getMainOutputLabel/clampMainOutputChoice`, `getMainLabel()` = "11/12", "15/16", "23/24", `fromKey`). Layouts as in section 1b. `maxUsbInputs` 24, `maxUsbOutputs` 22, `maxTracks` 18.
- **`Project(Model = model12)`**: `getModel()`, `profile()`, `getNumTracks()`. `MainUsbOutput` and `usbOutputChannel()` are gone: `Project::mainOutput` is an int (0 = none, n = the n-th stereo pair of the model). `AppSettings::getMainOutput/setMainOutput(Model, int)` keep it per model (Model 12 keeps the old `mainOutput` key); `getLastModel/setLastModel` = default of the New Project question.
- **Project file:** `"model"` ("model12"/"model16"/"model24"), `formatVersion` stays 1; no field = Model 12; unknown value = refused with a message. `fromJsonString` makes `out` a `Project` of the file's model. `createEmptyProject(folder, model, error)`.
- **Engine:** `AudioEngine::initialise(maxIn, maxOut, profile, saved)` (the device may open up to 24 in / 22 out), `setModel(Model)` (closes and restarts the audio device so capture inputs and playback tracks are laid out again), `getProfile()`. `PlaybackEngine::setProfile()`; `applyMainOutput()` handles any model. `SetupCheck` (`checkDevice`, `buildReport`) and `SetupCheckRunner` take the profile (default arguments keep Model 12), `getNumSteps()` replaces `numSteps`. The first-run device pick accepts "model 12/16/24".
- **UI:** first start asks for the model or an existing project (`askFirstLaunchModel`; scratch "Untitled" is then created with `createScratchProject`); File > New Project asks for the model first (`askModel`); `loadProject` switches the engine model and closes the Settings window when the model changes; Settings: Main output list per model, read-only "Mixer model" row on the Project page, device selector up to 24/22; device pill shows the model.
- **Tests:** `DeviceProfileTests` rewritten for all three models (the old test used a non-existent `numPlayableTracks`; it exists now), new project/model tests (`ProjectTests`, `ProjectFileTests`: model saved/loaded/unknown/no field, `createEmptyProject`), AppSettings per-model Main output and last model, PlaybackEngine profile test. `beginTest (` 138 -> 144, structs 19.
- **Check by hand:** first start dialog; New Project for each model (tracks, Main output list, Settings); open a Model 24 project after a Model 12 one (audio restarts, settings window closes); record on a Model 12 project as before.

## 1n. DONE in 0.0.38: Limiter, the last channel strip module (delivered, not yet built)

Vatche: module on/off like the others; brickwall, hard knee; ceiling choices -6 dBFS, -3 dBFS and -1 dBFS, default -3 dBFS; a gain reduction meter like the Compressor's. (The old plan called it "Soft Clip Limiter" with no switch; this replaces it: it is a hard-knee brickwall limiter with a switch.)

- **DSP (`dsp/Limiter`)**: zero latency, mono or stereo, no allocation. The gain is set from the loudest channel at every sample: `target = ceiling / peak` when the peak is above the ceiling, else 1; **instant attack** (`gain = min (target, released gain)`, so |output| <= ceiling for every sample value, one gain for both channels) and a one-pole release of 60 ms. No look-ahead, so no latency and no delay to compensate. Trade-offs, to tell Vatche if he asks: because the attack is instant, a very sharp peak can leave some distortion (a small click-like gain step); and true (inter-sample) peaks after the DAC can still pass a little over the ceiling. A look-ahead version (for example 1 ms) would sound smoother but adds latency to this track only, which would need delay compensation on the other tracks: not done.
- **In the strip**: last module (after the EQ). Switched off, its gain returns to unity with the same 60 ms release, then it costs nothing. `ChannelStrip` resets it when it becomes active.
- **Default: OFF** in a new track (like the gate and the compressor), ceiling -3 dBFS.
- **Settings**: `StripModule::limiter` (so `numStripModules` is now 6 and `enabled` has six entries; an older file with five entries just keeps the default for the sixth), `limiterCeiling` (index 0, 1, 2 into `limiterCeilingDb` = -6, -3, -1), saved per track as `"limiterCeiling"`, limited to 0..2 on load, in the fingerprint.
- **Meter**: `Limiter::getGainDb()`, `ChannelStrip::getLimiterReductionDb()`, `PlaybackEngine::getLimiterReductionDb(track)`, cleared like the other two; `StripPanel::setReductionMeters (gate, compressor, limiter)`. The meter is horizontal, 0 dB at the right edge to -24 dB at the left (same as the Compressor), value to the right, in a "GR" row just above Ceiling.
- **UI**: under the Limiter switch (after the EQ): the GR row, then **Ceiling**, a three-step slider reading "-6 dBFS", "-3 dBFS", "-1 dBFS" (double-click = -3; typing "-6" also works). Greyed when the module or the strip is off.
- **Tests**: new `LimiterTests` (9 tests: the ceilings and defaults, unchanged below the ceiling, brickwall at all three ceilings, a single sharp peak and the recovery, no latency, stereo link, the meter, in the strip incl. switch-off/Bypass all, the engine meter, file round trip/limits/fingerprint). Structs 25 -> 26. Reasoned on paper and with the meter numbers, not run (nothing is compiled in the sandbox).
- **Check by hand**: switch the Limiter on for a track and play or monitor a loud signal: the GR bar grows, the meter number is about the amount over the ceiling, the output never passes the ceiling (check with the output meter); switch it off: the level comes back within a fraction of a second.
- **The channel strip modules are now complete**: Tape Saturation, Gain, Gate/Expander, Compressor, 5 Band EQ, Limiter. Possible next steps (ask Vatche): presets, an EQ curve display, gain reduction/level meters in the strip, linking strip settings across tracks, the export/mixdown path that uses the strips.

## 1m. DONE in 0.0.37: 5 Band EQ

Vatche: a high-pass at 80 Hz, 12 dB/oct, on/off; low shelf 80-160 Hz; low-mid bell 160 Hz-1.2 kHz; high-mid bell 600 Hz-5.4 kHz; high shelf 4.8-12 kHz; all four sweepable; wide fixed Q of 1.0; IIR filters (lowest latency); gain -12..+12 dB per band. The default frequencies were my choice: **100 Hz, 400 Hz, 2.5 kHz, 8 kHz** (`eqFreqDefaultHz` in `StripSettings.h`); the four gains default to 0 dB.

- **DSP (`dsp/FiveBandEq`)**: zero latency, mono or stereo (channels independent). Trapezoidal (TPT/Cytomic) state-variable filters, double precision: bell, low shelf and high shelf (Q = 1.0 for all, which makes the shelves overshoot by about 0.8 dB at +/-12 dB: say so if Vatche notices; Q 0.707 would be flat), and a 2nd-order Butterworth high-pass (80 Hz, -3 dB there, -12.3 dB at 40 Hz). Frequency (in log) and gain are smoothed over 20 ms in 32-sample sub-blocks; the filters stay clean while moving. A band at exactly 0 dB is skipped, so a flat EQ with the high-pass off leaves the signal bit-exact; the fast path costs nothing. The high-pass switches with a 5 ms crossfade, the whole EQ with a 10 ms crossfade (also when the strip enables it: `ChannelStrip` calls `reset()`, so the EQ fades in).
- **In the strip**: last of the modules so far (after the Compressor); the Soft Clip Limiter is still to come. The EQ is **on by default** in a new track (flat, so inaudible). "Bypass all" is not smoothed (as for the other modules).
- **Settings**: `eqHighPass`, `eqFreqHz[4]`, `eqGainDb[4]` (ranges `eqFreqMinHz/MaxHz`, `eqGainMinDb/MaxDb`); saved per track in `"strip"` as `eqHighPass`, `eqFreqHz0..3`, `eqGainDb0..3`; limited on load; in the fingerprint.
- **UI**: under the 5 Band EQ switch: the "High-pass 80 Hz (12 dB/oct)" box, then for each band a caption (Low shelf, Low-mid bell, High-mid bell, High shelf) with a Freq slider (logarithmic sweep, "120 Hz" or "2.50 kHz", you can type "1.5k") and a Gain slider (-12..+12 dB); all grey out when the module or the strip is off. Double-click: the default frequency, 0 dB.
- **Tests**: new `FiveBandEqTests` (9 tests: flat = untouched, bell gain at its frequency, low shelf, high shelf, high-pass, no latency, stereo, smoothing, in the strip incl. switch off, file round trip/limits/fingerprint). Structs 24 -> 25. Thresholds checked on a Python model of the same filters, not on the C++.
- **Open**: EQ curve display; the Q is fixed by Vatche's request.
- **Next**: the Soft Clip Limiter (last in the strip, no switch of its own in the current plan; ask Vatche for its parameters).

## 1l. DONE in 0.0.36: gain reduction meters, scrolling strip panel, Bypass all on top

Vatche asked for four things before the next module (5 Band EQ):

- **Gain reduction meters** for Gate/Expander (0 to -60 dB) and Compressor (0 to -24 dB): horizontal, 0 dB at the right edge, the bar grows from right to left, the value in dB to the right of the bar ("-12.3 dB", "0.0 dB" when there is none); each sits just above its Threshold slider, in a row labelled "GR". New `ui/GainReductionMeter.h` (instant on a deeper reduction, a short fall back, repaints only when the bar or the one-decimal value changes).
- **Data path**: `GateExpander::getGainDb()` and `Compressor::getReductionDb()` (the makeup gain is not in it); `ChannelStrip` stores them in two atomics at the end of every block (0 when the module is off, the strip is bypassed or not running; `getGateReductionDb()`, `getCompressorReductionDb()`, `clearReductionMeters()`); `PlaybackEngine::getGateReductionDb(track)` / `getCompressorReductionDb(track)` (0 for a bad track); the engine clears a strip's meters in its two "nothing to run" paths (muted/no output, or nothing to play or monitor), so a meter does not freeze at its last value. `MainComponent::timerCallback()` (30 Hz) passes the selected track's two values to `StripPanel::setReductionMeters()`, which shows 0 while the module is off. The meters only move while the strip runs (playing, or monitoring the input).
- **Vertical scroll**: `StripPanel` keeps the heading, the track name and Bypass all fixed at the top; everything else is in a `juce::Viewport` (vertical scroll bar only, 10 px, its width is always reserved; `layoutContent()` returns the needed height, so the EQ will only add its rows there). All sliders have `setScrollWheelEnabled (false)`: the mouse wheel scrolls the panel and never changes a value by accident (a slider is changed by drag, click, double-click to reset, or by typing in its value box). The viewport does not take keyboard focus (Space and the other shortcuts keep working).
- **Bypass all** is now the first control under the track name, above the scrolling modules.
- **Tests**: new `StripMeterTests` (4 tests: gate and compressor readouts, strip meters incl. off/bypass/clear, engine meters incl. bad track and fade-out to 0). Structs 23 -> 24. Not tested (UI): the look of the meter and the scrolling.
- **Check by hand**: select a track, switch on Gate/Expander and Compressor and play or monitor: the GR bars grow from the right, the number is right of the bar, 0.0 dB when idle; make the window low (about 400 px): the strip panel scrolls, Bypass all stays on top; wheel over a slider scrolls the panel; stop the transport: the bars return to 0.
- **Next**: 5 Band EQ, then the Soft Clip Limiter.

## 1k. DONE in 0.0.35: Compressor

Vatche: Threshold, Ratio, Attack, Release and Makeup gain with typical values and defaults (my choice); a smoother RMS detector, program-dependent. Zero latency.

- **Ranges and defaults** (`StripSettings.h`): Threshold -60..0 dB (default -18); Ratio 1..20 :1 (3); Attack 0.1..100 ms (10); Release 10..1000 ms (150); Makeup 0..24 dB (0). Sliders: step 0.1 (release 1), ratio/attack/release with a skew so the low end has room.
- **DSP (`dsp/Compressor`)**: mono or stereo, one gain for both channels. Detector = mean square of the channels, smoothed with a 10 ms one-pole (an RMS reading; so a very short Attack acts about as fast as the detector, not faster; there is no look-ahead). Gain computer with a fixed 6 dB soft knee, reduction = (1 - 1/ratio) x dB over the threshold. Smoothing on the reduction in dB, two stages, output = the larger: fast stage (attack = Attack, release = Release) and slow stage (attack 80 ms, release = 3 x Release). A short burst only moves the fast stage (the gain returns in about the Release time), a sustained passage fills the slow one (about 3 x slower): that is the program-dependent release. Makeup (smoothed 10 ms) is added to the same gain. Cheap while idle: no log/exp below the knee.
- **In the strip**: after the Gate/Expander. Switching it off returns the reduction and the makeup to unity smoothly (about 0.1 s), then costs nothing. "Bypass all" counts as inactive.
- **Default: OFF** in a new track (like the gate): it changes the level.
- **Settings** saved per track in `"strip"`: `compThresholdDb`, `compRatio`, `compAttackMs`, `compReleaseMs`, `compMakeupDb`; limited on load; in the fingerprint.
- **UI**: under the Compressor switch five sliders (Thresh., Ratio, Attack, Release, Makeup); greyed when the module or the strip is off. The strip panel scrolls (since 0.0.36), so more modules fit.
- **Tests**: new `CompressorTests` (11 tests: below threshold, steady compression amount at 4:1, ratio 1:1, makeup, attack, release, program-dependent release, stereo link, silence, switching off, in the strip, file round trip/limits/off by default/fingerprint). Structs 22 -> 23. Thresholds checked on a Python model, not on the C++.
- **Open**: knee and detector time are fixed (no sliders); a gain-reduction meter in the panel; the tone of the compressor (a sidechain high-pass) if Vatche wants it.
- **Next modules**: 5 Band EQ, Soft Clip Limiter.

## 1j. DONE in 0.0.34: Gate/Expander (downward expander)

Vatche: ratio-based downward expander; Ratio has three choices Low / Mid (default) / High; Threshold -60 dB to 0 dB (default -32 dB); an on/off option (default off) for a 120 Hz high-pass on the detector. Zero latency. The ratio values were my choice (not given): **Low 1.5:1, Mid 2:1, High 4:1**; they are the `ratios[]` table in `GateExpander.cpp`.

- **DSP (`dsp/GateExpander`)**, mono or stereo, no allocation: detector = loudest channel (stereo stays linked), optionally through a 2nd-order Butterworth high-pass at 120 Hz (detector only, the audio is never filtered); peak follower with instant attack and 50 ms release; below the threshold the gain in dB is `-(ratio - 1) x (threshold - level)`, at most -80 dB; the gain opens with a 0.25 ms time constant and closes with 15 ms. No look-ahead, so a hard onset after a closed gate is softened for about half a millisecond (first sample of a 0.5 peak after a closed gate comes out at about 0.06, full level after about 60 samples). The envelope starts "open" (1.0) after `reset()`, so a track does not start muted.
- **In the strip**: after Gain, before the future Compressor. Switching it off ramps the gain back to 1 (about 1 ms) and then `process()` returns at once. `ChannelStrip` resets it when it becomes active, and "Bypass all" counts as inactive.
- **Default: OFF** in a new track (`enabled[gateExpander] = false`), because an active gate would cut quiet passages unasked (Tape Saturation and Gain are on). Vatche switches it on per track. A strip that never got settings is still transparent.
- **Settings** (`StripSettings.h`): `gateThresholdDb` (-60..0, default -32), `gateRatio` (0 Low, 1 Mid, 2 High), `gateDetectorHighPass`; saved per track in the `"strip"` object (`gateThresholdDb`, `gateRatio`, `gateDetectorHighPass`), limited on load, in the fingerprint.
- **UI**: under the Gate / Expander switch: Thresh. slider (-60..0 dB, step 0.1, double-click = -32), Ratio slider with three named steps (Low, Mid, High; double-click = Mid), and the "Detector high-pass 120 Hz" checkbox; greyed when the module or the strip is off.
- **Tests**: new `GateExpanderTests` (10 tests: passes above the threshold, expansion amounts for the three ratios, threshold, no latency/onset, detector high-pass, stereo link, silence/short block, switching off, order after the gain, file round trip/limits/off by default/fingerprint). Structs 21 -> 22. Thresholds were checked on a Python model, not on the C++.
- **Open**: attack/release/hold are fixed (not sliders); add them later if Vatche wants.
- **Next modules**: Compressor, 5 Band EQ, Soft Clip Limiter.

## 1i. DONE in 0.0.33: Gain module (Clip Gain + Phase Invert; delivered, not yet built)

Vatche: Clip Gain -12 dB to +12 dB (default 0 dB), a Phase Invert checkbox (off by default), no output trims on the other modules (so no separate level controls will be added to Tape Saturation, Compressor, EQ).

- **DSP** (in `ChannelStrip::process`, after Tape Saturation): one signed gain = `dB -> gain`, negated when Phase Invert is on. A change is a linear ramp over the block (`applyGainRamp`, the last sample reaches the new gain one step later); the first block after `prepare()` (or after "Bypass all") starts at its target. Latency 0. Inverting while playing passes through zero within one block, no click. The gain is limited to -12..+12 dB in the strip and on file load.
- **Settings**: `ChannelStripSettings::clipGainDb` (range constants `clipGainMinDb/MaxDb`), new `phaseInvert`; saved per track as `"clipGainDb"` and `"phaseInvert"` in the `"strip"` object; both are in the fingerprint.
- **UI**: under the Gain switch: a Gain slider (-12..+12 dB, step 0.1, double-click = 0 dB) and a "Phase invert" checkbox; both grey out when the Gain module or the whole strip is off.
- **Tests**: new `GainModuleTests` (7 tests: level from the first sample, range limits, phase invert alone and with gain, ramp, switch and Bypass all, order after Tape Saturation, file round trip/limits/fingerprint). Structs 20 -> 21.
- **Next modules**: Gate/Expander, Compressor, 5 Band EQ, Soft Clip Limiter, each with standard JUCE sliders first.

## 1h. DONE in 0.0.32: Tape Saturation, the first channel strip module (built and tested OK)

Plan (Vatche): strip modules are written one at a time, each delivered as its own version update; every module has zero or the lowest possible latency; first versions use standard JUCE horizontal sliders. Next: Gain (Clip Gain slider), Gate/Expander, Compressor, 5 Band EQ, then the Soft Clip Limiter. Decisions for this module (Vatche): zero latency via an anti-aliased waveshaper (ADAA), no oversampling; sliders Drive and Tone only; tape-like character (asymmetry, HF rounding, subtle low head bump).

- **DSP (`dsp/TapeSaturation`)**: mono or stereo (channels independent), no allocation, no locks. Per sample: drive gain (0 to 24 dB, default 6, smoothed 20 ms) -> waveshaper `tanh(u + 0.2) - tanh(0.2)` with first-order ADAA (antiderivative `logcosh(u + 0.2) - logcosh(0.2) - tanh(0.2) u`, 0 at u = 0; midpoint fallback below an input step of 1e-6; NaN/inf input becomes 0) -> divided by `gain x f'(0)` (quiet signals keep their level, only peaks are rounded; a loud signal gets quieter with more drive, the Gain module sets the level) -> DC blocker 8 Hz -> head bump (RBJ peak, 70 Hz, +1.5 dB, Q 0.7, fixed) -> Tone one-pole low-pass 4 kHz (tone 0) to 20 kHz (tone 1, filter off from 0.995), default tone 0.75. Double-precision states, flushed below 1e-18.
- **Latency 0 samples** (`getLatencySamples()` = 0). ADAA acts as a half-sample delay plus a mild HF roll-off (-3 dB at fs/4). If the highs sound too dull: fixed HF compensation, or 2x oversampling (costs latency).
- **Settings**: new `dsp/StripSettings.h` (plain data: `StripModule`, `ChannelStripSettings` incl. `tapeDriveDb`, `tapeTone`). `TrackInfo::strip` per track; saved as `"strip"` per track in the song file (no `formatVersion` change; missing object = defaults; values limited on load); part of `projectfile::fingerprint` (slider move = unsaved change, autosave). Not in the undo history.
- **Defaults**: Tape Saturation is ON in every track of a new project. A `ChannelStrip` that never got settings is transparent (keeps playback tests and the first 33 ms clean).
- **Audio-thread hand-over**: `ChannelStrip::setSettings` stores atomics; `PlaybackEngine::setStripSettings`; `MainComponent::syncPlaybackState()` (30 Hz) pushes every track's settings. Switching the module on resets its filter memory.
- **UI (`StripPanel`)**: Tape Saturation switch with Drive (0 to 24 dB, double-click = 6) and Tone (0 to 100 %, double-click = 75) sliders; greyed when the module or the whole strip is off. All module switches and Bypass all are now stored (only Tape Saturation and Clip Gain have DSP). `onSettingsChanged` -> MainComponent writes the selected track.
- **Tests**: new `TapeSaturationTests` (12 tests); the clip gain test now switches Tape Saturation off. Thresholds were checked on a Python model of the same algorithm, not on the C++.
- **CPU**: one exp + log1p per sample and channel; measure on a Model 24 with the real modules.
- **Check by hand**: build + tests; move Drive/Tone during playback and monitoring (no clicks); untick Tape Saturation / Bypass all; save and reopen; edit a slider then close ("Save changes?"); stereo track 7/8; 44.1 and 96 kHz.

## 1f. DONE in 0.0.31: input monitoring (automatic routing, delivered, not yet built)

Decision (Vatche): no Monitor (M) button. The route of each track switches by itself and the USB output is always after the channel strip (his draft diagram Aravel_Input_Output_Route.png). One global setting, **Input monitoring** (Settings > Device), on by default (`AppSettings::get/setInputMonitoring`, key `inputMonitoring`; `AudioEngine::setInputMonitoring`).

- **Routes** (`PlaybackEngine::Route`, `getRoute(track)`): Idle (transport stopped): USB in -> strip -> USB out, meter on the input. Play (transport running, track not being captured): playback -> strip -> out, meter on the output (after the strip). Rec (`capture.isChannelCapturing(firstIn)`: also only between punch in and punch out): USB in -> strip -> out (and the input to the recorder), meter on the input. `TrackRow::updateMeter` picks the meter from the route (before: from the arm state).
- **Audio thread:** `PlaybackEngine::process(inputs, numIn, outputs, numOut, n, position, playing, monitoring, capture)` (the old 6-argument form stays as a playback-only overload, used by tests). It runs for every track on every block (no early return when stopped). Per track `playGain` / `monGain` cross-fade the playback and the input over about 5 ms (`rampStep`) before the single strip; with `monitoring` false the gains jump, so the old behaviour is unchanged. Playback that starts from stop or after a mute starts at full level at once (`lastRoute`, `wasAudible`). Mute and solo switch a track off at once. Main (`Track::isMain`) is never monitored (its input is the mixer's own mix: loop). A track without all its USB inputs on the device, or without an output, is skipped. The output meter is only updated on the Play route.
- **Setup check:** `AudioEngine` passes `monitoring = inputMonitoring && loopState == 0`, so it is off during the check.
- **CPU:** the strip now runs on every available track all the time while monitoring is on (it only has Clip Gain now; when the real modules arrive, measure 17 tracks on a Model 24 and add a fast path for a fully bypassed strip). With monitoring off, tracks with nothing to play are skipped as in 0.0.29.
- **Hardware facts from Vatche:** on all models the analog input after A/D always goes to the USB send, whatever the channel mode, and the return continues down the channel (an insert point to and from the PC). LIVE: input also goes down the channel (zero latency, so Aravel's monitoring would double: switch it off or use PC). PC: the channel takes the USB return (hear it with the USB latency; under 5 ms is negligible, so a zero-latency strip can be used for live mixing). MTR: the channel takes the SD card recorder.
- **Tests:** two new playback tests (idle pass-through, fade-in, off, mute, solo, Play route without clips, Rec route when capturing, Main never monitored, interface with fewer inputs).
- **Check by hand:** a Model 12 in PC mode with a mic on a channel: the signal comes back through Aravel with the strip while stopped, while recording, and when it plays (no click at the changes, the meter follows input/output); the toggle in Settings > Device; switch the channel to LIVE to hear the doubling; run the setup check (monitoring must not disturb it).
- **Open:** a fast path for a bypassed strip; whether the monitored signal should be heard on an armed track while the transport plays (today it plays back, as in the diagram); per-track monitoring is not planned.

## 1g. DONE in 0.0.30: lazy playback rings and no clip-list copies (delivered, not yet built)

- `PlaybackEngine::Track::ring` is allocated by the reader thread the first time the track has clips and a USB output (`ringReady`, release/acquire; `readRing` returns "nothing buffered" until then). Never freed before `prepare()`. `ringSeconds` 4.0 -> 2.5 (lookahead 1.5 s + keepBehind). On a Model 24 at 48 kHz the rings were about 17 MB; now only the tracks that have clips take memory (about 0.5 MB per mono channel). `getNumTracksWithRing()` is for tests.
- `Track::clips` is a `shared_ptr<const std::vector<Clip>>`: `setClips` swaps the pointer, `render` takes a reference under `clipLock` and renders from it (no vector copy every 8192 samples).
- Not changed (checked, not worth it): `ClipRenderer::getReader` (the key is a ref-counted string, no allocation); `needsCrossfadeIn/Out` (only evaluated for clips that overlap the block).
- Still open from the review list: 7 capture FIFOs only for armed inputs (about 14 MB for 24 inputs), 8 meters only when shown, 9 undo steps store whole clip lists, 10 reader cache limit, 11 waveform lookup per paint, 12 peak building on load. Also `renderer.clearReaders()` closes the readers of all tracks when one track's clips change.
- **Check by hand:** play and record on a project with several tracks and clips (no dropouts or underruns at the start of playback, also right after Locate), edit a clip while stopped and then play, open a Model 24 project and watch the memory use.

## 1e. DONE in 0.0.29: performance (built and tested OK)

From Vatche's review list (items 1, 3, 4, 5). Items 2 and 6 to 13 of that list are still open (see below).
- **Playback process (audio thread):** `PlaybackEngine::process` skips tracks without clips (`hasClips` false): no ring read, strip or meter for them.
- **Reader thread:** wakes by `notify()` instead of polling every 10 ms when the transport is stopped (sleeps `idleWaitMs` = 250 ms). `Transport::onCommand` (set by `PlaybackEngine`, called by `InternalTransport` after play/stop/record/locate, message thread only) and `setClips` / `setMainOutput` call `notify()`. While the transport runs the wait is still 10 ms. A new Transport implementation must call `notifyCommand()` in its commands.
- **Unsaved-changes check (`projectfile::fingerprint`):** hashes the saved fields directly (`FingerprintHasher`) instead of building and hashing the JSON text. It must list the same fields as `toJsonString`; when a field is added to the file, add it to the fingerprint too. The test "the fingerprint follows every saved change" now checks every field.
- **Timer (30 Hz):** time, bars and tempo labels are rebuilt only when the position (ms) or tempo changed; the end of the last clip is looked up 5 times a second. `syncPlaybackState` was left as is (36 atomic stores per tick: not worth a change).
- **Still open from the list:** 2 clip list copy/reader lookup per fill and quadratic crossfade scan (`PlaybackEngine::render`, `ClipRenderer`), 6 lazy/shorter playback rings (about 17 MB on a Model 24 at 48 kHz), 7 capture FIFOs only for armed inputs, 8 meters only when shown, 9 undo steps store whole clip lists, 10 reader cache limit, 11 waveform lookup per paint, 12 peak building on load.
- **Check by hand:** play, stop, locate while stopped and then play at once (no gap at the start), edit clips while stopped and play, record, undo/redo and "Save changes?" on close (dirty detection), tempo change updates the labels, the clock label keeps running.

## 1d. DONE in 0.0.28: interfaces with fewer USB channels (built and tested OK)

- `DeviceProfile::isTrackAvailable(index, activeIn, activeOut)`: inputs must exist; a track with its own USB output also needs that output (Main only inputs). 8 in / 8 out on a Model 12 = tracks 1-6 and 7/8.
- `TrackInfo::available` (not saved) set by `Project::applyDeviceChannels(in, out)` (also disarms; returns true when something changed), `getNumUnavailableTracks()`. `MainComponent::refreshDeviceChannels()` runs at the start of `updateDeviceLabel()` (device change, project load, startup): updates the buttons, shows a message in the status line ("The audio device has 8 in / 8 out, the Model 12 has 12 / 10: tracks off: 9/10, Main"), the device pill shows "(n off)". No device open = everything available.
- `TrackRow`: Rec/Mute/Solo disabled for an unavailable track, the lane is dimmed with "Off: the audio device has no USB channel ...", the Rec toggle follows the project state. `startRecording` skips unavailable tracks. `applyMainOutput()` ignores a Main pair beyond the device's outputs (Main then has no output) and says so.
- Tests: availability cases in `DeviceProfileTests` and a project test (`beginTest (` 144 -> 146).
- **Check by hand:** with a smaller interface (or a Model 12 project on a device with 8 in / 8 out): tracks 9/10 and Main dimmed and not armable, message shown, recording tracks 1-8 works; switching to a full device brings the tracks back.

## 1b. DECIDED (earlier; implemented in 0.0.27, see 1c): Model 12 / 16 / 24 chosen when a project is created

- **Original plan, possible again** now that following the unit's transport is dropped (section 3e): the app supports the **TASCAM Model 12, Model 16 and Model 24**.
- **New Project:** File > New Project first asks for the **model** (12, 16 or 24), then for the folder as today. The new project is created with **that model's correct number of mono and stereo tracks** (plus Main where the unit has one). **Once created, the model cannot be changed** (no UI for it; Save As keeps it; the Project settings tab shows it read-only).
- **Format:** `project.json` gets a `"model"` field ("model12", "model16", "model24"), written at creation and never edited. A file without the field is a **Model 12** project (all projects made so far), so `formatVersion` can stay 1 (the field is optional) or go to 2 if that is cleaner; a newer or unknown model value is refused with a clear message.
- **Code consequences (a refactor, not a small step):** `DeviceProfile` (fixed to the Model 12: `numTracks`, mono/stereo pattern, USB channel numbers, Main 11/12) becomes **data per model** (a table or a small struct per model). Everything that loops over `DeviceProfile::numTracks` or assumes the Model 12 layout must take the track list from the project's model: `Project` (track count and kinds), `TrackArea`/`TrackRow`, `StripPanel`, `CaptureEngine` and `PlaybackEngine` (channel mapping, per-track file formats), the setup check, mute/solo and the Main track handling, `ProjectFile` (save/load, validation, `fingerprint`), the Settings pages (Device & audio text, Main output choice), and the tests (each model's layout). Version 0.0.11 removed the old multi-model code and made the real channel formats exact for the Model 12; reuse its ideas, not its code.
- **First launch (Vatche, decided):** when the app is first launched (no earlier project to reopen) it **asks the user to select the model (12, 16 or 24) or to open an existing project**. Later starts reopen the last project as now (assumption: keep that).
- **Audio interface with fewer channels (Vatche, decided):** if the connected interface has fewer USB inputs and outputs than the project's model, the app **uses the available inputs and outputs for the first tracks and disables the rest**, and **displays a message** (channel counts, which tracks are disabled). Example: a basic 8-in/8-out interface on a Model 12 project uses tracks 1 to 6 and 7/8; track 9/10 and Main 11/12 are disabled. A stereo track needs both of its channels; a track is enabled only if its inputs and outputs exist. Disabled tracks cannot be armed, recorded or played, but their clips stay in the project (visible, editable). This replaces my earlier suggestion to block recording when the model does not match the device: the project's model and the interface are independent, only the channel counts matter. The app may also be used with a generic interface and no Model 12/16/24 at all.
- **Model layouts (Vatche, 0.0.26 session) - the facts for the per-model table:**
  - **Model 12:** record 12 USB channels: 1-6 mono, 7/8 and 9/10 stereo, **Main 11/12** stereo; **10 returns** (1-6 mono, 7/8, 9/10 stereo). 8 tracks + Main.
  - **Model 16:** record **16** channels: 1-8 mono, 9/10, 11/12, 13/14 stereo, **Main 15/16** stereo; **14 returns** (1-8 mono, 9/10, 11/12, 13/14 stereo). 11 tracks + Main.
  - **Model 24:** record **24** channels: 1-12 mono, 13/14, 15/16, 17/18, 19/20, 21/22 stereo, **Main 23/24** stereo; **22 returns** (1-12 mono, 13/14 ... 21/22 stereo). 17 tracks + Main.
  - The Main bus is recorded but has no return of its own (as on the Model 12).
- **Decisions still needed from Vatche (he knows the units) - the layouts above are now known, what remains is:** for the Model 16 and the Model 24: the number of USB record channels and USB return channels, which are mono and which are stereo pairs, where the Main (stereo mix) sits, and how many tracks the app should show. Also: after the first-launch choice of a model, does the app still create the "Untitled" scratch project first (named later with Save As), or ask for a name and location at once? (Suggestion: keep "Untitled" for the first start; ask for the name and location in File > New Project; use the last chosen model as the default in the New Project dialog.)
- **Order suggested:** 0.0.25 rename (small), then the model selection refactor **before** the channel strip DSP and the export, because both depend on the per-model track layout. Section 4 (hardware facts) stays Model 12 only until Vatche supplies the Model 16/24 facts.

## 1. Earlier decision (0.0.19 session, done in 0.0.20): the name "Aravel-12"

- **Product name: "Aravel-12", by Studio9.** Vatche's meaning: "Plus-12". (Earlier candidates DAT12, TapeDeck12, OxcideDeck12 were rejected: DAT12 is an existing technical audio format name (IEC 61119 / RFC 3190); "TapeDeck" is an existing Mac audio recorder; "Oxide" is Universal Audio's Oxide Tape Recorder plug-in; "Capstan" is Celemony's product.)
- Quick web search for "Aravel": only a **dead 1964 USPTO registration** (ARAVEL, Aravel Records, Inc., class 9) and no active audio software found. This is **not a legal clearance**: Vatche should still search USPTO / EUIPO / WIPO, app stores, domains and social handles. A trailing "-12" can read like a version number; the hyphen is part of the name.

### 0.0.20: the rename (DONE, confirmed by Vatche). What was done

1. `CMakeLists.txt`: `project(...)` name, option text, `juce_add_gui_app(<target> PRODUCT_NAME "Aravel-12" COMPANY_NAME "Studio9")`; use a hyphen-free CMake target (suggest `Aravel12`) and update every `target_*` call and the `$<TARGET_PROPERTY:...>` generator expressions (the window title comes from `JUCE_APPLICATION_NAME_STRING` = product name). For macOS set an explicit `BUNDLE_ID` (for example `com.studio9.aravel12`).
2. Strings in code (found by `grep -rn TapeStudio9`): `MainComponent.cpp` (title label; recording folder `Documents/TapeStudio9/Untitled/take-...` in `startRecording`; merge folder in `mergeClips`), `AppSettings.cpp` (settings folder `<userApplicationData>/TapeStudio9/settings.xml`), `SetupCheck.cpp` (report heading). `README.md` title, text and disclaimer (independent project, not affiliated with TASCAM/TEAC; TASCAM and Model 12 are their trademarks; do not put "Model 12" in the product name).
3. **Migration of existing data (ask Vatche):** on first run, if the old settings folder exists and the new one does not, copy `settings.xml` (device choice, Main output, latency, pre-roll ...). Suggest also renaming (moving) `Documents/TapeStudio9` to the new folder name if the new one does not exist (his test recordings).
4. Keep the internal names (`namespace ts9`, `ts9_tests`, `TS9_*` options) unless Vatche asks to rename them too; mention that they are internal.
5. Zip/file names from then on: `Aravel12-<version>-update.zip`. The GitHub/CI repo name is Vatche's to change.
6. Update the window title, the About/"Help" text if any, and the licence text later (see section 9).

After the rename, ask Vatche which big step comes next (section 9); my recommendation is **projects and saving**.

Outcome of the checklist (0.0.20):
- Migration defaults used (Vatche had not answered; change if he disagrees): `settings.xml` is **copied** from `<appdata>/TapeStudio9` to `<appdata>/Aravel-12` (old folder left), and `Documents/TapeStudio9` is **moved** to `Documents/Aravel-12`; nothing existing is overwritten; it runs at every start but only acts once (`apppaths::migrateLegacyData()` in `Main.cpp`, tested in the new `AppPathsTests`, 5 tests).
- Internal names unchanged: `namespace ts9`, `ts9_tests`, `TS9_*` options, `TS9_LOGIC_SOURCES`.
- The CMake target is `Aravel12`, so the build output is now `build/Aravel12_artefacts/<config>/Aravel-12` (executable/bundle name follows the product name). Update any shortcut or script that pointed at the old path. The CI workflow needed no change.
- The class in `Main.cpp` is `Aravel12Application`. New paths in one place: `src/engine/AppPaths.h`.
- Not touched: `docs/TapeStudio9_Startup_Plan.txt` (historical), the repo name, the licence text.
- Test file check (lesson 2): `beginTest(` 111 -> 116, `struct ...Tests` 17 -> 18.

## 2. What the app is

- A DAW-less recorder: USB-record the mixer's channels, play them back into the mixer's channel strips, edit clips, comp takes, punch in/out.
- An improved, extended take on the Model 12's onboard SD card recorder.
- **Commercial, closed source**, kept within the JUCE licensing agreement (JUCE under its AGPLv3 option means the licence must be AGPLv3-compatible; check the Steinberg ASIO SDK terms for Windows builds). A licence-code system will reuse Vatche's earlier plugin licensing framework; a trial/limited version is to be discussed later (not before release prep).

## 3. Where we are (version 0.0.21)

### What works now

**Device and setup**
- Settings window (header "Settings"): *Device & audio* (JUCE's stock device selector for driver/device/sample rate/buffer/channels, status line, **Main USB output** None/7-8/9-10, **latency compensation** Auto/Manual, "Run setup check"), *Recording* (punch **pre-roll** None/1/2/4/8 bars, default 2), *Interface* (Show Main track, meters, clip indicators). Choices are saved in an XML file (`AppSettings`). First run with nothing saved: the Model 12 is selected if connected (ASIO preferred).
- **Setup check**: a sweep pulse is played on each of the 10 USB outputs and recorded back from Main 11/12; device checks (is it the Model 12, 12 in / 10 out active, 44.1/48 kHz and 24-bit), per-track result ("No signal: set channel N MODE to PC", "Low level: check channel N fader and pan"), round-trip latency by cross-correlation, copyable report. Vatche confirmed that device selection and the setup test work on the real unit.
- **Latency compensation**: a recorded take is shifted by the measured (Auto) or typed (Manual) round trip (the clip's `sourceOffset`; the WAV is untouched).

**Tracks** (nine, in the Model 12's format): 1-6 mono, 7/8 and 9/10 stereo pairs, **Main** (USB in 11/12, stereo). Main can be hidden (Settings > Interface, default shown) and has no USB output unless chosen (then it plays after its channel strip to that pair, the pair's own track is switched off, and Main's Mute/Solo become active).

**Recording**: armed tracks, crash-safe 24-bit WAV (header patched about once a second; stereo tracks are one stereo file), live clip and waveform, nothing is written while the transport is stopped, the clip starts at the exact timeline position of the first recorded block. Rec/Mute/Solo of a recording track are locked until it stops. **Record safety**: input level meters with clip indicator (click to clear), disk space/time left in the footer (orange under 10 min, red under 2 min), recording refused under 60 s of disk and stopped (saved) under 15 s. Empty never-started take files are deleted. **Punch in/out**: marks on the ruler, only the armed tracks record exactly between the marks, pre-roll playback before the punch-in, the old material is heard until the punch-in and after the punch-out, the playhead returns to the pre-roll position at the punch-out.

**Playback**: per-track ring buffers + reader thread; mono 1-6 to USB out 1-6, stereo 7/8 and 9/10 to out 7/8 and 9/10; mute/solo; a mono file on a stereo track plays dual mono, a stereo file on a mono track plays as the (L+R)/2 mix (files never change); fades and crossfades; the playhead and the audio stop at the **song end marker**. Meters: an armed track shows the input level, otherwise the playback level after the channel strip.

**Editing**: select, move (snap), trim, split, delete (WAV kept), copy/paste/duplicate (Ctrl+C/V/D), **per-clip fade-in/out** (drag the top-corner handles of the selected clip, or right-click for presets), automatic **crossfade** of at least 10 ms where a later clip overlaps an earlier one, undo/redo (500 steps, grouped). **Takes and comping**: every recording is a take (max 16 per track) and also goes on the comp lane (the track's own lane, what plays); the **Takes N** button shows the take lanes; swipe across a take lane to comp that range (crossfaded), **Use Take** and **Delete Take** buttons per lane (double-click a lane = whole take); **Merge Clips** (header button) renders the selected track's clips as they play into one new WAV, replaces the clips with it and keeps it as a new take. **Song start/end markers** ("Set Start"/"Set End" or drag on the ruler; Rewind goes to the start; right-click a flag to clear).

**Timeline**: ruler with bars, scroll bar, playhead follow, **horizontal zoom** (-/+ buttons, Ctrl+wheel, `-`/`+` keys, Fit), bar/beat grid that adapts to the zoom, **BPM and time signature editing** (double-click the tempo in the footer; clips stay where they are in time).

### 3b. 0.0.21: project folder (what was built, how it works)

> **Since 0.0.26 `project.json` is `<Name>.json` (named after its folder), `project.json.bak` is `<Name>.json.bak`, `project.autosave.json` is `<Name>.autosave.json`, and songs live in `Documents/Aravel/Song/<Name>/` (see 3g). The older text below (3b, 3c) still says `project.json`.**

- **Format:** `<project>/project.json` (`formatVersion` 1) + `<project>/audio/take-.../`, `merge-.../`. JSON holds: `sampleRate` (the rate of all clip positions), `tempo`, `markers` (song start/end, punch in/out/enabled), `tracks[9]` (name, armed, muted, soloed, height, takesExpanded, nextTakeNumber, `clips` = comp lane, `takes` with number/name/clip). Clip paths inside the project folder are relative with `/`; others are absolute. Not stored (app settings instead): Main shown, Main USB output. Not stored at all: undo history, zoom/scroll.
- **Code:** `src/project/ProjectFile.h/.cpp` (namespace `ts9::projectfile`; pure logic, in `TS9_LOGIC_SOURCES`, tested by `ProjectFileTests`): `toJsonString`, `fromJsonString` (validates and clamps every value; bad clips are skipped and counted; missing files are listed, clips kept; a newer `formatVersion` is refused), `save` (writes `project.json`, keeps `project.json.bak`), `load`, `createEmptyProject`, `fingerprint` (hash of the JSON, used for the dirty mark), `relocateFiles`, `relocateFolder` (copy or move). `AppPaths` has `getProjectsFolder()` (`Documents/Aravel-12/Projects`) and `getScratchProjectFolder()` (`.../Untitled`); `AppSettings` stores `lastProjectFolder`.
- **UI (`MainComponent`):** menu bar via `juce::MenuBarModel` (native menu on macOS, `MenuBarComponent` of 24 px at the top elsewhere; File: New/Open/Save/Save As/Show Project Folder/Quit, Edit: Undo/Redo/Split/Copy/Paste/Duplicate/Delete/Merge); shortcuts Ctrl/Cmd+N/O/S/Shift+S. `openStartupProject()` opens the last project, else the scratch "Untitled" (a damaged scratch file is renamed `project.damaged.json`). `loadProject()` (nothing changes on failure), `applyLoadedProject()` (clips to playback, history cleared, UI rebuilt), `saveProject()`, `performSaveAs()` (scratch is MOVED, others are COPIED; the new folder is then loaded, so undo history starts again; the playback thread is told to drop its clips for 100 ms first so Windows can rename the folder), `confirmDiscardChanges()` ("Save changes?"), `requestQuit()` (called from `Aravel12Application::systemRequestedQuit` through `MainWindow::requestQuit`; refused while recording). Dirty state is polled twice a second (`updateDirtyState`): current fingerprint != saved fingerprint, so undoing back to the saved state is clean; not checked while recording. The window title is `<project name>[ *] - Aravel-12 v<version>`. The disk meter uses the volume of the project folder.
- **Rate:** the project keeps the sample rate it was recorded at (`getRateToSave`); opening a project with audio at another device rate shows a warning (no resampling).
- **Tests:** `ProjectFileTests` (11) and `AppPathsTests` (5; changed for the new folders). `beginTest(` 111 -> 127, `struct ...Tests` 17 -> 19.
- **Limits / not done:** no snapshots (Vatche decided: NO "Save a version" feature, remove it from the plan); Clean Unused Files done in 0.0.24; old recordings in `Documents/Aravel-12/Untitled/take-...` (migrated from TapeStudio9) are not part of any project and are not offered by Open; hand-made project folders must contain `project.json`; a sample-rate mismatch is only warned about; track arm states are restored when a project is opened.

### 3c. 0.0.22: autosave and the punch CLR button

- **Decisions (Vatche):** autosave is an option; there is **no "Save a version"/snapshots/Restore feature**. Punch buttons are now **IN**, **OUT** and **CLR** (clears both punch marks and switches punch recording off; `MainComponent::clearPunchMarkers`, `TrackArea::clearPunchButton`/`onClearPunch`).
- **Design:** autosave writes `project.autosave.json` (same content as `project.json`) next to it; `project.json` is only written by Save. `projectfile::saveAutosave/loadAutosave/discardAutosave/hasRecoverableAutosave`; `save()` deletes the autosave file. `AppSettings::getAutosaveMinutes()` (0 = off, 1, 2 default, 5, 10), menu File > Autosave (submenu with ticks).
- **`MainComponent::runAutosave()`** (called twice a second after `updateDirtyState`): not while recording or while a prompt is open; clean -> deletes a leftover autosave; dirty -> arms a timer (`autosaveDueMs`) at the first change, writes when due, and does not write again until the state changes (`autosavedFingerprint`). `offerAutosaveRecovery()` at the end of `loadProject()`: an autosave that differs from `project.json` asks Recover / Discard (Recover = `recoverAutosave()`: loads it, keeps `savedFingerprint` of the saved file, so the title shows `*` and Save is needed); an identical or unreadable autosave is deleted silently. "Don't save" in the quit/open prompt deletes the autosave; Save As on a named project (copy) leaves the original's autosave in the original folder.
- **Tests:** +1 (`AppSettings`: autosave interval) and +3 (`ProjectFile`: separate file and save deletes it; recoverable only when different; unreadable not offered). `beginTest(` 127 -> 131, structs unchanged at 19.

### 3d. 0.0.23: Project settings tab

- **Tabs now:** Device & audio, **Project**, Recording, Interface (`SettingsComponent::ProjectPage`). Its content: Name (text editor + **Rename**), a note, a result line (errors in red), Location (parent folder) + **Show folder**, the tempo editor (the existing `TempoEditor` embedded; new `TempoEditor::setCurrent()` shows another tempo without notifying), and an info label (sample rate, takes, clips, audio files and their size). The page reloads itself when its tab becomes visible (`visibilityChanged`) and after a rename; `SettingsComponent::refreshProject()` exists for the owner.
- **Callbacks** (set in `MainComponent::openSettings()`): `getProjectInfo` (`ProjectInfo`: folder, tempo, rate, `projectfile::Summary`), `renameProject`, `showProjectFolder`, `setTempo` (refuses while recording, like the footer editor; `applyTempo` also changes the dirty state through the fingerprint).
- **Rename** (`MainComponent::renameProject`, returns an error text or empty): refuses while recording; `projectfile::validateProjectName` (not empty, `File::createLegalFileName` unchanged, no leading/trailing dot, max 100 characters, no sibling with that name; a name that differs only in capitals is accepted on case-insensitive file systems); saves first when dirty; tells the playback thread to drop its clips for 100 ms (Windows cannot rename a folder with open files); `projectfile::renameFolder` (plain `File::moveFileTo`); `loadProject(renamed)` reopens from the new place (last project folder updated, undo history cleared); on failure the clips play again. Clip paths inside the project are relative, so nothing needs rewriting. Renaming "Untitled" works like any other (the scratch folder name is then free again for the next first start).
- **Not done (still plan):** snap choice, "Max takes per track" and "Crossfade length" as settings (constants in the code), a default track height etc. (Interface tab items).
- **Tests:** +3 in `ProjectFileTests` (summary; name checks; renaming a folder). `beginTest(` 131 -> 134, structs 19.

### 3e. Model 12 transport sync: DROPPED for now (Vatche, after tests with a MIDI code viewer)

- Mackie/HUI control-surface messages only work when the Model 12 is in **DAW mode**, which is not usable for this app (that mode does not give the 12-in/10-out USB audio).
- In the default (audio interface) mode the unit only sends **MIDI Timecode, Song Position Pointer and MIDI Clock** (via MIDI in/out 2), and **only if a song is loaded on the multitrack recorder**. Too limited to build a reliable follower.
- So: the app stays on its own transport ("No sync"). Plan items 6 (spike, done by hand) and 7 (sync follower) are dropped; no "Sync" toggle and no "Transport & sync" settings page are planned. `ModelSyncTransport.h` stays an unused placeholder (may be deleted later). Reconsider only if firmware or new findings change this.

### 3f. 0.0.24: Clean Unused Files

- **Menu:** File > "Clean Unused Files..." (not while recording). `MainComponent::cleanUnusedFiles()` finds the files (`projectfile::findUnusedFiles`: every `.wav` under `<project>/audio/` that no comp-lane clip and no take clip refers to; sorted), shows an `AlertWindow` ("Delete unused files?") with the count, the size and up to 6 relative paths, then `performCleanUnusedFiles()`: saves first when dirty (so the saved project never needs a deleted file), tells the playback thread to drop its clips for 100 ms (open files cannot be deleted on Windows), `projectfile::deleteUnusedFiles` (permanent delete; only `.wav` files inside the audio folder; removes take/merge folders left empty, never `audio/` itself), restores the clips, clears the undo history, shows "Deleted N unused files (size)" and a warning if some could not be deleted. An info box says so when nothing is unused.
- **Not done:** no Trash/Recycle Bin (files are deleted for good, the dialog says so); files only in `project.json.bak` are not protected.
- **Tests:** +2 in `ProjectFileTests` (unused files found; deleted and empty folders removed, outside/non-wav never touched). `beginTest(` 134 -> 136, structs 19.

### 3g. 0.0.26: song folders and two fixes (Vatche's issue list after 0.0.25)

- **Take lane buttons (bug, fixed):** "Use Take" / "Delete Take" were only shown or hidden inside `TrackRow::rebuildTakeButtons()`, which ran when a take was recorded or a main-lane clip was deleted, but not when the **Takes** button expanded the lanes. Now the Takes button calls `rebuildTakeButtons()` and `TrackRow::resized()` also sets their visibility from `takesExpanded`: the buttons are visible exactly while the take lanes are.
- **Wrong folder (bug, fixed):** the app still used `Documents/Aravel-12/...` because the settings copied from the old name contained the absolute `lastProjectFolder`. Now `AppSettings` has a `settingsLayout` key: below 1, the stored `lastProjectFolder` is removed once (test added). The 0.0.25 `AppPaths` folders were already `Documents/Aravel/`.
- **Folder layout (Vatche, decided):** `Documents/Aravel/Song/<Name>/<Name>.json` (the word "Project" is replaced by "Song" in the folder; the song file is named after its folder, no longer `project.json`). Companion files: `<Name>.json.bak`, `<Name>.autosave.json`, `<Name>.damaged.json` (scratch only). `apppaths::getSongsFolder()` (was `getProjectsFolder()`), plus `getPresetsFolder()` = `Documents/Aravel/Preset` (future `<Name>.json`) and `getTemplatesFolder()` = `Documents/Aravel/Template` (future `<Name>.json`); the two future folders are not created yet. The extension is the lowercase `.json` (`projectfile::songFileExtension`); Vatche wrote it as ".JSON" in capitals: assumed to be emphasis (a one-constant change if he wants capitals).
- **How the file name is kept right:** `projectfile::getProjectFile(folder)` = `<folder name>.json`; if that does not exist (the folder was renamed outside the app) and the folder holds exactly one other `.json` (not `*.autosave.json`/`*.damaged.json`), that file is used, and the next `save()` writes the correct name and deletes the old one. `relocateFolder` (Save As) and `renameFolder` (Project tab) rename the inner files (`.json`, `.json.bak`, `.autosave.json`) with the folder.
- **Wording:** the UI still says "project" in most messages (only the folder and file naming changed, as asked); changing the wording to "song" is a possible later polish.
- **Tests:** +2 (`ProjectFile`: song file named after its folder incl. the one-json fallback; `AppSettings`: old last-project path dropped once) and several updated (names, `.bak`, copy/move/rename of the inner file). `beginTest(` 136 -> 138, structs 19.

### Version history (this and earlier sessions)

| Version | What was added |
|---------|----------------|
| 0.0.1-0.0.8 | Skeleton, capture, playback, scroll, waveforms, ruler locate, shuttle, clip move/trim/split/delete, live waveform, undo/redo |
| 0.0.9 | Copy/paste/duplicate |
| 0.0.10 | Clip fades, automatic crossfade (`project/ClipFade`) |
| 0.0.11 | Model 12 track layout: one `DeviceProfile` (no Model 16/24), 9 tracks, stereo capture, Main show/hide |
| 0.0.12 | Stereo playback, stereo waveforms, Rec/Mute/Solo lock while recording |
| 0.0.13 | Main USB output option, dual-mono / stereo-to-mono conversion (`ChannelConversion`) |
| 0.0.14 | Milestone 1b: Settings window, `AppSettings`, device selection and saving, setup check, latency compensation (fix1: `juce_audio_utils` include; fix2: `juce_data_structures` include and link) |
| 0.0.15 | Record safety: meters, clip indicators, disk meter (the first version also had a "Safe" button, removed in 0.0.17) |
| 0.0.16 | Takes and comping |
| 0.0.17 | Takes cap 16, Use/Delete Take buttons, Merge Clips (`ClipRenderer`), song markers, "Safe" button removed |
| 0.0.18 | Punch in/out with pre-roll, output meters, exact start positions; `TestMain.cpp` repaired |
| 0.0.19 | Horizontal zoom, BPM/time signature editing (milestone 3 finished) |
| 0.0.38 | **Limiter**: brickwall, hard knee, ceilings -6/-3/-1 dBFS (default -3), GR meter, module switch, zero latency, off by default |
| 0.0.37 | **5 Band EQ**: high-pass 80 Hz + low shelf, two bells, high shelf (sweepable, Q 1.0, +/-12 dB), IIR, zero latency |
| 0.0.36 | **Gain reduction meters** (Gate/Expander 0..-60 dB, Compressor 0..-24 dB), scrolling strip panel, Bypass all at the top |
| 0.0.35 | **Compressor**: Threshold/Ratio/Attack/Release/Makeup, smooth RMS detector, program-dependent release, zero latency, off by default |
| 0.0.34 | **Gate/Expander**: downward expander (Low/Mid/High ratio, threshold -60..0 dB, optional 120 Hz detector high-pass), zero latency, off by default |
| 0.0.33 | **Gain module**: Clip Gain -12..+12 dB and Phase Invert checkbox, ramped, zero latency |
| 0.0.32 | **Tape Saturation**: first strip module (zero latency, ADAA, Drive/Tone sliders), strip settings per track in the song file |
| 0.0.31 | **Input monitoring**: automatic Idle/Play/Rec routing through the strip, meters follow the route, global on/off in Settings > Device |
| 0.0.30 | **Lazy playback rings** (2.5 s, allocated on first use), reader renders from a shared clip list |
| 0.0.29 | **Performance**: playback skips tracks without clips, reader thread sleeps while stopped (woken by transport commands), direct project fingerprint, fewer label updates |
| 0.0.28 | **Fewer-channel interfaces**: unavailable tracks are dimmed and disabled, message and "(n off)" in the header |
| 0.0.27 | **Model 12/16/24**: per-model `DeviceProfile`, model chosen at first start and in New Project, `"model"` in the song file, model-aware engine, setup check and settings |
| 0.0.26 | **Song folders**: `Documents/Aravel/Song/<Name>/<Name>.json` (+ `.json.bak`, `.autosave.json`), `Preset/` and `Template/` folders reserved; take-lane Use/Delete buttons fix; old last-project path dropped |
| 0.0.25 | **Rename to Aravel** (target/product name, settings folder, project format tag; only the settings are carried over from the earlier names) |
| 0.0.24 | **Clean Unused Files** (File menu): `projectfile::findUnusedFiles/deleteUnusedFiles`, confirmation listing the files, saves first when dirty, clears the undo history |
| 0.0.23 | **Project settings tab**: name + Rename (renames the folder), location + Show folder, tempo/time signature editor, info (sample rate, takes, clips, audio files); `projectfile::summarize/validateProjectName/renameFolder` |
| 0.0.22 | **Autosave** (File > Autosave: Off/1/2/5/10 min, default 2; `project.autosave.json`, recovery prompt at open); punch buttons renamed **IN** / **OUT** and new **CLR** (clears both punch marks) |
| 0.0.21 | **Project folder** (milestone 8, first part): `project/ProjectFile` (`project.json` + `audio/`), File/Edit menu bar, New/Open/Save/Save As, dirty mark, quit confirmation, last project reopened at start; recordings and merges go to the project's `audio/` |
| 0.0.20 | Rename to **Aravel-12**: CMake project `Aravel12`, target `Aravel12`, product name "Aravel-12", bundle id `com.studio9.aravel12`; new `engine/AppPaths` (names, folders, one-time migration of the old settings and recordings); strings, README |

## 4. Hardware facts (Model 12 only for now; Model 16/24 facts to come from Vatche, section 1b)

- **USB audio:** 12 in / 10 out, default multi-channel mode. Other modes send only the main mix. Sample rate 44.1 or 48 kHz (default 48 kHz / 24-bit).
- **Channels:** 1-6 mono, 7/8 and 9/10 stereo pairs, 11/12 the Main stereo mix. **Main (USB in 11/12) has no USB output of its own** (the app can route it to 7/8 or 9/10, see above).
- **Mode switch per channel:** LIVE / PC / MTR. To record, set it to LIVE; to hear the app's playback, set it to PC. The USB loop sits between the channel's Gain and Comp, so the mixer's Comp and EQ come after the app's output.
- **USB send point (MTR/USB SEND POINT):** default PRE COMP (raw inputs). At POST COMP/POST EQ a PC-mode channel sends the computer's own return back and an MTR-mode channel sends nothing. Recommend PRE COMP; the app cannot read the mode switches or the send point.
- **DAW control mode (MCU/HUI) is not usable** (only channels 1-2 heard; the 10 USB returns are lost). The app never uses it.
- **MIDI:** two USB MIDI devices; MIDI 1 is the transport, MIDI 2 the 5-pin DIN. Which transport messages arrive (MTC/song position vs control change) is unresolved until the MIDI spike (milestone 6).
- **Latency:** the pulse played on a USB output returns on 11/12 (used by the setup check).
- Vatche ran this workflow in REAPER (10 mono tracks, synced to the Model 12 MIDI transport), so the concept is proven.

## 5. Design decisions (current)

- **Tracks:** 9 as above. A stereo track is one stereo WAV, one clip, edited as a unit.
- **Channel strip (playback only):** Tape Saturation, Gain (Clip Gain), Gate/Expander, Compressor, 5-band EQ, **Soft Clip Limiter**. The first five can each be enabled/disabled, plus "Bypass all". The limiter is always on, ceiling -1 dBFS, a Clip LED that goes out 2 s after the last over. Mono strips on tracks 1-6, stereo-linked on stereo tracks (shared gate/compressor detector). **Main has its own strip**, used when Main plays to a USB pair and in the Main export. Recording is always dry. Tape Saturation (0.0.32), Gain (0.0.33), Gate/Expander (0.0.34), Compressor (0.0.35), the 5 Band EQ (0.0.37) and the Limiter (0.0.38) exist in code today.
- **Clips** are in samples at the device rate. Where clips overlap, the later one wins; overlapping edges crossfade (min 10 ms, equal power). Clips move horizontally only; to move to another track: copy, paste, delete.
- **Comp lane = the track's `clips`.** A recording is appended on top (not cutting what is beneath); swipe-comping cuts the comp under the new segment except a crossfade-length overlap at each end. Takes are kept even if comp clips from them are deleted.
- **Delete** never deletes a WAV file. "Clean Unused Files" (done in 0.0.24) does. Decision taken: files referenced only by the undo history DO count as unused; to keep undo safe the history is cleared when files are deleted (and the project is saved first).
- **Song markers / punch marks / tempo** are project settings in samples/BPM. Pre-roll is counted in bars of the project tempo.
- **Transport:** "No sync" (app owns the timeline) exists; "Sync: Model 12" is **dropped for now** (see section 3e); `ModelSyncTransport` stays an unused placeholder.
- **Project format (planned):** a folder with WAV files (mono and stereo, 24-bit) plus a JSON edit list; undo history is not saved.
- **Shortcuts:** Space play/pause (ends a recording), S split, Delete/Backspace delete clip, Ctrl+Z / Ctrl+Shift+Z or Ctrl+Y undo/redo, Ctrl+C/V/D, `-`/`+` zoom, Ctrl+wheel zoom.
- **Fast-forward/rewind:** hold the button for 2x silent shuttle.
- **Limits kept on purpose:** capped takes, fixed strip order, no tempo map, no loop recording.

## 6. Code architecture (0.0.26)

Namespace `ts9`. Logic without GUI/audio device is compiled into the app and `ts9_tests` (`TS9_LOGIC_SOURCES` in `CMakeLists.txt`); UI files, `AudioEngine.cpp` and `SetupCheckRunner.cpp` only into the app.

### Audio callback and threads
`AudioEngine::audioDeviceIOCallbackWithContext`: clear outputs; limit the block at the song end; `capture.process(inputs, n, playSamples, position, running)`; `playback.process(outputs, n, playSamples, position, running, capture)`; setup-check loopback pulse; `transport.advance(n)`. No allocation, locks or disk access.
- **CaptureEngine**: one lock-free FIFO per USB input; streams of 1 or 2 channels are written/dropped as a unit; a writer thread drains to `WavWriter` (24-bit, 1 or 2 channels), feeds `LivePeaks`; punch **window** mode (`start(requests, startSample, windowStart, windowEnd)`): files opened early, the audio thread records exactly the window; `isChannelCapturing()` vs `isChannelActive()`; always-on input meters (`pollMeter`, clip latch).
- **PlaybackEngine**: nine tracks, each with rings per channel, reader thread, `ClipRenderer` for rendering (shared with Merge Clips), per-track `ChannelStrip`, output meters after the strip, `setMainOutput()` (Main routing; the pair's own track is switched off).
- **ClipRenderer / `mergeClipsToFile`** (`engine/ClipRender`): later clips on top, fades, crossfades, channel conversion.
- **AudioEngine**: owns `AudioDeviceManager`, `getDeviceInfo()`, `runLoopback()`; `selectModel12IfPresent()`.
- **SetupCheck** (pure logic, tested) + `SetupCheckRunner` (worker thread) + `SetupCheckComponent` (window).
- **RecordSafety**: disk-time maths and text. **AppSettings**: `PropertiesFile` wrapper.
- **UI thread**: `MainComponent::timerCallback` (30 Hz): shuttle, labels, mute/solo sync (hidden Main is muted), recording info, punch-out/song-end detection (closes the take), meters, disk info (about 1 Hz), timeline length, playhead.

### Data model (`src/project`)
`DeviceProfile` (engine; the Model 12 layout table), `Project` (tracks, `tempo`, `mainOutput`, `songStart/songEnd`, `punchIn/punchOut/punchEnabled`, Main shown), `TrackInfo` (name, channels, USB in/out, isMain, armed/muted/soloed, height, `clips` = comp lane, `takes`, `takesExpanded`, `nextTakeNumber`), `Clip` (file, timelineStart, sourceOffset, length, sourceLength, fadeIn/OutSamples, numChannels), `Take`, `ClipEdit` (move/trim/split, `takeSegment`, `insertCompSegment`, `getChannelConversion`, punch positions), `ClipFade` (gains, crossfade geometry, `mixClip`), `EditHistory` (clips and takes per step), `WaveformPeaks`/`LivePeaks` (per channel), `Tempo` (+ `barsToSamples`, validators), `ViewMath` (zoom maths).

### UI (`src/ui`)
`MainComponent` (header, strip panel, track area, footer; owns Project, InternalTransport, AudioEngine, EditHistory, AppSettings; keys; recording/punch/merge/markers/tempo/zoom handlers), `TrackArea` (ruler with two marker rows and corner buttons, viewport of `TrackRow`s, scroll bar and zoom buttons, overlays), `TrackRow` (header, lane, clips, fades, take lanes with buttons, meter), `LevelMeter`, `StripPanel` (placeholder), `SettingsComponent`, `SetupCheckComponent`, `TempoEditor`, `ToolWindow`, `WaveformCache`, `PanelSplitter`, `Colours`.
`disableButtonFocus()` must be applied to rebuilt rows (done on Main show/hide).

### Tests (`ts9_tests`, run with `ctest`; build with `-DTS9_BUILD_TESTS=ON`)
Groups: RecordSafety, SetupCheck, AppSettings, DeviceProfile, Tempo, ViewMath, Project, Strip and transport, Capture (incl. stereo, punch window, meters), Playback (incl. stereo, Main output, meters), WaveformPeaks, ClipEdit, ClipFade, MergeClips, Takes, EditHistory, LivePeaks.

## 7. Known limits and technical debt

- **Saving exists since 0.0.21, autosave since 0.0.22.** The undo history, zoom and scroll position are not saved. (No snapshots: not wanted.)
- `StripPanel` shows the module switches, Bypass all and the Tape Saturation sliders (0.0.32); strip DSP so far: Tape Saturation, Gain (Clip Gain, Phase Invert), Gate/Expander, Compressor, 5 Band EQ and Limiter. Output meters therefore equal the playback level; strip latency compensation will be needed when oversampling is added.
- Takes: no rename, no audition/solo of one take, no per-take mute, take-lane swipe uses the Snap setting. Recording does not cut what is beneath on the comp lane (hidden clips pile up); only swipe-comping cuts. Merge Clips renders on the message thread (wait cursor) and replaces all clips of the track (undo is the way back).
- A take that ends at the song end marker or the punch-out is closed by the UI timer: the file may contain up to about 30 ms after (the clip length is exact for a punch). A device change during recording stops it inside `CaptureEngine::prepare()` without telling the UI.
- Setup check: assumes the USB return reaches Main 11/12 (channels in PC mode, faders up, Main up); "No signal" cannot tell LIVE mode from a down fader; the thresholds (pulse -12 dBFS, OK at -40 dBFS or louder, detection at -66 dBFS) are first guesses to verify on the real unit; the transport can still be started during the test.
- Main shows no level when unarmed and without a USB output (nothing plays).
- Disk checks use the volume of the project folder.
- Zoom: waveforms come from 256-sample buckets and look blocky beyond about 100 px/s. Zoom is not saved.
- The device page is JUCE's stock selector, not the styled page of the design. The header has fixed button widths (window minimum 1100 px).
- Not built: the Track/Clip/View/Help menus (File and Edit exist), tool icons, track colours, strip UI, export, Clean Unused Files, MIDI, take renaming, default track height / ruler-in-time / follow mode / default zoom / UI scale settings, keyboard shortcuts dialog, "Max takes per track" and "Crossfade length" settings (constants `maxTakesPerTrack` = 16 and `minCrossfadeSeconds` = 0.010).

## 8. GUI design reference

Vatche's design images (uploaded in the project): `TapeStudio9_Main_Window_c_2x.png`, `Settings_Device_and_audio.png`, `Settings_Transport_and_sync.png`, `Settings_Project.png`, `Settings_Interface.png`, `Setup_check.png`. They still show Models 16/24 and 10 tracks in places: **ignore those** (Model 12 only, 9 tracks, Main track, 7/8 and 9/10 stereo).
- Main window: menu bar (File Edit Track Clip View Help), tool buttons (select, split, scissors, copy, paste, delete, undo, redo, snap magnet, zoom out/in with percentage), device pill "Model 12 · 10 tracks · 48 kHz / 24-bit", "Sync: Model 12 | No sync" toggle; left channel strip panel (Presets, Bypass all, module cards with enable switches and sliders: Tape Saturation Drive/Tone, Clip Gain, Gate/Expander, Compressor, 5 Band EQ with LF/LMF/MF/HMF/HF); coloured tracks with meters, R/M/S, Takes N, expand; take lanes; IN/OUT punch marks on the ruler; a lock on the ruler when synced; footer with transport, time, bars/beats, BPM, time signature and status lines.
- Settings pages: Device & audio (profile cards: obsolete; Audio device with a connected dot, Driver, Sample rate, Bit depth, Buffer size, Latency compensation Auto/Manual + measured value + Run setup check); Transport & sync (cards "Sync to Model 12" / "No sync", MIDI transport input and position source, keep running if the unit stops sending position, start/stop recording from the unit's REC button, a transport test that detects Play/Stop/Record/Rewind/Fast forward/Jog dial); Project (name and location, BPM, time signature, info; DONE in 0.0.23 except snap, max takes per track and crossfade length, which are not settings yet; the autosave interval is in the File > Autosave menu; no snapshots); Recording (pre-roll, done); Interface (default track height Compact/Normal/Tall, level meters, clip indicators, ruler shows bars and beats/time, follow playhead Page, default zoom, interface scale, keyboard shortcuts).
- Implemented so far from these: device selection (stock selector), latency, setup check, pre-roll, meters toggles. Everything else above is still to do (mostly milestones 6-8 and release prep).

## 9. Next steps (in this order)

1. ~~0.0.20: the rename to Aravel-12~~ (done).
1b. ~~0.0.21: project folder~~ (delivered; see section 3b).
1c. ~~0.0.25: rename to "Aravel"~~ (delivered, section 1a). 0.0.27 (model selection) and 0.0.28 (fewer-channel interfaces) are delivered.
2. **Vatche chooses** (A is done; export remains in step 8) (my recommendation: A first, because a release product needs saving):
   - **A. Projects and saving (milestone 8, first part):** project folder with `project.json` (versioned) + `audio/`; save/load of tracks (names, heights, arm/mute/solo), clips, takes, markers, punch marks, tempo, Main output; relative paths and missing-file handling; New/Open/Save/Save As and a menu bar (native macOS menu), dirty flag and a quit confirmation (`systemRequestedQuit`), recordings and merges go into the project's audio folder; autosave (done in 0.0.22; NO snapshots/"Save a version": Vatche removed it); project name/location (Settings > Project page); later "Clean Unused Files". Undo history is not saved.
   - **B. Channel strip DSP (milestone 5):** the strip UI per the design (module cards, enable switches, Presets, Bypass all), lock-free hand-over of settings to the audio thread, stereo-linked processing, the six modules in order with the Soft Clip Limiter (-1 dBFS, Clip LED), strip for Main, latency compensation if oversampling is used (reuse Vatche's VLA-One / master-bus code if suitable).
3. Remaining plan: **6/7** dropped (Model 12 transport sync is not feasible for now, section 3e), **8** export (stereo mix, per-track stems with/without strip processing, Main export with its strip, Clean Unused Files), **9** Main track mix capture while playing back, **10** release prep (CI builds, user guide, licence-code management, trial/limited version discussion, beta), **11** v1.x: strip presets and copy strip settings, named markers with jump-to, take rating/renaming and flatten comp, repeat clip x N on the bar grid, project notes, WAV import by drag-and-drop.

## 10. Open questions for Vatche

0. **Model selection:** (the Model 16/24 layouts are known, section 1b) "Untitled" after the first-launch model choice, or ask for a name at once?; re-check the name "Aravel" (without "-12") for trademarks and domains; for 0.0.25 use a fresh build directory and check that the audio device settings were copied to the new settings folder.
1. 0.0.21 check on his machines (build, `ctest`, and by hand): first start opens "Untitled"; record, Save As (moves Untitled), reopen from the File menu; make a change and close ("Save changes?"); Save As on a named project (copy); a project with a missing WAV; the menu bar layout on Linux/Windows (24 px bar, header moved down) and the native menu on macOS. Is the Windows rename of the Untitled folder OK while audio was played?
2. After the rename: projects and saving (A) or strip DSP (B) first?
3. Please verify on the unit: setup-check thresholds/messages, the latency value (for example by recording a click from a played-back track and checking the alignment), the punch alignment with latency compensation, and that tests are built with `-DTS9_BUILD_TESTS=ON`.
4. The pre-roll is in bars of the project tempo (default 120 BPM, 2 bars = 4 s): is that what you want when you change the tempo?
5. MIDI details for milestone 6: what the unit sends in default mode (to be confirmed with test details).
6. Licensing: confirm the plan to reuse the plugin licence-code framework, and when a trial/limited version should be designed.

## 11. Files in the repository (0.0.26)

```
CMakeLists.txt, README.md, HANDOVER.md
src/Main.cpp
src/engine/   AppPaths, AudioEngine, CaptureEngine, PlaybackEngine, ClipRender, DeviceProfile, WavWriter,
              SetupCheck, SetupCheckRunner, AppSettings, RecordSafety
src/transport/ Transport.h, InternalTransport, ModelSyncTransport.h (unused placeholder)
src/project/  Project, ProjectFile, Clip.h, Take.h, ClipEdit, ClipFade, EditHistory, Tempo, ViewMath, WaveformPeaks, LivePeaks
src/dsp/      ChannelStrip
src/ui/       MainWindow, MainComponent, StripPanel, TrackArea, TrackRow, LevelMeter, WaveformCache,
              SettingsComponent, SetupCheckComponent, TempoEditor, ToolWindow, PanelSplitter, Colours.h
tests/        TestMain.cpp
```
Files the project context may still be missing at the next session start (not in the 0.0.8 upload): `ClipFade`, `ClipRender`, `Take.h`, `ViewMath`, `SetupCheck*`, `AppSettings`, `RecordSafety`, `LevelMeter.h`, `SettingsComponent`, `SetupCheckComponent`, `TempoEditor.h`, `ToolWindow.h`. Ask Vatche to upload the whole tree.
