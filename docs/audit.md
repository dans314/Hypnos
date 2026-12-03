# Step 0 audit: porting Befaco Iroi to VST3 / AU / CLAP

Date: 2 Dec 2026. Nothing has been coded yet. This report covers the source, the licences and the decisions to make first.

---

## 1. What's in your zip, and what's missing

| | Finding |
|---|---|
| Zip version | Befaco plugin **v2.12.0 (unreleased)**. `src/Iroi.cpp` matches upstream `v2` HEAD **5774d41** (20 Oct 2026) byte for byte. |
| Your linked commit | **c06a414** "Adds Iroi module (#66)" (2 May 2026), the first version of Iroi. The zip is newer and has 33 lines of LED and random-slew fixes. **I'll port the zip's version.** |
| **Missing** | `libs/Iroi` and `libs/OwlProgram` are **empty** (git submodules aren't included in GitHub zip downloads). `Iroi.cpp` is only the Rack wrapper. All the audio DSP lives in those two submodules. |
| Fix | I fetched both from GitHub at the exact versions the zip expects: **Befaco/Iroi @ eaf407b** (2 Jul 2026, "Support lower sample rates in Filter") and **hemmer/OwlProgram @ 954d903** (24 Apr 2026). You don't need to send anything. |
| Sanity check | The Iroi DSP compiles with g++ (`-DVCV`) against 27 OwlProgram headers. It has no other dependencies: no CMSIS, no KissFFT, no Rack. |

---

## 2. Iroi signal chain

Everything below runs in **fixed 32-sample blocks**. The Rack wrapper buffers per-sample I/O into 32-sample blocks, which adds **32 samples of latency**.

```
L in ─┐ (÷5 V → ±1.0)                                        ┌─ ×5 V → L out
R in ─┤ (R normalled to L if unpatched)                      ├─ ×5 V → R out
      ▼                                                      │ (if R out unpatched: L out = 2.5·(L+R))
  input level follower (LED)                                 │
  input DC blocker                                           │
  Modulation (1 LFO, 7 shapes, block rate) ── modValue ──► all "Mod amount" targets
      │                                                      │
  [Filter @ pos 1] → Resonator → [Filter @ pos 2] → Echo → [Filter @ pos 3] → Ambience → [Filter @ pos 4]
      │                                                      │
  × outLevel (fade used by the hardware "save")              │
  output level follower (LED) ───────────────────────────────┘
```

- **Filter**: LP / BP / HP / comb. It has a VCA (`filterVol`), resonance and a little chaos noise, and can sit in any of 4 positions in the chain.
- **Resonator**: tune, feedback and dissonance, with a 50 ms buffer and a dry/wet control.
- **Echo**: a 4-tap stereo ping-pong delay from 10 ms to 6 s, with repeats, a DJ filter, a compressor in the feedback path and dry/wet. It quantises to the clock when SYNC is patched.
- **Ambience**: a Schroeder-style reverb with spacetime (size, tone and reverse below 50 %), decay, auto-pan and dry/wet.
- The firmware's `Ui` class also does DSP work: it computes the final filter cutoff from the knob, CV and mod values, with slew. It also runs the random-slew state machine and the output fade. So `Ui` has to be ported too, not just `Iroi`.

## 3. Ports, controls and state

**Audio**: 2 inputs (L, R, with R normalled to L) and 2 outputs (L, R, with a mono sum when R is unpatched).

**CV inputs (10)**

| Jack | Range | What it does |
|---|---|---|
| F.VCA, RESO, ECHO, AMB | 0..+5 V, normalled to +5 V | Multiplies that section's dry/wet fader (the fader becomes the CV attenuator) |
| FILTER CV | −5..+10 V → −0.5..1.0 | Feeds cutoff **and** resonance, each through its own CV amount. Cutoff spans 127 semitones per 10 V (≈1 V/oct) |
| RESONATOR CV | same | Tune and feedback |
| ECHO CV | same | Density and repeats |
| AMBIENCE CV | same | Spacetime and decay |
| SYNC | Schmitt trigger | External clock (tap tempo); quantises echo time and mod speed |
| RANDOM | Schmitt trigger | Same as the Random button |

**Controls: 50 Rack params**
- **Main (10 knobs)**: filter cutoff (10 Hz–22 kHz, log), resonance, resonator tune, resonator feedback, mod level, mod speed, echo density, echo repeats, ambience spacetime, ambience decay.
- **Faders (4)**: filter VCA, resonator dry/wet, echo dry/wet, ambience dry/wet.
- **Alt layer (6, Shift)**: mod type (Lorenz random, sine, ramp, inverted ramp, square, S&H, envelope follower), filter mode, filter position 1–4, resonator dissonance, echo filter, ambience auto-pan.
- **Mapping layers**: 8 mod amounts, 8 CV amounts and 8 random amounts. Each layer is shown when Map is on with the matching Map mode.
- **Buttons and switches**: Map mode (Random/CV/Mod), Shift (latching), Random, Map, and Clear (Shift+Clear clears the current CV or Mod mappings).
- **Context menu / JSON → become saved parameters or state in the plugin**: *Use native VCV randomisation* (bool), *Randomise slew time* (0–10 s, already a param), and the pending slew targets / randomise nonce (JSON). *Knob mode* only selects which layer the panel shows, so it becomes a GUI setting, not a parameter.

**`rack::` dependencies (all in `Iroi.cpp` and `OwlSDKIntegration.hpp`, none in the DSP)**
- Engine: `Module`, `config*`, `ParamQuantity` (custom display/entry for Hz and enums), `Param`, `Input` (`getVoltage`, `getVoltageSum`, `getNormalVoltage`, `isConnected`), `Output`, `Light`, `ProcessArgs`, `onAdd`, `onSampleRateChange`, `onRandomize`, `dataToJson`/`dataFromJson` (jansson), `APP->engine->getSampleRate()`, `APP->history` (undo action for slewed randomise).
- `rack::dsp`: `BooleanTrigger`, `SchmittTrigger`, `ExponentialFilter`. Also `random::uniform`, `clamp`, `string::f`, `WARN`/`DEBUG`.
- UI (all replaced): `ModuleWidget`, SVG panel, knobs, sliders and switches, `LightButton`, a custom nanovg/nanosvg LED drawer, menus and `ui::Slider`.

---

## 4. Licences

| Component | Licence | Notes |
|---|---|---|
| Befaco plugin source (`src/Iroi.cpp` etc.) | **GPL-3.0-or-later**, © VCV and contributors (Iroi wrapper by Ewan Hemingway) | Keep the notice in every file derived from `Iroi.cpp`. |
| `res/panels/*` (incl. `Iroi.svg`) | © **Befaco**, "used and distributed with permission" | **Not GPL. Don't reuse** (matches your plan). |
| `res/components/*` (incl. `res/components/iroi/*.svg` LED shapes, knobs) | © VCV, **CC BY-NC 4.0** | Non-commercial and not GPL-compatible. **Don't reuse.** |
| `LICENSE-dist.md` | Teensy Audio Library (MIT) | Only Noise Plethora uses it. **Not needed** for Iroi. |
| **Befaco/Iroi** (the DSP) | **GPLv3**: the repo ships the GPLv3 text **with no "or later" statement**, and the files have no per-file headers | Treat it as **GPL-3.0-only**, so ship the plugin as "GPLv3", not "or later". Authors per git history: Roberto Noris (hirnlego), Ewan Hemingway (hemmer). |
| **OwlProgram** (Rebel Technology OWL SDK) | **GPLv3**, plus `LICENSE_VCV.md` (contributors also allow a separate commercial licence for VCV) | We use it under GPLv3. Credit Martin Klang and the listed contributors. |
| **Surge XT** oscillators | **GPL-3.0-or-later** (per-file headers: Surge Synth Team; Vember Audio / Claes Johanson for 2004–2018) | Keep the headers unchanged. |
| sst-basic-blocks, sst-filters | GPLv3 (a few sst-basic-blocks headers are also MIT) | Surge oscillators need them. |
| tuning-library | MIT (Paul Walker) | Only if microtuning is kept. |
| **JUCE 9.0.6** (your starter kit) | **AGPLv3** or commercial (your kit's README says the same) | GPLv3 §13 explicitly allows combining GPLv3 code with AGPLv3 code; the JUCE part stays AGPLv3. For a plugin this mostly means "ship full source", which GPL already requires. *Not legal advice.* |
| VST3 SDK | **MIT since 3.8** (Oct 2025) | No GPL conflict. VST2 isn't involved. |
| CLAP, clap-juce-extensions | MIT | |
| App Store | — | Excluded, as you said. |

**Names and artwork**: the product name, bundle ID, 4-letter code and GUI must not use "Iroi", "Oneiroi" or Befaco artwork. The About box and `THIRD_PARTY_LICENSES` will credit "Contains DSP from Befaco's Iroi (Roberto Noris, Ewan Hemingway), the OWL SDK (Rebel Technology) and Surge XT (Surge Synth Team)". Naming the source to credit it is fine; branding the product with it is not.

---

## 5. Oneiroi

- **The Rack-side Oneiroi module is not available.** Befaco's own changelog (`docs/Oneiroi.md`) says v2.0.2 added DRM and moved it into VCV+. The `LICENSE_VCV.md` files describe a commercial licence "for VCV closed source and premium plugins, specifically the Befaco Oneiroi project". **No code can be used from it.**
- **However, the Oneiroi hardware firmware is public: github.com/Befaco/Oneiroi @ e048098 (Release 1.2.2, Nov 2025), GPL-3.0-or-later.** Its authors are Roberto Noris and Ewan Hemingway, the same people as Iroi. Iroi's effects are a newer fork of Oneiroi's (each effect file differs by 60–140 lines). The firmware already contains what Steps 2–3 ask for:
  - `Looper.h` / `LooperBuffer.h`: 5.46 s stereo at 48 kHz (2¹⁹ interleaved samples), with record-from-input or resample-the-output, start/length, varispeed and click-free fades.
  - `StereoSineOscillator.h`, `StereoSuperSaw.h` and `StereoWaveTableOscillator.h`. **The wavetable oscillator reads the looper buffer directly**, which is exactly your Step 3 idea.
  - A soft output limiter. Iroi doesn't have one.
- Because it's GPL and by the same authors, it's legally usable with credit. Whether to use it is a design decision (§8).

---

## 6. Surge XT oscillators

Surge @ 5bc43b6 (29 Nov 2026), `src/common/dsp/oscillators/`:

| Need | Surge class | Notes |
|---|---|---|
| Sine | `SineOscillator` (1,293 lines) | 32 shapes, unison, feedback |
| Supersaw | **`ClassicOscillator`** (1,004 lines) | BLIT saw/pulse, **up to 16 unison voices, detune, stereo width**. This is the classic Surge supersaw. (`ModernOscillator` also has unison, but Classic is the better fit.) |
| Wavetable | `WavetableOscillator` (909) + `Wavetable.cpp` | Mipmapped, band-limited tables |

**What they depend on**
- The base `Oscillator` takes `SurgeStorage*`, `OscillatorStorage*` and `pdata*`. The oscillators use only a small part of `SurgeStorage`:
  - sample-rate fields (`samplerate`, `dsamplerate_os`, `…_inv`)
  - the pitch tables `note_to_pitch*` (12-TET or tuned, MTS-ESP aware)
  - `sinctable` (the BLIT/FIR interpolation tables built in the `SurgeStorage` constructor)
  - `rand_`
  - `getPatch()` (for the "character" filter)
- They read parameters through `oscdata->p[n]` (`Parameter`: `val`, `deform_type`, `absolute`, `extend_range`, `get_extended`). The wavetable oscillator also reads `oscdata->wt`.
- Headers: sst-basic-blocks (Lag, BlockInterpolators, FastMath, QuadratureOscillators, SIMD ops, drift/unison character), `vembertech/lipol`, `BiquadFilter` (sst-filters), `DSPUtils`, tuning-library, and SSE2 (SIMDE on Apple Silicon).
- They run at **2× oversampling** (`BLOCK_SIZE_OS`). Surge's voice does the decimation, not the oscillator, so we must supply the half-band downsampler ourselves.
- `SurgeStorage.h` itself pulls in the whole engine (patch model, FX, modulation routing, XML, filesystem, MTS-ESP, Lua). **Don't include it.**

**Recommended extraction**
1. Add Surge as a **pinned git submodule** and compile only `SineOscillator.cpp`, `ClassicOscillator.cpp`, `WavetableOscillator.cpp`, `Wavetable.cpp` and their direct helpers, **unmodified**.
2. Write a small **`surge-osc-shim/`** with its own `SurgeStorage.h` / `Parameter.h` that provides only the fields above. The `sinctable` initialisation is copied verbatim from `SurgeStorage.cpp`, keeping its header. It gives 12-TET by default and tuning-library/MTS-ESP later if wanted. The include path makes the oscillators pick up the shim instead of Surge's real headers.
3. Wrap each oscillator in a voice: pitch, bend, MPE per-note pitch, the 2× half-band decimator, a level control and an on/off toggle.
4. **Wavetable from the live looper**: Surge's oscillator reads a band-limited, mipmapped table and cannot read a raw buffer. "Live" therefore means: copy loop audio into frames → build mipmaps on a background thread into a pre-allocated spare table → swap it in at a block boundary. Expect the table to lag the recording by about 50–100 ms, with no aliasing. (Oneiroi's own wavetable oscillator reads the buffer sample by sample: truly live, but not band-limited.)
5. **Bundled tables**: only Surge's first-party `resources/data/wavetables/` (202 files), never `wavetables_3rdparty/` (731). I'd ship `Basic/` and `Generated/` and leave out `Waldorf/` and `Sampled/` until we've confirmed where they came from.
6. **CPU warning**: 3 oscillators × polyphony × up to 16 unison voices × 2× oversampling adds up quickly. I'll cap voices/unison sensibly and measure with plugincheck.

---

## 7. Other risks found in the DSP

1. **Global state shared between instances**. Owl's `randf()` uses one global xorshift seed (`r32seed`), and `OwlSDKIntegration.hpp` has globals (`errorcode`, static string buffers). Two plugin instances on different audio threads would share them. That's a data race and breaks repeatability. Fix: give each instance its own RNG (a small patched `basicmaths` with per-instance state).
2. **Randomness** (filter chaos noise, the Lorenz "random" mod shape, the Random button) means the null test needs identical seeds, with the reference rendered in its own process.
3. **Sample-rate changes** destroy and re-create the DSP objects (allocation). That's fine in `prepareToPlay`. `Ui` is deliberately not re-created (upstream comment: "causing hard to debug memory issues"), so I'll check that path under ASan. `~Iroi` never frees its two DC blockers (a small leak on each sample-rate change), and `outputDcFilter_` is created but never used.
4. **Hardware behaviour that runs inside Rack too**: holding **Map for 2 s** triggers the hardware "save". In Rack that saves nothing but **fades the output out and back in** (about 10 ms). The plugin won't forward a Map long-press.
5. **Some constants assume 48 kHz** (internal clock / LFO base). Iroi already runs at any Rack rate, and the 2 Jul 2026 upstream fix covers the filter at low rates. plugincheck's 44.1–192 kHz tests will confirm the rest.
6. **Latency**: 32 samples, reported to the host.

---

## 8. Decisions

**Decided (my call, as your spec asks: tell me if you disagree)**

- **Step 1 approach: extract, not rack-shim.** The DSP (Befaco/Iroi + OWL SDK) is already plain C++ with no `rack::` dependency. Only the 850-line wrapper and the OWL glue use Rack, and most of that is GUI and plumbing we're replacing anyway. So:
  - vendor Befaco/Iroi and OwlProgram **unmodified** as pinned submodules;
  - replace `OwlSDKIntegration.hpp` with a host-neutral version;
  - rewrite the wrapper's logic as a plain C++ `IroiEngine` (parameter mapping, 32-sample blocking, CV scaling, buttons, slewed randomise).

  A rack-shim would mean emulating `Module`/`Param`/`Light`/JSON/history only to throw them away, and it would drag per-sample, voltage-based Rack semantics into the plugin. Leaving the DSP untouched also makes the null test meaningful and lets you merge future Befaco fixes.
- **Null test**:
  - **Reference**: Befaco's unmodified `Iroi.cpp`, compiled headless against VCV Rack's open-source engine code (GitHub, GPLv3; `vcvrack.com` SDK downloads are blocked from my environment), driven sample by sample.
  - **Comparison**: the port is fed the same input, parameters and seed.
  - **Pass**: bit-identical, or residual ≤ −120 dBFS. Renders cover an impulse, a sweep, noise and a drum loop × all 4 filter positions × 4 modes × extremes × CV inputs × 44.1/48/96 kHz.
  - **Optional**: a final check against a real VCV Rack render from your machine.
- **Plugin format**: an **effect that also takes MIDI**: VST3 *Fx* with an event input, AU type **`aumf`** (music effect; Logic lists it under MIDI-controlled effects) and CLAP *audio-effect* with a note input port.
  - Limits: in some hosts (e.g. Ableton Live) you have to route a MIDI track to the effect by hand. AU builds only run in Logic and other AU hosts, not Bitwig.
  - If a host you care about can't feed MIDI to effects, we can add an instrument-type build from the same code later.
- **Starter kit conventions**: I'll follow them. That means JUCE 9.0.6, C++20, APVTS with versioned IDs, `Source/dsp/` stages, the test loop and `prd.md` written from your spec. I'll add `AU` to `FORMATS` (the kit leaves it out because Bitwig doesn't load AU) and turn on CLAP.

**Your answers (2 Dec 2026)**
- **Oscillators: Surge XT for all three**: Sine, Classic (unison supersaw) and Wavetable, extracted through the shim in §6. The looper-as-wavetable mode uses band-limited snapshots refreshed every ~50–100 ms.
- **Looper: written new to the spec**: 10 s stereo, pre-allocated for 192 kHz. Ideas from Oneiroi's fade and resample handling will be credited where used.
- **macOS builds: GitHub Actions CI** on macOS, Windows and Linux runners, with pluginval. Local Linux builds happen here between pushes.
- **Name: undecided.** I'll use a neutral working title. The final name **and the 4-letter plugin code must be fixed before you save a real Bitwig project with the plugin**, because changing the code later makes hosts treat it as a different plugin.

**Scope changes from the GUI review (2 Dec 2026, evening)**
- **Oscillators removed.** The plugin is now a drone-making *effect*. That replaces the Surge oscillator decision above and drops Step 3. MIDI input is now only needed for MIDI learn/CC and clock, so the plugin can be a plain audio effect. That's simpler and every host supports it.
- **Extra filter models from your Threes Company plugin** (`/Volumes/Mementos/Threes Company`, GPLv3, yours). The filter gets four families:
  - **Engine**: Iroi's own LP/BP/HP/Comb, kept for the null test.
  - **Analog**: 15 sst-filters models (Vember Classic and Ladder, Fast and Cascade SVF, K35, Diode and Vintage Ladder, Cutoff and Resonance Warp, OB-Xd 2-pole, 4-pole and Xpander, Tri-pole, Comb, Sample & Hold), each with its variants.
  - **Z-Plane**: your 20 morphing designs.
  - **Air**: Airwindows Z, X and Y series.
  
  Licences to add: sst-filters (GPLv3) and Airwindows (MIT).
- **Oversampling** 1×, 2× or 4×, a saved setting. Latency is reported per setting.
- **Modulation**:
  - **LFO 1** is Iroi's own (7 shapes, level, speed).
  - **LFO 2 and LFO 3** are standard LFOs that run free or synced.
  - **Drift** is a bank of 6 free-running LFOs, fastest to slowest, with a shared Rate and Spread (inspired by ØCHD).
  - Plus an envelope follower and 8 macros.
- **Mod amounts** go positive, negative or both ways (bipolar). Right-clicking a knob lists its sources and lets you assign a new one, which opens a depth dial.
- **Look**: Befaco's colour scheme (black/white/grey, red accents, white value pills), light and dark themes, layout ideas from Patter and DC19. No Befaco artwork, logo or names.

**Scope changes, round 3 (2 Dec 2026, late)**
- **MIDI input is needed again.** Slices can be played from MIDI notes. So the plugin is an effect that also takes MIDI: VST3 Fx with an event input, AU `aumf`, CLAP audio-effect with a note port. The host limits noted earlier apply again.
- **Looper**:
  - Sound-on-sound with feedback, undo-last-layer and reverse; speed ½×, 1× or 2×.
  - **Slice mode**: 4, 8, 16 or 32 slices, or cuts at transients (AUTO).
  - **Play modes**: forward, reverse, ping-pong, random, shuffle (each slice once per pass), drunk walk, or MIDI only.
  - Step rate, Chance and Fade.
  - **MIDI map**: C1 = slice 1, with one-shot, gate or loop playback.
  - Looper sources (Playhead, Slice number, Slice trigger) feed the matrix.
- **Tone**:
  - The filter can apply to the **input, inside the engine (positions I–IV), the loop and/or the output**.
  - Plus a **5-band EQ with tilt** (applies to input, loop and/or output) and **drive**: Threes Company's 7 types, before or after the filter.
  - Plus a **self-noise** setting for the filter's chaos noise above about 75% resonance.
- **Pages (tabs)**: Tone, LFOs, Drift, Modulation.
  - **LFOs**: LFO 1 is Iroi's engine mod: Type morphs smoothly through 7 shapes, 1 Hz at noon, 80 Hz max, synced 1/16 to 16×. LFO 2 and LFO 3 are drawn LFOs with a point/draw/line/curve/step/erase editor and a choice of segment curve. Also the follower.
  - **Drift** mirrors Threes Company's Sway page, with six lanes instead of three bands.
  - **Modulation** holds the sources, the matrix (with direction and a "via" scaler per row) and macros.
- **Iroi's Shift functions**: every alternate function is its own parameter. A latching on-screen SHIFT button flips the big knobs to their alternates (it isn't the Shift key, because that means fine-adjust). The other Shift actions:
  - Shift + Random → Undo random.
  - Shift + Map → Clear modulation.
  - Shift + Map + Random → Reset engine.
  - Holding Random morphs, and the hold time sets the slew.
  - Map's 2-second save is dropped.
  - A Random amount switch (Low/Mid/High) follows the firmware and the schematic's `RANDOMAMOUNTSW`.
- **Auto-pan** can also sync to the loop length, as Befaco's manual describes.
- **Skins**: three from the "Mystic Voyage" palette (#36213E, #554971, #63768D, #8AC6D0, #B8F3FF) in a Patter-like layout:
  - **Day** is light.
  - **Night** is dark plum.
  - **Tide** is dark teal, matching the dimmed swatches in the palette screenshot.

**Round 4 (2 Dec 2026, night)**
- **Tentative name: Hypnos** (plugin code `Hypn`). Check KVR and the stores for clashes before release.
- **Settings button** in the bottom bar opens a panel with:
  - **Oversampling** 1×, 2× or 4×.
  - **Mode**: light or dark.
  - **Skin**: Plum, Tide or Slate, each in light and dark.
  - **Window size** and **loop buffer length**.
  - **Self-noise** and **tooltips** on/off.
  - Build info, licences, and Reset engine.
- **Drift: four lanes**, at Sway's own ratios: φ, √2, 1 and π/4, fastest first. "Motion now" is one strip per lane. "What Drift moves" is six editable slots, each a target, a lane (Σ = all four, or D1–D4) and a bipolar amount. The defaults are Cutoff, Morph, Tune, Density, Spacetime and Pan.
- **Chopping, MPC-style, up to 16 slices**:
  - **Methods**: regions (2, 4, 8, 12 or 16), transients (threshold and minimum gap), grid (1/4, 1/8 or 1/16) or manual cuts.
  - Snap to zero crossings.
  - **A 4×4 pad grid** in MPC order, MIDI C1–D#2.
  - **Playback**: play modes plus a Re-roll button for a new random order; MIDI one-shot, gate or loop.
- **Modulation page** copies Threes Company's Mod page: 16 slots in two columns, each with Source, Target, a bipolar amount (right = up, left = down, Shift-click = both ways), activity meter, randomize and copy/paste, plus randomize for the whole matrix. Sources and targets are Hypnos's own. Macros M1–M8 sit in a strip above the slots.

**MIDI input and folders (added to Settings)**
- **MIDI input: from the host (default) or directly from a device**, plus a **channel filter** (Omni or 1–16).
  - **Device mode** lets Hypnos be controlled while it sits on an audio track with no host routing.
  - Device mode uses JUCE's MIDI device input on its own thread, passed to the audio thread through a lock-free queue.
  - Trade-offs: those notes aren't recorded or seen by the host; timing is close but not sample-accurate; on Windows some drivers let only one app open a port.
  - The channel filter applies to both sources and covers slices, MIDI learn and MIDI mod sources.
- **Folders** for Presets, Loops and LFO shapes, default `~/Documents/Hypnos/…`. Each has "Change…" and "Show in Finder", plus "Reset folders to defaults". Folders and look are global settings, stored in the user's settings file, not the project.
- **Loop audio** can be kept in the project, saved as WAV files in the Loops folder (the project keeps a link), or not saved.

**Loop buffer: what a longer buffer costs**
- **CPU while playing: none extra.** Reading and writing one buffer position per sample costs the same at 10 s or 10 minutes.
- **Memory** (stereo, 32-bit float):
  - Per second: 0.35 MB at 44.1 kHz, 0.38 MB at 48 kHz, 0.77 MB at 96 kHz, 1.54 MB at 192 kHz.
  - Keeping the previous layer for "Undo last layer" doubles it.
  - Every Hypnos instance has its own buffer.

  | Buffer | 48 kHz | 96 kHz | 192 kHz |
  |---|---|---|---|
  | 10 s | 3.8 MB | 7.7 MB | 15 MB |
  | 30 s | 11.5 MB | 23 MB | 46 MB |
  | 60 s | 23 MB | 46 MB | 92 MB |
  | 120 s | 46 MB | 92 MB | 184 MB |
  | 300 s | 115 MB | 230 MB | 461 MB |
- **One-time costs.** These grow with the buffer length:
  - Allocating and clearing the buffer, done in `prepareToPlay` or on a background thread, never the audio thread.
  - Transient detection when chopping, run on a background thread (about 3 million samples per minute at 48 kHz; quick).
  - Drawing the waveform, using a cached overview.
  - Saving and loading. Only the recorded part is saved, ideally as 24-bit or lossless-compressed, so a 60 s loop adds roughly 10–20 MB to the project.
- **Plan change.** The buffer used to be pre-allocated for 192 kHz. Instead it's allocated for the session's actual sample rate in `prepareToPlay`, at the length chosen in Settings. Changing the length re-allocates on the message thread and swaps the buffer in safely.
- **Recommendation:** 10, 30, 60 and 120 s, with 30 s as the default. Over 120 s, memory at high sample rates and project size become the real cost.

**Build and test environment**: I can build and test **Linux** VST3/CLAP here: JUCE and pluginval come from GitHub, and your kit's plugincheck also compiles on Linux. The shell on your machine is a Linux VM without cmake or network access, so it **can't build macOS**. For macOS (AU, Bitwig, codesign) there are two options: you run `./scripts/test-all.sh` on your Mac, or we use GitHub Actions (which you asked for anyway) with macOS, Windows and Linux runners.

**Round 5: after the feature audit (2 Dec 2026, late night)**
- **The original engine stays whole and is always the default**: Iroi's filter, resonator, echo and ambience, unchanged. The Threes Company and Patter models are extra options.
- **Filters: two.** Filter 1 is in the engine: Iroi's own filter plus the Threes Company families, at positions I–IV, with its Level (the module's filter VCA) on the card. Filter 2 is on the Tone tab and sits on the input, the loop or the output (one place at a time). The EQ also sits in one of those three places; its tilt control is gone (it duplicated the shelves). Drive sits before or after Filter 2. A new **Low end** card has Keep dry (lows skip the effects) and Mono below.
- **Routing: the separate ways to modulate stay** (matrix, Drift targets, right-click). **The follower lives only on the LFOs tab**; Drift's Follow knob is gone. The follower is a source everywhere.
- **SHIFT button dropped**: every alternate is its own visible control. Filter Mode shows as the Morph knob's label when the Engine family is chosen.
- **MIDI key split** in Settings: pads on C1–D#2, resonator pitch from C3 (C4 or off as options).
- **Main page**: the per-effect dry/wet faders moved into each card as Mix sliders. A new **OUTPUT** card has a scope, L/R meters, Dry/wet, Output, a safety-limiter light, **FREEZE**, **Kill tails** and **Kill feedback**. The header shows the shared **Key** and **Scenes A–D** (replacing A/B compare). Undo random is an icon button.
- **New tabs**: **Atmosphere** (Shimmer in the echo or ambience feedback, Texture bed, Duck with an input or sidechain source, Width and Spread) and **Scenes** (XY morph, four scenes, Journey auto-morph). Texture's Circuit type replaces the Self-noise setting. A sidechain input bus is needed for Duck.
- **Key and scale are shared** by the resonator, shimmer and slice pitch. The resonator's "Follow input" is renamed "Detect key" so it isn't confused with the follower.
- **Slices**: Re-roll is renamed **New order**, with a shuffle icon, because it reorders slices and changes no settings.
- **15 test presets** are defined in the "Hypnos — Test Presets" sheet (what to feed, what to listen for, key settings, and which features each needs). They become factory preset files once the parameters are final.
- **Repo for builds**: github.com/dans314/Hypnos.
- **Still open**: the final name and 4-letter plugin code.
