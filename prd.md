# Hypnos: product requirements

*Working name Hypnos, plugin code `Hypn` (fixed: never change it once projects are saved).
GPLv3. Formats: VST3, AU (Logic), CLAP, Standalone. macOS first; tested in Bitwig Studio.*

## What it is

An **atmosphere machine**: an audio effect that turns anything (a bass, a guitar, a pad, a
drum loop, or nothing at all) into evolving drones and spaces. At its heart is the original
engine of Befaco's Iroi module (filter, resonator, echo, ambience, its LFO and Randomize),
ported unchanged and checked bit for bit against the VCV Rack version. Around it: a slicing
sound-on-sound looper, deep tone shaping, more modulation, shimmer, a texture bed, scenes
that morph on their own, and a designed GUI.

## Rules

- Don't embed VCV Rack. Don't reuse Befaco panels, logos or the names Iroi/Oneiroi as the product's.
- GPLv3 throughout; keep upstream headers; credit Befaco, the OWL SDK and (later) the Surge Synth Team.
- No VST2. No App Store.
- No allocation, locks or I/O on the audio thread.
- Ask before major design decisions; build in small steps; test after every step (CLAUDE.md).
- If Surge wavetables are ever bundled: first-party only.

## The design

The interactive mockup (v5) is the reference for every control:
- Canvas: https://claude.ai/artifact/7mFYxmu3AWiaUCWmL9ueq3 (sources in `docs/mockup/`)
- Feature audit and decisions: https://claude.ai/artifact/9fkP2CfTRknGByojjvuBeT

**Main page**: header (presets, shared Key, Scenes A–D, undo/redo, MIDI learn); engine row
(Filter 1 with Level, Resonator, Echo, Ambience, each with its Mix slider; OUTPUT card with scope,
meters, Dry/wet, Output, LIMIT light, FREEZE, Kill tails, Kill feedback); looper with
4×4 slice pads; tabs: Tone, Resonator, Atmosphere, LFOs, Drift, Modulation, Scenes; Settings.

## Features and the step each arrives in

| Step | What | Status |
|---|---|---|
| 1 | **Engine port**: Iroi's filter (4 modes, 4 positions), resonator, echo, ambience, LFO 1 (7 shapes) with per-target depths, Randomize with depths/amount/slew and Undo random, host tempo as the module's clock, 32-sample latency reported, always-on safety limiter (−0.3 dBFS), null test against VCV's wrapper | **Done** (0.1.0) |
| 2 | **Looper**: sound-on-sound with feedback, reverse, ½×/1×/2×, undo last layer; buffer 10/30/60/120 s (allocated for the real sample rate); record input or post-FX; before or after the effects; SLICE mode: chop by regions (2–16), transients, grid or by hand (max 16), snap to zero, play modes (fwd, rev, ping, random, shuffle, drunk, MIDI), New order, Chance, Fade; pads on MIDI C1–D#2 (one-shot, gate, loop); loop audio saved in the project, as files or not at all | |
| 3 | **Tone**: Filter 1 families beside Iroi's own (Threes Company: Analog/sst-filters, Z-Plane, Airwindows Air); Filter 2 on the input, loop or output; EQ (cuts, shelves, bell) on one of those; Drive (7 types) before/after Filter 2; Low end (Keep dry below, Mono below); oversampling 1×/2×/4× | |
| 4 | **Resonator models** from Patter (String, Modal, Comb) beside Iroi's own; Note: Fixed / Key & scale / MIDI; shared Key and scale (top bar, Detect key); MIDI key split (Settings: C3, C4, off) | |
| 5 | **Modulation**: LFO 2 and 3 with the shape editor; the Follower (only on the LFOs tab; a source everywhere; LFO 1's Envelope follower shape reads it); Drift (4 lanes, Sway ratios, its own targets); mod matrix (16 slots, bipolar, Shift-click for both ways); macros M1–M8; right-click a knob to see and add modulation with a depth dial | |
| 6 | **Atmosphere and output**: Shimmer (interval, in key, inside echo/ambience/both, smooth), Texture bed (Circuit, Hiss, Air, Wind, Crackle, Tape; into the engine or the output; Circuit replaces the old Self-noise setting), Duck (input or sidechain), Width and Spread; FREEZE, Kill tails, Kill feedback, Dry/wet, Output, meters | |
| 7 | **Scenes**: A–D snapshots, XY morph, Glide, Journey (circle, figure 8, corners, wander; length, linger, smooth, size, sync); Journey X/Y as mod sources | |
| 8 | **GUI**: the designed window (mockup v5), three skins × light/dark, window sizes, tooltips; Settings (MIDI from host or a device, channel, key split, folders, loop audio, oversampling, buffer); preset browser with the 15 test presets (`docs/test-presets.csv`) | |
| 9 | **Polish**: CPU, factory presets, code signing, manual | |

The kit's rule is "custom UI last"; the GUI may move earlier if testing through Bitwig's
generic parameter list gets in the way.

## Decisions already made

- The original engine is always the default; added models are options.
- Two filters: Filter 1 in the engine (Iroi's + families, positions I–IV), Filter 2 on input/loop/output.
- Routing stays in several places (matrix, Drift's targets, right-click); the Follower lives in one place.
- No SHIFT button: every alternate control is visible.
- MIDI split: pads C1–D#2, resonator pitch from C3.
- Version 1 additions: Scenes + Journey, Shimmer, Ducking, Texture bed, Width.
- Randomize moves the real parameters (on the message thread, with the module's slew), so
  hosts, the UI and saved projects always match the sound. The firmware's own Random button
  is not pressed.
- The engine runs at the host's sample rate, as in VCV. The original was tuned at 48 kHz, so
  its top end differs slightly at other rates (plugincheck WARN). Option for later: run the
  engine at a fixed 48 kHz with resampling, which would also tie into oversampling.
