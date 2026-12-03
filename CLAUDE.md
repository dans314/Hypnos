# Audio plugin project (JUCE, macOS, tested in Bitwig Studio)

The user describes plugins in plain words and tests them in Bitwig Studio on a Mac. They do not
read the code. Every turn they spend reporting a crash, a click or a wrong setting is a turn the
tests here could have saved, so test your own work before handing it over.

## Stack

- JUCE 9 (downloaded by CMake), C++20, CMake. Formats: VST3 and Standalone; CLAP optional
  (`./scripts/build.sh --clap`). Bitwig does not load Audio Units, so do not add AU unless asked.
- Plugin identity (name, 4-letter codes, effect or instrument) is the block at the top of
  `CMakeLists.txt`. Keep `COMPANY_NAME`, `MANUFACTURER_CODE` and `BUNDLE_ID_PREFIX` as they are.
- `Source/` holds the plugin. The starter is a small gain + tone effect that shows the patterns
  below; replace it with what `prd.md` describes.

## Starting a new plugin

1. If there is no `prd.md`, plan first with the `code-project-planner` skill. Treat this as an
   existing project: write `prd.md` only, never a new CLAUDE.md; add project-specific notes
   under "Project notes" at the bottom of this file.
2. Set the identity block in `CMakeLists.txt` (a new 4-letter `PLUGIN_CODE`, and
   `IS_INSTRUMENT TRUE` for a synth or sampler).
3. Build the plugin in small steps from `prd.md`: parameters and pass-through first, then the
   audio engine one stage at a time, the custom UI last. Run the loop after every step.

## Rules for the audio code

- In `processBlock`: no allocation, locks, logging, file access or waiting. Pre-allocate in
  `prepareToPlay`.
- All user-facing settings are APVTS parameters with versioned IDs (`juce::ParameterID { "cutoff", 1 }`).
  Never rename or reuse an ID once the user has saved a Bitwig project with it.
- Anything that must survive closing the project and is not a parameter (a loaded file, a mode
  set from the UI) goes into the state saved by `getStateInformation`.
- Read each parameter once per block. Compute expensive values (`exp`, `pow`, `sin`, divides,
  filter coefficients) per block, then smooth per sample (`juce::SmoothedValue`).
- Handle every buffer length up to the maximum, and every sample rate from 44.1 to 192 kHz.
  Use `buffer.getNumSamples()`, never the maximum block size, and never a hard-coded rate.
- `prepareToPlay` resets everything: delay lines, filter states, envelopes, voices.
- Report latency (`setLatencySamples`) and tail (`getTailLengthSeconds`) truthfully.
- `juce::ScopedNoDenormals` at the top of `processBlock`. Never add `-ffast-math`.
- Each DSP stage is its own small class in `Source/dsp/`; the processor composes them. The editor
  only talks to parameters (attachments), never to DSP objects.
- Use `juce::dsp` building blocks before writing your own. Ask before adding any third-party library.
- Build only what `prd.md` asks for.

## Definition of done (every change)

Run `./scripts/test-all.sh` (skill: `plugin-check`). A change is done only when:
- the build succeeds,
- pluginval passes,
- plugincheck shows no FAIL, and each WARN is fixed or explained in one line,
- any difference from `tests/baseline` is one the user asked for.

If something fails, fix it and run the loop again before replying. Do not hand over a build you
have not tested, and never weaken a test to make it pass.

## Handing over to the user

