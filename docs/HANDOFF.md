# Hypnos: project summary and handoff

*Last updated 3 Dec 2026, at the end of the build of step 1 (version 0.1.0); macOS build verified the same night.
Read this first in any new chat about Hypnos, then `prd.md` and `CLAUDE.md`.*

## 1. What Hypnos is

An **atmosphere machine**: an audio effect (VST3, AU, CLAP, Standalone; GPLv3; macOS first,
tested in Bitwig Studio) that turns any input into evolving drones and spaces. Its heart is
the original engine of **Befaco's Iroi** module: filter (4 modes, 4 positions in the chain),
resonator, echo, ambience, its LFO and Randomize. It is ported unchanged from Befaco's VCV
Rack plugin and checked bit for bit against it. Around that engine come a slicing
sound-on-sound looper, deep tone shaping, more modulation, shimmer, a texture bed, scenes that
morph on their own, and a designed GUI (steps 2–9 in `prd.md`).

The owner describes plugins in plain words and tests them in Bitwig. They don't read code:
explain results in plain language, and test your own work first (`CLAUDE.md`).

## 2. Where everything is

| What | Where |
|---|---|
| Project folder on the Mac | `/Volumes/Mementos/PluginDev/Hypnos` (a git repo, branch `main`) |
| Backup of everything at the end of step 1 | `/Volumes/Mementos/PluginDev/Backups/Hypnos-backup-2026-12-03.zip` |
| GitHub | `github.com/dans314/Hypnos`: empty until the owner pushes (section 6) |
| Starter kit it was made from | `/Volumes/Mementos/PluginDev/vst-starter-kit` |
| Owner's own plugins used as sources | `/Volumes/Mementos/Threes Company` (filters, drive, Sway, mod page), `/Volumes/Mementos/Patter` (resonator models, scales, shimmer/pitch, duck, spectral) |
| Interactive GUI mockup v5 (the design reference) | https://claude.ai/artifact/7mFYxmu3AWiaUCWmL9ueq3 (sources in `docs/mockup/`) |
| Feature audit, with the owner's decisions ticked | https://claude.ai/artifact/9fkP2CfTRknGByojjvuBeT |
| Testing quick start (how the owner tests each build) | https://claude.ai/artifact/CdDonacJh5pT9naV2eCH3f |
| 15 test presets with a Pass/Fail column | https://claude.ai/artifact/MHujZeVQSu47cfnwJw1d9z (copy: `docs/test-presets.csv`) |
| Step 0 audit (sources, licences, risks, all decisions by round) | claude.ai Project "Befaco Iroi vst idea", doc `claude/Step0-Audit-Report.md` (copy: `docs/audit.md`) |
| This handoff | `docs/HANDOFF.md`, and the same Project, doc `claude/Hypnos-Handoff.md` |

## 3. Status

