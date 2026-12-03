#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Params.h"

#include <cmath>

using namespace hypnos;

PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    auto rawOf = [this] (const juce::ParameterID& id) { return apvts.getRawParameterValue (id.getParamID()); };
    raw.f1Cutoff = rawOf (ids::f1Cutoff);
    raw.f1Resonance = rawOf (ids::f1Resonance);
    raw.f1Mode = rawOf (ids::f1Mode);
    raw.f1Position = rawOf (ids::f1Position);
    raw.f1Level = rawOf (ids::f1Level);
    raw.resoTune = rawOf (ids::resoTune);
    raw.resoFeedback = rawOf (ids::resoFeedback);
    raw.resoDissonance = rawOf (ids::resoDissonance);
    raw.resoMix = rawOf (ids::resoMix);
    raw.echoDensity = rawOf (ids::echoDensity);
    raw.echoRepeats = rawOf (ids::echoRepeats);
    raw.echoFilter = rawOf (ids::echoFilter);
    raw.echoMix = rawOf (ids::echoMix);
    raw.ambSpacetime = rawOf (ids::ambSpacetime);
    raw.ambDecay = rawOf (ids::ambDecay);
    raw.ambAutoPan = rawOf (ids::ambAutoPan);
    raw.ambMix = rawOf (ids::ambMix);
    raw.lfo1Level = rawOf (ids::lfo1Level);
    raw.lfo1Speed = rawOf (ids::lfo1Speed);
    raw.lfo1Shape = rawOf (ids::lfo1Shape);
    raw.lfo1To = { rawOf (ids::lfo1ToCutoff), rawOf (ids::lfo1ToResonance), rawOf (ids::lfo1ToTune), rawOf (ids::lfo1ToFeedback),
                   rawOf (ids::lfo1ToDensity), rawOf (ids::lfo1ToRepeats), rawOf (ids::lfo1ToSpacetime), rawOf (ids::lfo1ToDecay) };
    raw.rndDepth = { rawOf (ids::rndCutoff), rawOf (ids::rndResonance), rawOf (ids::rndTune), rawOf (ids::rndFeedback),
                     rawOf (ids::rndDensity), rawOf (ids::rndRepeats), rawOf (ids::rndSpacetime), rawOf (ids::rndDecay) };
    raw.rndGo = rawOf (ids::rndGo);
    raw.rndUndo = rawOf (ids::rndUndo);
    raw.syncHost = rawOf (ids::syncHost);

    // Same order as the module's slewed parameters.
    const juce::ParameterID* order[kNumRandomised] = { &ids::f1Cutoff, &ids::f1Resonance, &ids::resoTune, &ids::resoFeedback,
                                                       &ids::echoDensity, &ids::echoRepeats, &ids::ambSpacetime, &ids::ambDecay,
                                                       &ids::lfo1Level, &ids::lfo1Speed };
    for (int i = 0; i < kNumRandomised; ++i)
        randomised[(size_t) i] = apvts.getParameter (order[i]->getParamID());

    setLatencySamples (IroiEngine::kLatencySamples);
    startTimerHz (60);
}

PluginProcessor::~PluginProcessor()
{
    stopTimer();
}

