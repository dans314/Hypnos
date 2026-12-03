// Hypnos: the original Iroi engine. See IroiEngine.h for where this logic comes from.
// GPLv3: see LICENSE.

#include "IroiEngine.h"

#include <mutex>

#include "Iroi_1_0_0Patch.hpp"
#include "FastLogTable.h"
#include "FastPowTable.h"

extern "C" uint32_t hypnos_owl_get_rand_state (void);   // Source/dsp/iroi/owl_basicmaths.c
extern "C" void arm_srand32 (uint32_t s);

namespace hypnos
{
extern thread_local float owlSampleRate;

namespace
{
void setUpOwlTables()
{
    static std::once_flag once;
    std::call_once(once, [] {
        fast_log_set_table(fast_log_table, fast_log_table_size);
        fast_pow_set_table(fast_pow_table, fast_pow_table_size);
    });
}

// Each instance keeps its own random sequence (the OWL SDK's generator is per thread; this
// swaps the instance's state in and out). It starts where the SDK starts, so a single
// instance draws exactly the numbers it draws in VCV Rack.
struct RandomScope
{
    explicit RandomScope(uint32_t& state) : state_(state) { arm_srand32(state_); }
    ~RandomScope() { state_ = hypnos_owl_get_rand_state(); }
    uint32_t& state_;
};

PatchButtonId firmwareButton(IroiEngine::Button b)
{
    switch (b)
    {
        case IroiEngine::Button::random: return RANDOM_BUTTON;
        case IroiEngine::Button::sync: return SYNC_IN;
        default: return RANDOM_BUTTON;
    }
}
} // namespace

IroiEngine::IroiEngine()
{
    setUpOwlTables();
}

IroiEngine::~IroiEngine()
{
    delete patch_;
    if (in_ != nullptr)
        AudioBuffer::destroy(in_);
    if (out_ != nullptr)
        AudioBuffer::destroy(out_);
}

void IroiEngine::prepare(float sampleRate)
{
    owlSampleRate = sampleRate;
    RandomScope random(randomState_);

    if (patch_ == nullptr)
    {
        // As the VCV module does on creation: the patch reads the sample rate as it is built.
        patch_ = new Iroi_1_0_0Patch();
        in_ = AudioBuffer::create(2, kBlockSize);
        out_ = AudioBuffer::create(2, kBlockSize);
        inL_ = in_->getSamples(LEFT_CHANNEL).getData();
        inR_ = in_->getSamples(RIGHT_CHANNEL).getData();
        outL_ = out_->getSamples(LEFT_CHANNEL).getData();
        outR_ = out_->getSamples(RIGHT_CHANNEL).getData();
        firstSample_ = true;
    }
    else
    {
        // Rebuilds the filter, resonator, echo, ambience and clock at the new rate, all cleared.
        patch_->updateSampleRateBlockSize(sampleRate, kBlockSize);
    }

    for (int i = 0; i < kBlockSize; ++i)
        inL_[i] = inR_[i] = outL_[i] = outR_[i] = 0.f;
    index_ = 0;
}

float IroiEngine::modValue() const noexcept
{
    return patch_ != nullptr ? patch_->getPatchState()->modValue : 0.f;
}

void IroiEngine::dispatchButtons() noexcept
{
    if (!firstSample_ && wanted_ == sent_)
        return;
    RandomScope random(randomState_);

    if (firstSample_)
    {
        // VCV's triggers start "high", so on the module's first sample every unpressed
        // button and unpatched gate sends one release to the firmware, in this order.
        firstSample_ = false;
        patch_->buttonChanged(SHIFT_BUTTON, Patch::OFF, 0);
        if (!wanted_[(size_t) Button::random])
            patch_->buttonChanged(RANDOM_BUTTON, Patch::OFF, 0);
        patch_->buttonChanged(MAP_BUTTON, Patch::OFF, 0);
        patch_->buttonChanged(RANDOM_IN, Patch::OFF, 0);
        if (!wanted_[(size_t) Button::sync])
            patch_->buttonChanged(SYNC_IN, Patch::OFF, 0);
        sent_ = wanted_;
        return;
    }

    for (size_t i = 0; i < wanted_.size(); ++i)
    {
        if (wanted_[i] != sent_[i])
        {
            sent_[i] = wanted_[i];
            patch_->buttonChanged(firmwareButton((Button) i), sent_[i] ? Patch::ON : Patch::OFF, 0);
        }
    }
}

void IroiEngine::runBlock() noexcept
{
    RandomScope random(randomState_);
    applyParams();
    out_->copyFrom(*in_);
    patch_->processAudio(*out_);
}

void IroiEngine::applyParams() noexcept
{
    const IroiParams& p = params_;
    PatchCtrls* c = patch_->getPatchCtrls();
    PatchCvs* cv = patch_->getPatchCvs();
    Ui* ui = patch_->getUi();

    // Faders. In VCV they are multiplied by their CV inputs, which default to +5 V (x1).
    c->filterVol = p.filterVca;
    c->resonatorVol = p.resonatorMix;
    c->echoVol = p.echoMix;
    c->ambienceVol = p.ambienceMix;

    // Filter
    ui->SetFilterCutoffMain(p.filterCutoff);
    c->filterResonance = p.filterResonance;
    c->filterMode = p.filterMode / 4.0f;
    c->filterPosition = (p.filterPosition - 1) / 3.0f;

    // Resonator
    c->resonatorTune = p.resonatorTune;
    c->resonatorFeedback = p.resonatorFeedback;
    c->resonatorDissonance = p.resonatorDissonance;

    // Echo
    c->echoDensity = p.echoDensity;
    c->echoRepeats = p.echoRepeats;
    c->echoFilter = p.echoFilter;

    // Ambience
    c->ambienceSpacetime = p.ambienceSpacetime;
    c->ambienceDecay = p.ambienceDecay;
    c->ambienceAutoPan = p.ambienceAutoPan;

    // Modulation
    c->modSpeed = p.modSpeed;
    c->modLevel = p.modLevel;
    c->modType = p.modType / 6.f;

    c->filterCutoffModAmount = p.modToCutoff;
    c->filterResonanceModAmount = p.modToResonance;
    c->resonatorTuneModAmount = p.modToTune;
    c->resonatorFeedbackModAmount = p.modToFeedback;
    c->echoDensityModAmount = p.modToDensity;
    c->echoRepeatsModAmount = p.modToRepeats;
    c->ambienceSpacetimeModAmount = p.modToSpacetime;
    c->ambienceDecayModAmount = p.modToDecay;

    // CV amounts at the module's defaults. Hypnos has no CV inputs, so every CV signal is 0
    // and these change nothing; they are set so the firmware sees what it sees in VCV.
    c->filterCutoffCvAmount = 1.f;
    c->filterResonanceCvAmount = 0.f;
    c->resonatorTuneCvAmount = 1.f;
    c->resonatorFeedbackCvAmount = 0.f;
    c->echoDensityCvAmount = 1.f;
    c->echoRepeatsCvAmount = 0.f;
    c->ambienceSpacetimeCvAmount = 1.f;
    c->ambienceDecayCvAmount = 0.f;

    cv->filterCutoff = cv->filterResonance = 0.f;
    cv->resonatorTune = cv->resonatorFeedback = 0.f;
    cv->echoDensity = cv->echoRepeats = 0.f;
    cv->ambienceSpacetime = cv->ambienceDecay = 0.f;

    c->filterCutoffRndAmount = p.rndCutoff;
    c->filterResonanceRndAmount = p.rndResonance;
    c->resonatorTuneRndAmount = p.rndTune;
    c->resonatorFeedbackRndAmount = p.rndFeedback;
    c->echoDensityRndAmount = p.rndDensity;
    c->echoRepeatsRndAmount = p.rndRepeats;
    c->ambienceSpacetimeRndAmount = p.rndSpacetime;
    c->ambienceDecayRndAmount = p.rndDecay;

    // Map selector: the firmware expects CV = 0, RND = 0.33, MOD = 1. VCV's default is Random.
    c->mapTarget = 0.33f;
}

} // namespace hypnos