**Step 1 is built and tested on Linux and on the owner's Mac** (Apple Silicon, 3 Dec 2026,
`./scripts/test-all.sh`): on macOS the null test matched VCV Rack in every case, pluginval
passed and plugincheck had no FAIL. CPU at 128-sample buffers and 48 kHz: mean 1.1 %, worst
block 2.8 % of one core; with every knob moving at random the output peaks at −0.3 dBFS (the
limiter's ceiling). Listening tests in Bitwig are next.

What 0.1.0 does:
- The full Iroi engine with all of the module's controls as parameters (41 in total, section 8).
- **Randomize** and **Undo random** (with per-knob random depth, Low/Mid/High amount and the
  module's slew). They move the real parameters, so Bitwig, the UI and saved projects match the sound.
- **Sync to host tempo**: Bitwig's quarter notes drive the module's SYNC input (echo and LFO).
- An always-on **safety limiter** at −0.3 dBFS (the engine's feedback can run past 0 dBFS by design).
- 32 samples of latency, reported to the host; bypass keeps the same delay.
- The UI is JUCE's generic parameter list (placeholder until step 8).

Test results at the end of step 1 (Linux; the Mac run matched):

| Test | Result |
|---|---|
| Build | No warnings in Hypnos's own code |
| Null test (20 cases: every filter position and mode, all 7 LFO shapes, extremes, 44.1/48/96/192 kHz, host clock, Random button) | **Bit-identical** to the VCV module's own wrapper logic |
| pluginval, strictness 10, with window tests | Passed 8 runs out of 8 (each with a new random seed) |
| plugincheck | No FAIL. One WARN, below |
| AddressSanitizer + UBSan fuzzing of the engine (random parameters, odd block sizes, 44.1–192 kHz, repeated rebuilds) | Clean |

The one plugincheck WARN, **"Sample rates"**: at default settings the level at 12 kHz differs by
up to 13 dB between 44.1 and 96 kHz. Iroi's DSP was tuned at 48 kHz and behaves the same way in
VCV Rack. Fixing it means changing the DSP (breaking the match with VCV) or running the engine
at a fixed 48 kHz with resampling. That is a decision for the owner, logged in `prd.md`.

Fixed along the way (worth knowing for bug hunts):
- Four upstream Iroi memory bugs, patched by `patches/iroi-memory-fixes.patch` (details in
  `patches/README.md`). One of them, an out-of-bounds read in the comb filter, crashed
  pluginval's parameter fuzzing about one run in four. These fixes are worth offering to Befaco.
- The OWL SDK shared one random seed across every instance in the process, so a second Hypnos
  changed the first one's random LFO and filter noise, and a reloaded project sounded different.
  Each instance now has its own sequence (`Source/dsp/iroi/owl_basicmaths.c`).
- The firmware's own Random button is not pressed: in VCV it only lights an LED and starts a
  hidden slew that saved projects cannot capture.

## 4. How the owner tests a build

On the Mac, in Terminal:

```
cd /Volumes/Mementos/PluginDev/Hypnos
./scripts/test-all.sh
```

That builds (the first time downloads JUCE, Iroi and the OWL SDK: allow 10–15 minutes),
runs the null test, pluginval and plugincheck, and copies the VST3, AU and CLAP into
`~/Library/Audio/Plug-Ins/`. Then in Bitwig: Settings > Locations > Rescan, and load Hypnos.
For an updated build that Bitwig already has loaded: change the buffer size in Settings > Audio
and apply, or restart Bitwig. Recommended: Settings > Plug-ins > Plug-in Hosting Mode >
"Individually".

What to listen for in step 1:
1. Load it on a pad or guitar: you should hear filter, resonator, echo and ambience at once
   (defaults: resonator 30%, echo 35%, ambience 40%).
2. Sweep **Filter cutoff** fast, and switch **Filter position** I–IV: no crackle or clicks.
3. Press **Randomize** a few times: the knobs glide to new places over the Random slew time
   (0.2 s by default); **Undo random** glides back, and pressing it again redoes.
4. Play Bitwig's transport at different tempos with **Echo density** around the middle: the
   echo follows the tempo. Turn **Sync to host tempo** off and it runs free.
5. Push **Echo repeats** and **Ambience decay** to the top: it can build up and hold, but the
   output never goes above −0.3 dBFS.
6. Save the project, close it, reopen it: every knob comes back and nothing randomizes.

## 5. How to continue in a new chat

1. Work in the same claude.ai Project ("Befaco Iroi vst idea") so its docs are available,
   or attach this file.
2. Give the chat the code. Either:
   - attach the GitHub repo `dans314/Hypnos`, once it has been pushed (section 6); or
   - connect the Mac folder `/Volumes/Mementos/PluginDev/Hypnos` from the Claude desktop app.
3. Ask Claude to read `docs/HANDOFF.md`, `prd.md` and `CLAUDE.md` before changing anything.
4. For bug fixes, describe what you heard or saw with the template below. Claude should
   reproduce it with the tests (`./scripts/test-all.sh`, or `./scripts/check.sh --set "Name=value"`),
   fix it, keep the null test bit-identical, and hand over in the `CLAUDE.md` format.
5. For the next feature, continue with step 2 (the looper) in `prd.md`.

A prompt to paste into the new chat:

> I'm continuing Hypnos, my atmosphere plugin built on Befaco Iroi's engine. Read
> docs/HANDOFF.md, prd.md and CLAUDE.md in the repo (or the Project doc
> claude/Hypnos-Handoff.md) before doing anything. I've tested build 0.1.0 in Bitwig;
> here is what I found: [your notes]. Fix these one at a time, run the full test loop after
> each fix, keep the null test bit-identical, and tell me what to listen for.

Bug report template:

> **Build**: 0.1.0 (or the commit) · **Host**: Bitwig version, VST3 or CLAP · **Buffer / sample rate**:
> **What I did**: … · **What I heard or saw**: … · **What I expected**: …
> **Settings** (screenshot of the parameter list, or the preset) · **Every time, or sometimes?**

## 6. Getting the code onto GitHub

Claude could read `dans314/Hypnos` but was refused permission to push: the Claude GitHub App
isn't installed for that repository. Either:
- push it yourself, once, in Terminal (macOS asks you to sign in to GitHub the first time):
  ```
  cd /Volumes/Mementos/PluginDev/Hypnos
  git push -u origin main
  ```
- or let Claude push in future chats: install the Claude GitHub App for the repo
  (https://github.com/apps/claude/installations/select_target), or reconnect GitHub in
  claude.ai settings.

Once the code is on GitHub, every push runs `.github/workflows/build.yml`: macOS universal
VST3/AU/CLAP/Standalone builds (ad-hoc signed), the null test, pluginval and plugincheck, and
the zipped plugins are kept as the **Hypnos-macOS** artifact on the run's page.

## 7. Decisions so far (all rounds)

- **Rules**: don't embed VCV Rack; GPLv3; keep upstream headers and credit Befaco, the OWL SDK and
  (later) the Surge Synth Team; no Befaco artwork and no "Iroi"/"Oneiroi" as the product name;
  VST3, AU and CLAP only (no VST2); never the App Store; no allocation, locks or I/O on the audio thread;
  ask before big design decisions; build in small steps and test after each.
- **Name** Hypnos, plugin code `Hypn` (final). The company name, manufacturer code and bundle ID
  prefix are still the starter kit's placeholders ("Your Name", `Ynam`, `com.yourname`):
  set them **before** the first real project is saved, because hosts identify plugins by them.
- **Port approach**: extract Iroi's DSP and rewrite the VCV wrapper as plain C++ (no Rack shim); null test.
- **Format**: an effect that also takes MIDI (VST3 Fx with MIDI in, AU `aumf`, CLAP audio effect).
- **No oscillators**: Hypnos is an effect.
- **The original engine is always the default**; added models are options.
- **Two filters**: Filter 1 in the engine (Iroi's own plus Threes Company's Analog, Z-Plane and
  Air families; positions I–IV; Level); Filter 2 on the input, loop or output. EQ on one of
  those three places; Drive before/after Filter 2; Low end card (Keep dry, Mono below).
- **Routing** stays in several places (matrix, Drift's targets, right-click); the **Follower**
  lives only on the LFOs tab and is a source everywhere.
- **No SHIFT button**: every alternate control is visible.
- **MIDI**: from the host or straight from a device, channel filter; key split with pads on
  C1–D#2 and resonator pitch from C3.
- **Looper**: sound-on-sound plus MPC-style chopping (max 16 slices), pads, play modes,
  New order (renamed from Re-roll); buffer 10/30/60/120 s, default 30 s, memory only (no CPU cost).
- **Version 1 additions**: Scenes A–D with Journey; Shimmer; Ducking (input or sidechain);
  Texture bed (Circuit replaces the Self-noise setting); Width and Spread; Freeze; Kill tails and
  Kill feedback; the output section with a safety limiter.
- **Look**: Mystic Voyage palette, Patter-style layout, skins Plum/Tide/Slate × light/dark.
- **Builds**: GitHub Actions for macOS; local builds on the Mac with the kit's scripts.

## 8. Parameters in 0.1.0 (IDs never change)

All knobs are 0..1 as on the module unless noted.

| Group | ID | Name | Default |
|---|---|---|---|
| Filter 1 | `f1_cutoff` | Filter cutoff (10 Hz–22 kHz, log) | 0.75 (≈3.2 kHz) |
| | `f1_resonance` | Filter resonance (chaos noise above ~75%) | 25% |
| | `f1_mode` | Filter mode: Low-pass, Band-pass, High-pass, Comb | Low-pass |
| | `f1_position` | Filter position I–IV (before resonator / echo / ambience / end) | I |
| | `f1_level` | Filter level (the module's F.VCA fader) | 100% |
| Resonator | `reso_tune`, `reso_feedback`, `reso_dissonance`, `reso_mix` | | 50%, 40%, 10%, 30% |
| Echo | `echo_density`, `echo_repeats`, `echo_filter` (50% = off), `echo_mix` | | 45%, 40%, 50%, 35% |
| Ambience | `amb_spacetime` (<50% reverses), `amb_decay`, `amb_autopan`, `amb_mix` | | 80%, 55%, 50%, 40% |
| LFO 1 | `lfo1_level`, `lfo1_speed`, `lfo1_shape` (Random, Sine, Ramp, Inverted ramp, Square, S&H, Envelope follower) | | 0%, 50%, Random |
| | `lfo1_to_cutoff`, `_resonance`, `_tune`, `_feedback`, `_density`, `_repeats`, `_spacetime`, `_decay` | LFO 1 depth per target | cutoff 50%, others 0% |
| Randomize | `rnd_go` (Randomize), `rnd_undo` (Undo random) | momentary buttons | off |
| | `rnd_amount` | Low / Mid / High (×0.5 / ×1 / ×1.5 of each depth) | Mid |
| | `rnd_slew` | Random slew, 0–10 s | 0.2 s |
| | `rnd_cutoff`, `_resonance`, `_tune`, `_feedback`, `_density`, `_repeats`, `_spacetime`, `_decay` | Random depth per knob | 50% |
| Clock | `sync_host` | Sync to host tempo | on |

## 9. Code map

| File | What it does |
|---|---|
| `Source/dsp/iroi/IroiEngine.h/.cpp` | Drives Iroi exactly as VCV's `Iroi.cpp`: mapping, 32-sample blocks, buttons, per-instance random state |
| `Source/dsp/iroi/OwlHost.cpp` | Host bridge for the OWL SDK (replaces Befaco's `OwlSDKIntegration.hpp`) |
| `Source/dsp/iroi/owl_basicmaths.c` | OWL SDK maths with a per-thread, swappable random seed |
| `Source/dsp/SafetyLimiter.h` | Output limiter, −0.3 dBFS |
| `Source/Params.h/.cpp` | Parameter IDs and layout |
| `Source/PluginProcessor.*` | processBlock, host sync pulses, Randomize/Undo (message-thread timer), bypass delay, state |
| `Source/PluginEditor.*` | Placeholder generic editor |
| `tests/null/NullTest.cpp` | The VCV wrapper's logic, copied, vs `IroiEngine`; each render in its own process |
| `patches/iroi-memory-fixes.patch` | Upstream bug fixes, applied by CMake after download |
| `CMakeLists.txt` | Identity block at the top; downloads JUCE, Iroi, OWL SDK, clap-juce-extensions |

## 10. Known issues and next steps

- Listening tests in Bitwig (section 4) not yet reported.
- The company name, manufacturer code and bundle ID are placeholders (section 7).
- Sample-rate dependence of the original DSP (plugincheck WARN), owner's call.
- Upstream leak of a few hundred bytes per sample-rate change (Modulation's LFO shapes).
- Next feature: **step 2, the looper** (`prd.md`).