void PluginProcessor::prepareToPlay (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    engine.prepare ((float) newSampleRate);   // allocates; clears every delay line
    engine.setParams (readParams());

    limiter.prepare (newSampleRate);

    syncGateSamples = 0;
    syncGateLength = juce::jmax (1, (int) std::lround (0.005 * newSampleRate));   // a 5 ms clock pulse

    bypassDelay.setSize (2, IroiEngine::kLatencySamples);
    bypassDelay.clear();
    bypassIndex = 0;

    setLatencySamples (IroiEngine::kLatencySamples);
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const auto& in = layouts.getMainInputChannelSet();
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

IroiParams PluginProcessor::readParams() const noexcept
{
    IroiParams p;
    p.filterCutoff = raw.f1Cutoff->load();
    p.filterResonance = raw.f1Resonance->load();
    p.filterMode = raw.f1Mode->load();               // choice index 0..3
    p.filterPosition = raw.f1Position->load() + 1.f; // choice index 0..3 → 1..4
    p.filterVca = raw.f1Level->load();
    p.resonatorTune = raw.resoTune->load();
    p.resonatorFeedback = raw.resoFeedback->load();
    p.resonatorDissonance = raw.resoDissonance->load();
    p.resonatorMix = raw.resoMix->load();
    p.echoDensity = raw.echoDensity->load();
    p.echoRepeats = raw.echoRepeats->load();
    p.echoFilter = raw.echoFilter->load();
    p.echoMix = raw.echoMix->load();
    p.ambienceSpacetime = raw.ambSpacetime->load();
    p.ambienceDecay = raw.ambDecay->load();
    p.ambienceAutoPan = raw.ambAutoPan->load();
    p.ambienceMix = raw.ambMix->load();
    p.modLevel = raw.lfo1Level->load();
    p.modSpeed = raw.lfo1Speed->load();
    p.modType = raw.lfo1Shape->load();               // choice index 0..6
    p.modToCutoff = raw.lfo1To[0]->load();
    p.modToResonance = raw.lfo1To[1]->load();
    p.modToTune = raw.lfo1To[2]->load();
    p.modToFeedback = raw.lfo1To[3]->load();
    p.modToDensity = raw.lfo1To[4]->load();
    p.modToRepeats = raw.lfo1To[5]->load();
    p.modToSpacetime = raw.lfo1To[6]->load();
    p.modToDecay = raw.lfo1To[7]->load();
    p.rndCutoff = raw.rndDepth[0]->load();
    p.rndResonance = raw.rndDepth[1]->load();
    p.rndTune = raw.rndDepth[2]->load();
    p.rndFeedback = raw.rndDepth[3]->load();
    p.rndDensity = raw.rndDepth[4]->load();
    p.rndRepeats = raw.rndDepth[5]->load();
    p.rndSpacetime = raw.rndDepth[6]->load();
    p.rndDecay = raw.rndDepth[7]->load();
    return p;
}

void PluginProcessor::computeSyncPulses (int numSamples)
{
    numSyncStarts = 0;
    if (raw.syncHost->load() < 0.5f)
        return;
    auto* host = getPlayHead();
    if (host == nullptr)
        return;
    const auto pos = host->getPosition();
    if (! pos.hasValue() || ! pos->getIsPlaying())
        return;
    const auto ppq = pos->getPpqPosition();
    const auto bpm = pos->getBpm();
    if (! ppq.hasValue() || ! bpm.hasValue() || *bpm <= 0.0)
        return;

    // One pulse on every quarter note, at the sample where it falls.
    const double ppqPerSample = *bpm / 60.0 / sampleRate;
    double beat = std::ceil (*ppq - 1.0e-9);
    while (numSyncStarts < (int) syncStarts.size())
    {
        const double offset = (beat - *ppq) / ppqPerSample;
        if (offset >= (double) numSamples)
            break;
        syncStarts[(size_t) numSyncStarts++] = juce::jmax (0, (int) std::floor (offset));
        beat += 1.0;
    }
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();   // step 1 has no MIDI features yet

    const int numSamples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // Parameters: once per block. The engine takes them at its next 32-sample boundary.
    engine.setParams (readParams());

    if (ignoreTriggerEdges.exchange (false))
    {
        lastGo = raw.rndGo->load() > 0.5f;
        lastUndo = raw.rndUndo->load() > 0.5f;
    }

    // Randomize / Undo random move the parameters themselves, on the message thread.
    // (The firmware's own Random button is not pressed: in VCV it only lights its LED and starts
    // a hidden internal slew that the saved state cannot capture.)
    const bool go = raw.rndGo->load() > 0.5f;
    if (go && ! lastGo)
        randomizeRequested.store (true);
    lastGo = go;

    const bool undo = raw.rndUndo->load() > 0.5f;
    if (undo && ! lastUndo)
        undoRequested.store (true);
    lastUndo = undo;

    computeSyncPulses (numSamples);

    const float* inL = buffer.getReadPointer (0);
    const float* inR = numIn > 1 ? buffer.getReadPointer (1) : inL;   // mono in: right follows left, as on the module
    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getWritePointer (1);

    int nextSync = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        while (nextSync < numSyncStarts && syncStarts[(size_t) nextSync] <= i)
        {
            syncGateSamples = syncGateLength;
            ++nextSync;
        }
        engine.setButton (IroiEngine::Button::sync, syncGateSamples > 0);
        if (syncGateSamples > 0)
            --syncGateSamples;

        const float l = inL[i];
        const float r = inR[i];
        float yl, yr;
        engine.processSample (l, r, yl, yr);
        limiter.process (yl, yr);
        outL[i] = yl;
        outR[i] = yr;
    }
    limiter.endBlock();
}

void PluginProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    midi.clear();
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || bypassDelay.getNumSamples() == 0)
        return;
    const bool monoIn = getTotalNumInputChannels() < 2;
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (1);
    float* dl = bypassDelay.getWritePointer (0);
    float* dr = bypassDelay.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = l[i];
        const float inR = monoIn ? inL : r[i];
        l[i] = dl[bypassIndex];
        r[i] = dr[bypassIndex];
        dl[bypassIndex] = inL;
        dr[bypassIndex] = inR;
        bypassIndex = (bypassIndex + 1) % bypassDelay.getNumSamples();
    }
}

// ---------------------------------------------------------------------------------------------
// Randomize (message thread)
// ---------------------------------------------------------------------------------------------

