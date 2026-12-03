#include "Params.h"

#include <cmath>

namespace hypnos
{
namespace
{
const float kMinFreqLog = std::log (10.f);
const float kMaxFreqLog = std::log (22000.f);

juce::String percent (float v, int)
{
    return juce::String (juce::roundToInt (v * 100.f)) + "%";
}

std::unique_ptr<juce::AudioParameterFloat> unit (const juce::ParameterID& id, const juce::String& name, float def,
                                                 std::function<juce::String (float, int)> toText = percent)
{
    return std::make_unique<juce::AudioParameterFloat> (
        id, name, juce::NormalisableRange<float> (0.f, 1.f), def,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toText)));
}
} // namespace

float cutoffKnobToHz (float knob)
{
    return std::exp (kMinFreqLog + juce::jlimit (0.f, 1.f, knob) * (kMaxFreqLog - kMinFreqLog));
}

float cutoffHzToKnob (float hz)
{
    return juce::jlimit (0.f, 1.f, (std::log (juce::jmax (hz, 1.f)) - kMinFreqLog) / (kMaxFreqLog - kMinFreqLog));
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    // Defaults: a gentle atmosphere out of the box (the module itself starts with every mix at 0).

    auto filter = std::make_unique<AudioProcessorParameterGroup> ("filter1", "Filter 1", " | ");
    filter->addChild (std::make_unique<AudioParameterFloat> (
        ids::f1Cutoff, "Filter cutoff", NormalisableRange<float> (0.f, 1.f), 0.75f,
        AudioParameterFloatAttributes()
            .withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) {
                const float hz = cutoffKnobToHz (v);
                return hz >= 1000.f ? String (hz / 1000.f, 2) + " kHz" : String (roundToInt (hz)) + " Hz";
            })
            .withValueFromStringFunction ([] (const String& s) {
                float hz = s.getFloatValue();
                if (s.containsIgnoreCase ("k"))
                    hz *= 1000.f;
                return cutoffHzToKnob (hz);
            })));
    filter->addChild (unit (ids::f1Resonance, "Filter resonance", 0.25f));
    filter->addChild (std::make_unique<AudioParameterChoice> (
        ids::f1Mode, "Filter mode", StringArray { "Low-pass", "Band-pass", "High-pass", "Comb" }, 0));
    filter->addChild (std::make_unique<AudioParameterChoice> (
        ids::f1Position, "Filter position", StringArray { "I (before resonator)", "II (before echo)", "III (before ambience)", "IV (end)" }, 0));
    filter->addChild (unit (ids::f1Level, "Filter level", 1.f));
    layout.add (std::move (filter));

    auto reso = std::make_unique<AudioProcessorParameterGroup> ("resonator", "Resonator", " | ");
    reso->addChild (unit (ids::resoTune, "Resonator tune", 0.5f));
    reso->addChild (unit (ids::resoFeedback, "Resonator feedback", 0.4f));
    reso->addChild (unit (ids::resoDissonance, "Resonator dissonance", 0.1f));
    reso->addChild (unit (ids::resoMix, "Resonator mix", 0.3f));
    layout.add (std::move (reso));

    auto echo = std::make_unique<AudioProcessorParameterGroup> ("echo", "Echo", " | ");
    echo->addChild (unit (ids::echoDensity, "Echo density", 0.45f));
    echo->addChild (unit (ids::echoRepeats, "Echo repeats", 0.4f));
    echo->addChild (unit (ids::echoFilter, "Echo filter", 0.5f, [] (float v, int) {
        if (std::abs (v - 0.5f) < 0.02f)
            return String ("Off");
        return (v < 0.5f ? String ("Low-pass ") : String ("High-pass ")) + String (roundToInt (std::abs (v - 0.5f) * 200.f)) + "%";
    }));
    echo->addChild (unit (ids::echoMix, "Echo mix", 0.35f));
    layout.add (std::move (echo));

    auto amb = std::make_unique<AudioProcessorParameterGroup> ("ambience", "Ambience", " | ");
    amb->addChild (unit (ids::ambSpacetime, "Spacetime", 0.8f, [] (float v, int) {
        // Below 50% the module reverses the input.
        return (v < 0.5f ? String ("Reverse ") : String ("Forward ")) + String (roundToInt (std::abs (v - 0.5f) * 200.f)) + "%";
    }));
    amb->addChild (unit (ids::ambDecay, "Ambience decay", 0.55f));
    amb->addChild (unit (ids::ambAutoPan, "Auto-pan", 0.5f));
    amb->addChild (unit (ids::ambMix, "Ambience mix", 0.4f));
    layout.add (std::move (amb));

    auto lfo = std::make_unique<AudioProcessorParameterGroup> ("lfo1", "LFO 1", " | ");
    lfo->addChild (unit (ids::lfo1Level, "LFO 1 level", 0.f));
    lfo->addChild (unit (ids::lfo1Speed, "LFO 1 speed", 0.5f));
    lfo->addChild (std::make_unique<AudioParameterChoice> (
        ids::lfo1Shape, "LFO 1 shape",
        StringArray { "Random", "Sine", "Ramp", "Inverted ramp", "Square", "Sample & hold", "Envelope follower" }, 0));
    lfo->addChild (unit (ids::lfo1ToCutoff, "LFO 1 to cutoff", 0.5f));
    lfo->addChild (unit (ids::lfo1ToResonance, "LFO 1 to resonance", 0.f));
    lfo->addChild (unit (ids::lfo1ToTune, "LFO 1 to tune", 0.f));
    lfo->addChild (unit (ids::lfo1ToFeedback, "LFO 1 to feedback", 0.f));
    lfo->addChild (unit (ids::lfo1ToDensity, "LFO 1 to density", 0.f));
    lfo->addChild (unit (ids::lfo1ToRepeats, "LFO 1 to repeats", 0.f));
    lfo->addChild (unit (ids::lfo1ToSpacetime, "LFO 1 to spacetime", 0.f));
    lfo->addChild (unit (ids::lfo1ToDecay, "LFO 1 to decay", 0.f));
    layout.add (std::move (lfo));

    auto rnd = std::make_unique<AudioProcessorParameterGroup> ("random", "Randomize", " | ");
    rnd->addChild (std::make_unique<AudioParameterBool> (ids::rndGo, "Randomize", false));
    rnd->addChild (std::make_unique<AudioParameterBool> (ids::rndUndo, "Undo random", false));
    rnd->addChild (std::make_unique<AudioParameterChoice> (ids::rndAmount, "Random amount", StringArray { "Low", "Mid", "High" }, 1));
    NormalisableRange<float> slewRange (0.f, 10.f, 0.01f);
    slewRange.setSkewForCentre (1.f);
    rnd->addChild (std::make_unique<AudioParameterFloat> (
        ids::rndSlew, "Random slew", slewRange, 0.2f,
        AudioParameterFloatAttributes().withLabel ("s").withStringFromValueFunction ([] (float v, int) {
            return String (v, 2) + " s";
        })));
    rnd->addChild (unit (ids::rndCutoff, "Random depth: cutoff", 0.5f));
    rnd->addChild (unit (ids::rndResonance, "Random depth: resonance", 0.5f));
    rnd->addChild (unit (ids::rndTune, "Random depth: tune", 0.5f));
    rnd->addChild (unit (ids::rndFeedback, "Random depth: feedback", 0.5f));
    rnd->addChild (unit (ids::rndDensity, "Random depth: density", 0.5f));
    rnd->addChild (unit (ids::rndRepeats, "Random depth: repeats", 0.5f));
    rnd->addChild (unit (ids::rndSpacetime, "Random depth: spacetime", 0.5f));
    rnd->addChild (unit (ids::rndDecay, "Random depth: decay", 0.5f));
    layout.add (std::move (rnd));

    auto clock = std::make_unique<AudioProcessorParameterGroup> ("clock", "Clock", " | ");
    clock->addChild (std::make_unique<AudioParameterBool> (ids::syncHost, "Sync to host tempo", true));
    layout.add (std::move (clock));

    return layout;
}
} // namespace hypnos
