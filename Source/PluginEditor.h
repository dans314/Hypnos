#pragma once

#include "PluginProcessor.h"

// Placeholder UI: one slider per parameter, generated automatically.
// Replace with a custom editor once the sound is right; keep using
// AudioProcessorValueTreeState attachments so the UI never touches DSP state directly.
class PluginEditor final : public juce::GenericAudioProcessorEditor
{
public:
    explicit PluginEditor (PluginProcessor& p);
};