Reply in this shape, briefly:
1. What changed, in plain words.
2. Test result: "pluginval passed, plugincheck: no problems" or the WARNs that remain and why.
3. How to hear it: the plugin is already copied to `~/Library/Audio/Plug-Ins/VST3`.
   - New plugin: in Bitwig, Settings > Locations, Rescan the VST3 folder, then load it from the browser.
   - Updated plugin that is already loaded: Bitwig keeps the old version in memory. In Settings >
     Audio, change the buffer size and apply (this restarts Bitwig's plug-in host), or restart Bitwig.
4. Two to four specific things to listen or look for, tied to this change (for example: "sweep
   Cutoff fast: it should not crackle"; "save the project, reopen it, check Mode stays on Tape").

When the user says the sound is right, offer to save the baseline (`./scripts/accept-baseline.sh`);
run it only after they agree.

## Skills in this project

| When | Skill |
|---|---|
| Planning a new plugin or a big feature | `code-project-planner` |
| After every change; reading test results | `plugin-check` |
| Writing DSP (filters, delays, reverbs, oscillators, compressors) | `dsp-algorithm-guide`, `juce-guide` |
| Reviewing finished code for audio-thread mistakes | `audio-dsp-review`, `juce-review`, `audio-numerics-review` |
| Clicks, aliasing, zipper noise, DC | `audio-artifacts-debug` |
| CPU spikes or dropouts | `audio-performance-debug` |
| Explaining the signal flow to the user | `audio-signal-flow-explainer` |
| VST3 or CLAP spec questions | `vst3-review`, `clap-review` |
| pluginval, the VST3 validator, clap-validator, code signing | `validate-pluginval`, `validate-vst3`, `validate-clap`, `check-codesign` |

## Bitwig notes

- Bitwig hosts VST3 and CLAP. It scans `~/Library/Audio/Plug-Ins/VST3` (and `.../CLAP`).
- Suggest the user sets Settings > Plug-ins > Plug-in Hosting Mode to "Individually" (or adds
  this plugin to the list that runs individually) while developing: a crash then only takes down
  this plugin, not the project.
- Bitwig sends buffers of varying size and automates parameters sample-accurately; plugincheck's
  buffer-size and automation tests exist for this reason.

## Project notes

**Hypnos** (code `Hypn`, never change): an atmosphere machine built on the original engine of
Befaco's Iroi. Start every new chat with `docs/HANDOFF.md` (status, decisions, how to continue),
then `prd.md` (features by step). The mockup sources are in `docs/mockup/`.

**How the engine is built**
- `Source/dsp/iroi/IroiEngine.*` drives Befaco's Iroi DSP exactly as the VCV module's
  `Iroi.cpp` does: same parameter mapping, fixed 32-sample blocks (latency 32), button edges
  per sample. Plain C++, no JUCE. Iroi's headers define functions, so only `IroiEngine.cpp`
  may include them (the null test includes that .cpp instead of linking it).
- `Source/dsp/iroi/OwlHost.cpp` replaces Befaco's `OwlSDKIntegration.hpp` (no rack::).
  `owl_basicmaths.c` replaces the OWL SDK's `basicmaths.c`: the random seed is per thread and
  each engine swaps its own state in and out, so instances don't affect each other.
- Iroi and the OWL SDK are downloaded by CMake at pinned commits; `patches/iroi-memory-fixes.patch`
  fixes upstream memory bugs (see `patches/README.md`). Never edit `build/_deps`.
- `tests/null/NullTest.cpp` must stay bit-identical: run `build/Release/nulltest` after any
  change to the engine wrapper. A mismatch means the port no longer matches VCV Rack.
- `Source/dsp/SafetyLimiter.h`: always on at the very end (−0.3 dBFS, instant attack, 80 ms release).

**Parameters** (IDs in `Source/Params.h`; never rename): Filter 1 `f1_*`, Resonator `reso_*`,
Echo `echo_*`, Ambience `amb_*`, LFO 1 `lfo1_*` (the module's own LFO and its per-target depths),
Randomize `rnd_*`, `sync_host`. All main knobs are 0..1, as in the module.
- Randomize (`rnd_go`) and Undo random (`rnd_undo`) are momentary: the audio thread spots the
  press, the message thread (processor Timer) picks new values and glides the real parameters
  (tau = 0.3 × Random slew, like the module), then releases the button. A knob touched during a
  glide jumps to the hand. Loading a project never randomizes.
- Sync to host tempo: a 5 ms pulse on every quarter note into the module's SYNC input.

**Known trade-offs**
- plugincheck WARN "Sample rates": Iroi was tuned at 48 kHz, so its top end differs at other
  rates. This matches VCV Rack; changing it means changing the DSP or resampling the engine.
- Tail is reported as 30 s; at maximum repeats/decay the module can hold forever by design.
- Upstream leaks a few hundred bytes per sample-rate change (Modulation's LFO shapes).
