---
name: plugin-check
description: Run this project's test loop (build, pluginval, plugincheck), read the results and fix what they find. Use after every change to the plugin's code, before telling the user a change is done, and whenever the user reports a sound, CPU, crash or save/reload problem.
---

# Testing the plugin without the user

The user cannot see your work until they open Bitwig, so every round trip that you can
replace with a test saves them a turn. Run the loop yourself, fix what it finds, and only
then hand over, with a short list of what to listen for.

## The loop

```
./scripts/test-all.sh          # build, then pluginval, then plugincheck
./scripts/build.sh             # just the build
./scripts/validate.sh          # just pluginval (STRICTNESS=10 before sharing; --no-gui skips window tests)
./scripts/check.sh [--quick]   # just plugincheck; --set "Name=0.7" holds a parameter (0..1)
```

plugincheck loads the built VST3 the way Bitwig does and writes `build/Release/plugincheck/report.md`,
`report.json` and a WAV of every render. Read the report, not only the console.

Done means: the build succeeds, pluginval passes, plugincheck has no FAIL, and every WARN is
either fixed or explained to the user in one line. A crash ends plugincheck early; the last
`running:` line names the test that crashed it.

## Reading each finding

| Finding | Usual causes | Where to look |
|---|---|---|
| NaN/inf (any test) | divide by a parameter that reaches 0; `log`/`sqrt`/`pow` of a negative; filter unstable near Nyquist or at full resonance; feedback ≥ 1; member never initialised | the stage that divides or feeds back; re-run with `--set "Param=0"` and `=1` to find the extreme that triggers it. Skill: `audio-numerics-review` |
| Output blows up / very hot | feedback or resonance without a limit; gains that multiply across stages; missing clamp on a parameter-driven gain | gain staging; add a clamp or soft limit where feedback is formed |
| Makes sound with silent input | noise source always on; DC from asymmetric shaping; buffers not cleared in `prepareToPlay` | the silence.wav render; DC filter after waveshapers |
| Output doesn't die away / notes don't stop | `getTailLengthSeconds()` too short; feedback loop; voice not freed on note-off; note-off for a note that started in the same block ignored; envelope release never reaches its end threshold | the impulse / chord renders; voice allocation and note-off handling |
| Possible clicks in a steady sine | a value jumping at block boundaries (parameter not smoothed); delay read index wrapping wrong; state reset inside `processBlock` | sine-1k.wav around the jumps. Skill: `audio-artifacts-debug` |
| Output changes with buffer size | phase/LFO/counter advanced by `getBlockSize()` or the `prepareToPlay` maximum instead of `buffer.getNumSamples()`; work done in fixed chunks without carrying the remainder; MIDI sample offsets ignored | every place that uses a block length; Bitwig sends varying sizes up to the maximum |
| Level or pitch changes with sample rate | a hard-coded 44100 or 48000; coefficients or delay lengths computed in the constructor instead of `prepareToPlay` | search the source for `44100`, `48000` and per-sample constants |
| Not repeatable | random source (fine if intended: say so); uninitialised members or buffers; `static` or global variables shared by every instance (two copies in one Bitwig project would interfere) | constructors, `prepareToPlay`, and any `static` in the DSP code |
| NaN or blow-up only while parameters move | coefficients recomputed from an unsmoothed value; a parameter reaching a range edge mid-ramp | the parameter-to-coefficient code; `--set` the suspect to its extremes |
| CPU: worst block far above the mean | allocation, `std::vector` resize, table or filter redesign, logging or a lock in `processBlock` on a parameter change | code that runs on parameter changes. Skill: `audio-performance-debug` |
| CPU: high mean | `exp`/`pow`/`sin`/`tanh` or divides per sample that could be per block; `double` maths; per-sample parameter conversion | the per-sample loop; move work to per-block and smooth the result |
| Save and reload FAIL | a value kept in a member variable instead of the APVTS; `setStateInformation` not restoring; parameter IDs changed | `getStateInformation` / `setStateInformation`; anything the UI changes that is not a parameter |
| Sound differs after reload | hidden state not saved (a mode, a loaded file path, a random seed) | add it to the state tree |
| Old audio after restart | delay lines, filter states or voices not cleared in `prepareToPlay` / `reset` | `prepareToPlay`; Bitwig restarts plugins whenever its audio settings change |
| Changed vs baseline | your change altered the sound | if the user did not ask for a sound change, find out why before reporting; if they did, describe what changed and ask them to listen |

pluginval failures name the test that failed. Common ones: state not restored (same fixes as above),
a bus layout the plugin claims but does not handle, the editor crashing when opened or closed
repeatedly, and work on the wrong thread. Skill: `validate-pluginval`; for JUCE thread-safety
issues, `juce-review`.

## Fixing

Fix one finding at a time and re-run the loop after each fix, so a result can be traced to its
cause. Never weaken a test, raise a threshold or skip a check to make it pass; if a WARN is
expected for this plugin (a noise generator makes silence.wav non-silent), say so in the report.

## The baseline

`tests/baseline` holds the renders the user accepted. Once it exists, plugincheck compares every
render with it, which is how a refactor or optimisation proves it left the sound alone.
Only the user decides that the sound is right: after they have listened in Bitwig and said so,
ask them to run (or approve) `./scripts/accept-baseline.sh`. Never run it on your own judgement.
Renders made with `--set` only compare with a baseline made with the same `--set`.

## What the tests cannot tell you

They do not judge whether it sounds good, check the UI's look, test CLAP builds (plugincheck
hosts the VST3), Bitwig's modulators and note expressions, or the CPU of many instances in a real
project. Hand those to the user as a short listening list (see CLAUDE.md, "Handing over").
