#include "PluginEditor.h"

PluginEditor::PluginEditor (PluginProcessor& p)
    : GenericAudioProcessorEditor (p)
{
    // Step 1 placeholder: every parameter, grouped as in the mockup's cards.
    // The designed Hypnos window replaces this once the engine steps are done.
    setResizable (true, false);
    setSize (560, 720);
}