void PluginProcessor::timerCallback()
{
    if (releaseTriggersRequested.exchange (false))
    {
        releaseTrigger (apvts.getParameter (ids::rndGo.getParamID()));
        releaseTrigger (apvts.getParameter (ids::rndUndo.getParamID()));
    }
    if (randomizeRequested.exchange (false))
    {
        startRandomize();
        releaseTrigger (apvts.getParameter (ids::rndGo.getParamID()));
    }
    if (undoRequested.exchange (false))
    {
        startUndo();
        releaseTrigger (apvts.getParameter (ids::rndUndo.getParamID()));
    }
    stepMove();
}

void PluginProcessor::releaseTrigger (juce::RangedAudioParameter* p)
{
    // Randomize and Undo act like buttons: each press does one thing, then they spring back.
    if (p != nullptr && p->getValue() > 0.5f)
        p->setValueNotifyingHost (0.f);
}

void PluginProcessor::startRandomize()
{
    // As the module: each knob moves up or down by a random part of its random depth.
    static constexpr float amountScale[] = { 0.5f, 1.f, 1.5f };   // Low, Mid, High
    const int amountIndex = juce::jlimit (0, 2, (int) apvts.getRawParameterValue (ids::rndAmount.getParamID())->load());
    const float scale = amountScale[amountIndex];

    std::array<float, kNumRandomised> targets {};
    for (int i = 0; i < kNumRandomised; ++i)
    {
        auto* p = randomised[(size_t) i];
        const float value = moving[(size_t) i] ? moveTo_[(size_t) i] : p->getValue();
        undoValues[(size_t) i] = value;
        const float depth = i < 8 ? raw.rndDepth[(size_t) i]->load() : 0.5f;   // LFO level and speed: 50%, as the module
        const float r1 = random.nextFloat();
        float sign = random.nextFloat() < 0.5f ? 1.f : -1.f;
        if (sign < 0.f && value <= 0.f)
            sign = 1.f;
        else if (sign > 0.f && value >= 1.f)
            sign = -1.f;
        targets[(size_t) i] = juce::jlimit (0.f, 1.f, value + r1 * juce::jmin (1.f, depth * scale) * sign);
    }
    hasUndo = true;
    moveTo (targets);
}

void PluginProcessor::startUndo()
{
    if (! hasUndo)
        return;
    // Undo swaps with the values before the last randomize, so pressing it again redoes.
    std::array<float, kNumRandomised> current {};
    for (int i = 0; i < kNumRandomised; ++i)
        current[(size_t) i] = moving[(size_t) i] ? moveTo_[(size_t) i] : randomised[(size_t) i]->getValue();
    const auto targets = undoValues;
    undoValues = current;
    moveTo (targets);
}

void PluginProcessor::moveTo (const std::array<float, kNumRandomised>& targets)
{
    const float slewSeconds = apvts.getRawParameterValue (ids::rndSlew.getParamID())->load();
    moveTauMs = 0.3 * slewSeconds * 1000.0;   // the module's slew: tau = 0.3 x slew time
    moveStartMs = juce::Time::getMillisecondCounterHiRes();

    for (int i = 0; i < kNumRandomised; ++i)
    {
        auto* p = randomised[(size_t) i];
        if (moveTauMs <= 0.0)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (targets[(size_t) i]);
            p->endChangeGesture();
            moving[(size_t) i] = false;
            continue;
        }
        if (! moving[(size_t) i])
            p->beginChangeGesture();
        moveFrom[(size_t) i] = p->getValue();
        moveTo_[(size_t) i] = targets[(size_t) i];
        lastWritten[(size_t) i] = moveFrom[(size_t) i];
        moving[(size_t) i] = true;
    }
}

void PluginProcessor::stepMove()
{
    const double t = juce::Time::getMillisecondCounterHiRes() - moveStartMs;
    for (int i = 0; i < kNumRandomised; ++i)
    {
        if (! moving[(size_t) i])
            continue;
        auto* p = randomised[(size_t) i];
        // Someone moved the knob: it jumps to their hand and stops gliding, as on the module.
        if (std::abs (p->getValue() - lastWritten[(size_t) i]) > 1.0e-3f)
        {
            moving[(size_t) i] = false;
            p->endChangeGesture();
            continue;
        }
        float v = moveTo_[(size_t) i] + (moveFrom[(size_t) i] - moveTo_[(size_t) i]) * (float) std::exp (-t / moveTauMs);
        const bool done = std::abs (v - moveTo_[(size_t) i]) < 1.0e-3f;
        if (done)
            v = moveTo_[(size_t) i];
        p->setValueNotifyingHost (v);
        lastWritten[(size_t) i] = p->getValue();
        if (done)
        {
            moving[(size_t) i] = false;
            p->endChangeGesture();
        }
    }
}

// ---------------------------------------------------------------------------------------------

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("hypnosStateVersion", 1, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            // A project saved mid-press must not randomize when it opens: the audio thread
            // takes the loaded button states as already pressed, and the timer releases them.
            ignoreTriggerEdges.store (true);
            releaseTriggersRequested.store (true);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
