# Hypnos: credits and licences

Hypnos is free software under the **GNU General Public License version 3** (see `LICENSE`).
It is not affiliated with or endorsed by Befaco. It does not use Befaco's panels, logos or
the names "Iroi" or "Oneiroi" as its own; it names them only to credit their authors.

## Code in Hypnos

| Component | Authors | Licence | Used for |
|---|---|---|---|
| [Befaco/Iroi](https://github.com/Befaco/Iroi) @ eaf407b | Roberto Noris (hirnlego), Ewan Hemingway (hemmer) | GPLv3 | The engine: filter, resonator, echo, ambience, modulation. Downloaded at build time; a small bug-fix patch is in `patches/` |
| Iroi VCV Rack wrapper ([VCVRack/Befaco](https://github.com/VCVRack/Befaco) `src/Iroi.cpp`, `src/OwlSDKIntegration.hpp`) | VCV and contributors; Iroi module by Ewan Hemingway | GPL-3.0-or-later | The parameter mapping and host bridge, adapted in `Source/dsp/iroi/` and checked by `tests/null/` |
| [OWL SDK / OwlProgram](https://github.com/hemmer/OwlProgram) @ 954d903 | Martin Klang and contributors, Rebel Technology | GPLv3 | The SDK Iroi is written against. Downloaded at build time; `basicmaths.c` is replaced by a copy with per-instance random numbers |
| [JUCE](https://github.com/juce-framework/JUCE) 9.0.6 | Raw Material Software | AGPLv3 (or commercial) | Plugin framework |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) (inside JUCE) | Steinberg | MIT (since 3.8) | VST3 format |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions), [CLAP](https://github.com/free-audio/clap) | Free Audio | MIT | CLAP format |

Planned (later build steps), credited when they arrive: filter models from the author's own
Threes Company (GPLv3), including [sst-filters](https://github.com/surge-synthesizer/sst-filters)
(Surge Synth Team, GPLv3) and [Airwindows](https://github.com/airwindows/airwindows) (MIT);
resonator models and shimmer from the author's own Patter (GPLv3).

## Tools in this repository

See `third_party/THIRD_PARTY.md` for the Claude skills, plugincheck and scripts from the starter kit.
