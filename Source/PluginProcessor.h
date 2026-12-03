#pragma once

#include <array>
#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/iroi/IroiEngine.h"
#include "dsp/SafetyLimiter.h"

// Hypnos, step 1: the original Iroi engine (filter, resonator, echo, ambience, LFO 1)
// running as a plugin, with Randomize/Undo random, the host's tempo as the module's clock
// and an always-on safety limiter at the output.
//
//   - Parameters live in the APVTS with versioned IDs (Source/Params.h).
//   - processBlock reads each parameter once per block and never allocates or locks.
//   - Randomize runs on the message thread: it moves the parameters themselves (with the
//     module's slew), so the host, the UI and saved projects always match what you hear.
class PluginProcessor final : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Echo repeats and ambience decay can ring for a long time (and hold forever at their maximum).
    double getTailLengthSeconds() const override { return 30.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // For the UI's LIMIT light: 0 = idle, up to 1 = full gain reduction in the last block.
    float getLimiterReduction() const noexcept { return limiter.getReduction(); }

private:
    // The ten knobs Randomize moves, as in the module.
    static constexpr int kNumRandomised = 10;

    void timerCallback() override;
    void startRandomize();
    void startUndo();
    void moveTo (const std::array<float, kNumRandomised>& targets);
    void stepMove();
    void releaseTrigger (juce::RangedAudioParameter* p);
    hypnos::IroiParams readParams() const noexcept;
    void computeSyncPulses (int numSamples);

    hypnos::IroiEngine engine;
    SafetyLimiter limiter;

    // Raw parameter values, read on the audio thread.
    struct Raw
    {
        std::atomic<float>* f1Cutoff; std::atomic<float>* f1Resonance; std::atomic<float>* f1Mode;
        std::atomic<float>* f1Position; std::atomic<float>* f1Level;
        std::atomic<float>* resoTune; std::atomic<float>* resoFeedback; std::atomic<float>* resoDissonance; std::atomic<float>* resoMix;
        std::atomic<float>* echoDensity; std::atomic<float>* echoRepeats; std::atomic<float>* echoFilter; std::atomic<float>* echoMix;
        std::atomic<float>* ambSpacetime; std::atomic<float>* ambDecay; std::atomic<float>* ambAutoPan; std::atomic<float>* ambMix;
        std::atomic<float>* lfo1Level; std::atomic<float>* lfo1Speed; std::atomic<float>* lfo1Shape;
        std::array<std::atomic<float>*, 8> lfo1To;
        std::array<std::atomic<float>*, 8> rndDepth;
        std::atomic<float>* rndGo; std::atomic<float>* rndUndo; std::atomic<float>* syncHost;
    } raw {};

    // Randomize state (message thread only).
    std::array<juce::RangedAudioParameter*, kNumRandomised> randomised {};
    std::array<float, kNumRandomised> moveFrom {}, moveTo_ {}, lastWritten {}, undoValues {};
    std::array<bool, kNumRandomised> moving {};
    bool hasUndo = false;
    double moveStartMs = 0.0;
    double moveTauMs = 0.0;
    juce::Random random;

    // Audio thread → message thread.
    std::atomic<bool> randomizeRequested { false }, undoRequested { false };
    std::atomic<bool> ignoreTriggerEdges { false }, releaseTriggersRequested { false };
    bool lastGo = false, lastUndo = false;

    // Host clock into the module's SYNC input.
    double sampleRate = 48000.0;
    int syncGateSamples = 0;
    int syncGateLength = 240;
    std::array<int, 64> syncStarts {};
    int numSyncStarts = 0;

    // Bypass keeps the 32-sample latency so a bypassed track stays aligned.
    juce::AudioBuffer<float> bypassDelay;
    int bypassIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
