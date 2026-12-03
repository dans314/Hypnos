#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Every Hypnos parameter. NEVER rename, renumber or reuse an ID once a project has been
// saved with it: Bitwig, Logic and presets store automation and values against these.
// New parameters get new IDs; a changed meaning gets a new ID (or a new version number).
namespace hypnos::ids
{
// Filter 1: Iroi's own filter, inside the engine
inline const juce::ParameterID f1Cutoff { "f1_cutoff", 1 };
inline const juce::ParameterID f1Resonance { "f1_resonance", 1 };
inline const juce::ParameterID f1Mode { "f1_mode", 1 };
inline const juce::ParameterID f1Position { "f1_position", 1 };
inline const juce::ParameterID f1Level { "f1_level", 1 };

// Resonator
inline const juce::ParameterID resoTune { "reso_tune", 1 };
inline const juce::ParameterID resoFeedback { "reso_feedback", 1 };
inline const juce::ParameterID resoDissonance { "reso_dissonance", 1 };
inline const juce::ParameterID resoMix { "reso_mix", 1 };

// Echo
inline const juce::ParameterID echoDensity { "echo_density", 1 };
inline const juce::ParameterID echoRepeats { "echo_repeats", 1 };
inline const juce::ParameterID echoFilter { "echo_filter", 1 };
inline const juce::ParameterID echoMix { "echo_mix", 1 };

// Ambience
inline const juce::ParameterID ambSpacetime { "amb_spacetime", 1 };
inline const juce::ParameterID ambDecay { "amb_decay", 1 };
inline const juce::ParameterID ambAutoPan { "amb_autopan", 1 };
inline const juce::ParameterID ambMix { "amb_mix", 1 };

// LFO 1: the module's own modulation
inline const juce::ParameterID lfo1Level { "lfo1_level", 1 };
inline const juce::ParameterID lfo1Speed { "lfo1_speed", 1 };
inline const juce::ParameterID lfo1Shape { "lfo1_shape", 1 };
inline const juce::ParameterID lfo1ToCutoff { "lfo1_to_cutoff", 1 };
inline const juce::ParameterID lfo1ToResonance { "lfo1_to_resonance", 1 };
inline const juce::ParameterID lfo1ToTune { "lfo1_to_tune", 1 };
inline const juce::ParameterID lfo1ToFeedback { "lfo1_to_feedback", 1 };
inline const juce::ParameterID lfo1ToDensity { "lfo1_to_density", 1 };
inline const juce::ParameterID lfo1ToRepeats { "lfo1_to_repeats", 1 };
inline const juce::ParameterID lfo1ToSpacetime { "lfo1_to_spacetime", 1 };
inline const juce::ParameterID lfo1ToDecay { "lfo1_to_decay", 1 };

// Randomize
inline const juce::ParameterID rndGo { "rnd_go", 1 };
inline const juce::ParameterID rndUndo { "rnd_undo", 1 };
inline const juce::ParameterID rndAmount { "rnd_amount", 1 };
inline const juce::ParameterID rndSlew { "rnd_slew", 1 };
inline const juce::ParameterID rndCutoff { "rnd_cutoff", 1 };
inline const juce::ParameterID rndResonance { "rnd_resonance", 1 };
inline const juce::ParameterID rndTune { "rnd_tune", 1 };
inline const juce::ParameterID rndFeedback { "rnd_feedback", 1 };
inline const juce::ParameterID rndDensity { "rnd_density", 1 };
inline const juce::ParameterID rndRepeats { "rnd_repeats", 1 };
inline const juce::ParameterID rndSpacetime { "rnd_spacetime", 1 };
inline const juce::ParameterID rndDecay { "rnd_decay", 1 };

// Clock
inline const juce::ParameterID syncHost { "sync_host", 1 };
} // namespace hypnos::ids

namespace hypnos
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Filter 1's cutoff knob (0..1) in Hz, as the module shows it: 10 Hz to 22 kHz, logarithmic.
float cutoffKnobToHz (float knob);
float cutoffHzToKnob (float hz);
} // namespace hypnos
