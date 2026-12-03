# Hypnos

An atmosphere machine: an audio effect that turns anything into evolving drones and spaces,
built on the original engine of Befaco's Iroi module (filter, resonator, echo, ambience, LFO,
Randomize), ported unchanged and checked bit for bit against the VCV Rack version.
VST3, AU, CLAP and Standalone. GPLv3.

**Status: step 1 of 9** (0.1.0). The original engine runs as a plugin with Randomize,
host-tempo sync and a safety limiter. The designed GUI and the new features come in later
steps: see `prd.md`. Until then the plugin shows a plain list of its parameters.

Starting a new chat about this project? Read `docs/HANDOFF.md` first.

## Build and test on your Mac

One-time: `xcode-select --install`, then `brew install cmake ninja`, then `./scripts/setup-mac.sh`
(it offers to download pluginval).

```
./scripts/test-all.sh
```

That builds everything, runs the null test (the engine against VCV Rack's own logic), pluginval
and plugincheck, and copies the plugins to `~/Library/Audio/Plug-Ins/VST3`, `Components` and
`CLAP`. The first build downloads JUCE, Iroi and the OWL SDK and takes several minutes.

In Bitwig: Settings > Locations > Rescan, then load **Hypnos** from the browser. While
developing, set Settings > Plug-ins > Plug-in Hosting Mode to "Individually".

| Script | Does |
|---|---|
| `./scripts/build.sh` | Configure and build (Release; `--debug`, `--clean`) |
| `./scripts/null-test.sh` | Engine vs the VCV module: every case must be bit-identical |
| `./scripts/validate.sh` | pluginval (`STRICTNESS=10` before sharing) |
| `./scripts/check.sh` | plugincheck: renders, buffer sizes, sample rates, automation, save/reload |
| `./scripts/accept-baseline.sh` | Saves today's renders as the reference (only once the sound is approved) |

GitHub Actions (`.github/workflows/build.yml`) builds and tests macOS (universal) and Linux on
every push and keeps the zipped plugins as a downloadable artifact.

## Layout

| | |
|---|---|
| `Source/dsp/iroi/` | The engine wrapper (`IroiEngine`), the OWL SDK host bridge, per-instance random numbers |
| `Source/dsp/SafetyLimiter.h` | Always-on output limiter |
| `Source/Params.*` | Every parameter and its ID (never rename an ID) |
| `Source/PluginProcessor.*` | Processing, Randomize, host sync, state |
| `tests/null/` | Null test against the VCV Rack wrapper's logic |
| `patches/` | Bug fixes applied to the downloaded Iroi source |
| `docs/` | Handoff, audit, mockup sources, test presets |
| `tools/plugincheck/`, `scripts/`, `.claude/` | From the starter kit |

## Credits

Contains DSP from Befaco's Iroi (Roberto Noris, Ewan Hemingway), the OWL SDK (Rebel Technology)
and Befaco's VCV Rack plugin (VCV and contributors). Not affiliated with Befaco. Details and
licences: `CREDITS.md`.
