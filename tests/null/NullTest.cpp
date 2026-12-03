// Hypnos null test: does IroiEngine drive Befaco's Iroi DSP exactly as the VCV Rack module does?
//
// The reference below is IroiVCV::process(), processButtons(), updateSlewedParams() and
// updatePatchParameters() from Befaco's src/Iroi.cpp (Copyright (C) VCV and contributors,
// GPL-3.0-or-later; Iroi module by Ewan Hemingway), with only the rack:: types swapped
// for plain C++ stand-ins (params array, per-sample input voltages, ExponentialFilter).
// Each render runs in its own process so the OWL SDK's global random seed starts fresh.
//
//   nulltest            run every case; exit 0 when all match
//   nulltest --render <ref|port> <case> <file>   (used internally)
//
// GPLv3: see LICENSE.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <array>

// Iroi's headers define functions, so they may be included in one file per program only.
// IroiEngine.cpp includes them; this file includes IroiEngine.cpp instead of linking it.
#include "IroiEngine.cpp"

namespace hypnos { extern thread_local float owlSampleRate; }

// ---------------------------------------------------------------------------------------------
// Test cases
// ---------------------------------------------------------------------------------------------
struct Case
{
    const char* name;
    float sampleRate;
    hypnos::IroiParams p;
    bool syncPulses = false;   // 120 BPM gate into SYNC
    bool randomPress = false;  // press the firmware's Random button at 1.5 s
};

static std::vector<Case> makeCases()
{
    std::vector<Case> cs;
    hypnos::IroiParams d;   // VCV defaults

    cs.push_back({ "VCV defaults", 48000.f, d });

    hypnos::IroiParams on = d;
    on.filterCutoff = 0.6f; on.filterResonance = 0.3f; on.resonatorTune = 0.45f; on.resonatorFeedback = 0.4f;
    on.echoDensity = 0.3f; on.echoRepeats = 0.5f; on.ambienceSpacetime = 0.8f; on.ambienceDecay = 0.6f;
    on.resonatorMix = 0.6f; on.echoMix = 0.6f; on.ambienceMix = 0.6f;
    cs.push_back({ "everything on", 48000.f, on });

    for (int pos = 1; pos <= 4; ++pos)
    {
        hypnos::IroiParams f = on;
        f.filterPosition = (float) pos;
        f.filterMode = (float) (pos - 1);
        f.filterResonance = 0.85f;   // above 75%: the filter's chaos noise wakes up
        static const char* names[] = { "pos I low-pass, res 85%", "pos II band-pass, res 85%", "pos III high-pass, res 85%", "pos IV comb, res 85%" };
        cs.push_back({ names[pos - 1], 48000.f, f });
    }

    hypnos::IroiParams m = on;
    m.modLevel = 0.8f; m.modSpeed = 0.6f; m.modType = 1.f;
    m.modToCutoff = 0.7f; m.modToResonance = 0.3f; m.modToTune = 0.4f; m.modToFeedback = 0.3f;
    m.modToDensity = 0.2f; m.modToRepeats = 0.3f; m.modToSpacetime = 0.3f; m.modToDecay = 0.3f;
    cs.push_back({ "LFO sine on every target", 48000.f, m });
    for (int t : { 0, 2, 3, 4, 5, 6 })
    {
        hypnos::IroiParams mt = m;
        mt.modType = (float) t;
        static const char* names[] = { "LFO random", "", "LFO ramp", "LFO inverted ramp", "LFO square", "LFO S&H", "LFO envelope follower" };
        cs.push_back({ names[t], 48000.f, mt });
    }

    hypnos::IroiParams hi = d;
    hi.filterCutoff = hi.filterResonance = hi.resonatorTune = hi.resonatorFeedback = 1.f;
    hi.echoDensity = hi.echoRepeats = hi.ambienceSpacetime = hi.ambienceDecay = 1.f;
    hi.resonatorMix = hi.echoMix = hi.ambienceMix = 1.f; hi.resonatorDissonance = 1.f; hi.echoFilter = 1.f; hi.ambienceAutoPan = 1.f;
    cs.push_back({ "every knob at max", 48000.f, hi });

    hypnos::IroiParams lo = d;
    lo.filterCutoff = lo.filterResonance = lo.resonatorTune = lo.resonatorFeedback = 0.f;
    lo.echoDensity = lo.echoRepeats = lo.ambienceSpacetime = lo.ambienceDecay = 0.f;
    lo.resonatorMix = lo.echoMix = lo.ambienceMix = 1.f; lo.echoFilter = 0.f; lo.ambienceAutoPan = 0.f; lo.filterVca = 0.5f;
    cs.push_back({ "every knob at min, mixes up", 48000.f, lo });

    cs.push_back({ "everything on, 44.1 kHz", 44100.f, on });
    cs.push_back({ "LFO sine, 96 kHz", 96000.f, m });
    cs.push_back({ "everything on, 192 kHz", 192000.f, on });

    Case sync { "host clock into SYNC, 120 BPM", 48000.f, on };
    sync.syncPulses = true;
    cs.push_back(sync);

    Case rnd { "firmware Random button", 48000.f, m };
    rnd.randomPress = true;
    cs.push_back(rnd);
    return cs;
}

static constexpr float kSeconds = 4.f;

// Stereo test signal: a 220 Hz sine for 1 s, a noise burst, an impulse, then silence for the tails.
static void testInput(long n, float sr, float& l, float& r)
{
    const float t = (float) n / sr;
    static uint32_t seed = 12345;
    if (n == 0) seed = 12345;
    seed = seed * 1664525u + 1013904223u;
    const float noise = ((float) (seed >> 8) / 8388608.f) - 1.f;
    l = r = 0.f;
    if (t < 1.f) { l = 0.5f * std::sin(2.f * (float) M_PI * 220.f * t); r = 0.5f * std::sin(2.f * (float) M_PI * 277.f * t); }
    else if (t < 1.25f) { l = 0.3f * noise; r = -0.3f * noise; }
    else if (n == (long) (2.f * sr)) { l = 0.9f; r = 0.9f; }
}

// ---------------------------------------------------------------------------------------------
// Reference: the VCV module's process(), minus the rack:: types
// ---------------------------------------------------------------------------------------------
namespace ref
{
// rack::dsp::ExponentialFilter
struct ExponentialFilter
{
    float out = 0.f;
    float lambda = 0.f;
    void setTau(float tau) { lambda = 1 / tau; }
    float process(float deltaTime, float in)
    {
        float y = out + (in - out) * lambda * deltaTime;
        if (y == out) y = in;
        out = y;
        return y;
    }
};

// rack::dsp::BooleanTrigger
struct BooleanTrigger
{
    bool state = true;
    enum Event { NONE = 0, TRIGGERED = 1, UNTRIGGERED = -1 };
    Event processEvent(bool s)
    {
        bool triggered = (s && !state);
        bool untriggered = (!s && state);
        state = s;
        return triggered ? TRIGGERED : untriggered ? UNTRIGGERED : NONE;
    }
};

// rack::dsp::SchmittTrigger (low 0, high 1)
struct SchmittTrigger
{
    bool state = true;
    enum Event { NONE = 0, TRIGGERED = 1, UNTRIGGERED = -1 };
    Event processEvent(float in)
    {
        if (state) { if (in <= 0.f) { state = false; return UNTRIGGERED; } }
        else { if (in >= 1.f) { state = true; return TRIGGERED; } }
        return NONE;
    }
};

static float clamp(float x, float a, float b) { return std::fmin(std::fmax(x, a), b); }

struct IroiVCV
{
    enum ParamId {
        FILTER_CUTOFF_PARAM, RESONATOR_TUNE_PARAM, MOD_LEVEL_PARAM, RESONANCE_PARAM, RESONATOR_FEEDBACK_PARAM,
        MOD_SPEED_PARAM, ECHO_DENSITY_PARAM, AMBIENCE_SPACETIME_PARAM, ECHO_REPEATS_PARAM, AMBIENCE_DECAY_PARAM,
        FILTER_VCA_PARAM, RESO_DRY_WET_PARAM, ECHO_DRY_WET_PARAM, AMB_DRY_WET_PARAM, MAP_MODE_PARAM, SHIFT_PARAM,
        RANDOM_PARAM, MAP_PARAM, MOD_TYPE_PARAM, FILTER_MODE_PARAM, FILTER_POSITION_PARAM, RESONATOR_DISSONANCE_PARAM,
        ECHO_FILTER_PARAM, AMBIENCE_AUTOPAN_PARAM, FILTER_CUTOFF_MOD_PARAM, RESONANCE_MOD_PARAM, RESONATOR_TUNE_MOD_PARAM,
        RESONATOR_FEEDBACK_MOD_PARAM, ECHO_DENSITY_MOD_PARAM, ECHO_REPEATS_MOD_PARAM, AMBIENCE_SPACETIME_MOD_PARAM,
        AMBIENCE_DECAY_MOD_PARAM, FILTER_CUTOFF_CV_PARAM, RESONANCE_CV_PARAM, RESONATOR_TUNE_CV_PARAM,
        RESONATOR_FEEDBACK_CV_PARAM, ECHO_DENSITY_CV_PARAM, ECHO_REPEATS_CV_PARAM, AMBIENCE_SPACETIME_CV_PARAM,
        AMBIENCE_DECAY_CV_PARAM, FILTER_CUTOFF_RND_PARAM, RESONANCE_RND_PARAM, RESONATOR_TUNE_RND_PARAM,
        RESONATOR_FEEDBACK_RND_PARAM, ECHO_DENSITY_RND_PARAM, ECHO_REPEATS_RND_PARAM, AMBIENCE_SPACETIME_RND_PARAM,
        AMBIENCE_DECAY_RND_PARAM, SLEW_TIME_PARAM, CLEAR_PARAM, PARAMS_LEN
    };

    float params[PARAMS_LEN] = {};
    // Unpatched CV inputs: getNormalVoltage(5) = 5 V for the fader CVs, 0 V elsewhere.
    float syncVoltage = 0.f;
    float randomVoltage = 0.f;

    Iroi_1_0_0Patch* patch = nullptr;
    static constexpr int kBlockSize = 32;
    AudioBuffer* bufferIn = nullptr;
    AudioBuffer* bufferOut = nullptr;
    int bufferIndex = 0;

    BooleanTrigger shiftButtonTrigger, randomButtonTrigger, mapButtonTrigger;
    SchmittTrigger randomInputTrigger, syncInputTrigger;

    struct SlewedParams
    {
        float targetValues[PARAMS_LEN] = {};
        float oldKnobValues[PARAMS_LEN] = {};
        float values[PARAMS_LEN] = {};
        ExponentialFilter paramFilter[PARAMS_LEN];
        bool slewActive = true;
        void update(int i, float& param, float sampleTime)
        {
            float knobValue = param;
            if (knobValue != oldKnobValues[i])
            {
                paramFilter[i].out = values[i] = targetValues[i] = oldKnobValues[i] = knobValue;
            }
            else
            {
                if (slewActive) oldKnobValues[i] = values[i] = paramFilter[i].process(sampleTime, targetValues[i]);
                else oldKnobValues[i] = values[i] = targetValues[i];
                param = values[i];
            }
        }
        void setSlewTime(float slewTime)
        {
            slewActive = slewTime > 0.f;
            for (int i = 0; i < PARAMS_LEN; i++) paramFilter[i].setTau(0.3f * slewTime);
        }
    };
    SlewedParams paramsSlewed;
    static constexpr std::array<ParamId, 10> slewedParamIds = {
        FILTER_CUTOFF_PARAM, RESONANCE_PARAM, RESONATOR_TUNE_PARAM, RESONATOR_FEEDBACK_PARAM, ECHO_DENSITY_PARAM,
        ECHO_REPEATS_PARAM, AMBIENCE_SPACETIME_PARAM, AMBIENCE_DECAY_PARAM, MOD_LEVEL_PARAM, MOD_SPEED_PARAM,
    };

    IroiVCV()
    {
        // configParam defaults, in the order Iroi.cpp sets them
        params[FILTER_CUTOFF_PARAM] = 1.f; params[RESONATOR_TUNE_PARAM] = 0.5f; params[MOD_LEVEL_PARAM] = 0.f;
        params[RESONANCE_PARAM] = 0.f; params[RESONATOR_FEEDBACK_PARAM] = 0.f; params[MOD_SPEED_PARAM] = 0.5f;
        params[ECHO_DENSITY_PARAM] = 0.5f; params[AMBIENCE_SPACETIME_PARAM] = 0.8f; params[ECHO_REPEATS_PARAM] = 0.f;
        params[AMBIENCE_DECAY_PARAM] = 0.5f; params[FILTER_VCA_PARAM] = 1.f; params[RESO_DRY_WET_PARAM] = 0.f;
        params[ECHO_DRY_WET_PARAM] = 0.f; params[AMB_DRY_WET_PARAM] = 0.f; params[MAP_MODE_PARAM] = 0.f;
        params[MOD_TYPE_PARAM] = 0.f; params[FILTER_MODE_PARAM] = 0.f; params[FILTER_POSITION_PARAM] = 1.f;
        params[RESONATOR_DISSONANCE_PARAM] = 0.f; params[ECHO_FILTER_PARAM] = 0.5f; params[AMBIENCE_AUTOPAN_PARAM] = 0.5f;
        params[FILTER_CUTOFF_MOD_PARAM] = 0.5f;
        params[FILTER_CUTOFF_CV_PARAM] = 1.f; params[RESONATOR_TUNE_CV_PARAM] = 1.f;
        params[ECHO_DENSITY_CV_PARAM] = 1.f; params[AMBIENCE_SPACETIME_CV_PARAM] = 1.f;
        for (int i = FILTER_CUTOFF_RND_PARAM; i <= AMBIENCE_DECAY_RND_PARAM; ++i) params[i] = 0.5f;
        params[SLEW_TIME_PARAM] = 0.2f;

        // (fast_log/pow tables are set by IroiEngine's constructor, called first in each render)
        patch = new Iroi_1_0_0Patch();
        bufferIn = AudioBuffer::create(2, kBlockSize);
        bufferOut = AudioBuffer::create(2, kBlockSize);
    }
    ~IroiVCV()
    {
        delete patch;
        AudioBuffer::destroy(bufferIn);
        AudioBuffer::destroy(bufferOut);
    }

    void setFrom(const hypnos::IroiParams& p)
    {
        params[FILTER_CUTOFF_PARAM] = p.filterCutoff; params[RESONANCE_PARAM] = p.filterResonance;
        params[RESONATOR_TUNE_PARAM] = p.resonatorTune; params[RESONATOR_FEEDBACK_PARAM] = p.resonatorFeedback;
        params[ECHO_DENSITY_PARAM] = p.echoDensity; params[ECHO_REPEATS_PARAM] = p.echoRepeats;
        params[AMBIENCE_SPACETIME_PARAM] = p.ambienceSpacetime; params[AMBIENCE_DECAY_PARAM] = p.ambienceDecay;
        params[MOD_LEVEL_PARAM] = p.modLevel; params[MOD_SPEED_PARAM] = p.modSpeed;
        params[FILTER_VCA_PARAM] = p.filterVca; params[RESO_DRY_WET_PARAM] = p.resonatorMix;
        params[ECHO_DRY_WET_PARAM] = p.echoMix; params[AMB_DRY_WET_PARAM] = p.ambienceMix;
        params[MOD_TYPE_PARAM] = p.modType; params[FILTER_MODE_PARAM] = p.filterMode;
        params[FILTER_POSITION_PARAM] = p.filterPosition; params[RESONATOR_DISSONANCE_PARAM] = p.resonatorDissonance;
        params[ECHO_FILTER_PARAM] = p.echoFilter; params[AMBIENCE_AUTOPAN_PARAM] = p.ambienceAutoPan;
        params[FILTER_CUTOFF_MOD_PARAM] = p.modToCutoff; params[RESONANCE_MOD_PARAM] = p.modToResonance;
        params[RESONATOR_TUNE_MOD_PARAM] = p.modToTune; params[RESONATOR_FEEDBACK_MOD_PARAM] = p.modToFeedback;
        params[ECHO_DENSITY_MOD_PARAM] = p.modToDensity; params[ECHO_REPEATS_MOD_PARAM] = p.modToRepeats;
        params[AMBIENCE_SPACETIME_MOD_PARAM] = p.modToSpacetime; params[AMBIENCE_DECAY_MOD_PARAM] = p.modToDecay;
        params[FILTER_CUTOFF_RND_PARAM] = p.rndCutoff; params[RESONANCE_RND_PARAM] = p.rndResonance;
        params[RESONATOR_TUNE_RND_PARAM] = p.rndTune; params[RESONATOR_FEEDBACK_RND_PARAM] = p.rndFeedback;
        params[ECHO_DENSITY_RND_PARAM] = p.rndDensity; params[ECHO_REPEATS_RND_PARAM] = p.rndRepeats;
        params[AMBIENCE_SPACETIME_RND_PARAM] = p.rndSpacetime; params[AMBIENCE_DECAY_RND_PARAM] = p.rndDecay;
    }

    void updatePatchParameters(PatchCtrls* patchCtrls, PatchCvs* patchCvs, Ui* ui)
    {
        patchCtrls->filterVol = params[FILTER_VCA_PARAM] * clamp(5.f / 5.f, 0.f, 1.f);
        patchCtrls->resonatorVol = params[RESO_DRY_WET_PARAM] * clamp(5.f / 5.f, 0.f, 1.f);
        patchCtrls->echoVol = params[ECHO_DRY_WET_PARAM] * clamp(5.f / 5.f, 0.f, 1.f);
        patchCtrls->ambienceVol = params[AMB_DRY_WET_PARAM] * clamp(5.f / 5.f, 0.f, 1.f);

        ui->SetFilterCutoffMain(params[FILTER_CUTOFF_PARAM]);
        patchCtrls->filterResonance = params[RESONANCE_PARAM];
        patchCtrls->filterMode = params[FILTER_MODE_PARAM] / 4.0f;
        patchCtrls->filterPosition = (params[FILTER_POSITION_PARAM] - 1) / 3.0f;

        patchCtrls->resonatorTune = params[RESONATOR_TUNE_PARAM];
        patchCtrls->resonatorFeedback = params[RESONATOR_FEEDBACK_PARAM];
        patchCtrls->resonatorDissonance = params[RESONATOR_DISSONANCE_PARAM];

        patchCtrls->echoDensity = params[ECHO_DENSITY_PARAM];
        patchCtrls->echoRepeats = params[ECHO_REPEATS_PARAM];
        patchCtrls->echoFilter = params[ECHO_FILTER_PARAM];

        patchCtrls->ambienceSpacetime = params[AMBIENCE_SPACETIME_PARAM];
        patchCtrls->ambienceDecay = params[AMBIENCE_DECAY_PARAM];
        patchCtrls->ambienceAutoPan = params[AMBIENCE_AUTOPAN_PARAM];

        patchCtrls->modSpeed = params[MOD_SPEED_PARAM];
        patchCtrls->modLevel = params[MOD_LEVEL_PARAM];
        patchCtrls->modType = params[MOD_TYPE_PARAM] / 6.f;

        patchCtrls->filterCutoffModAmount = params[FILTER_CUTOFF_MOD_PARAM];
        patchCtrls->filterResonanceModAmount = params[RESONANCE_MOD_PARAM];
        patchCtrls->resonatorTuneModAmount = params[RESONATOR_TUNE_MOD_PARAM];
        patchCtrls->resonatorFeedbackModAmount = params[RESONATOR_FEEDBACK_MOD_PARAM];
        patchCtrls->echoDensityModAmount = params[ECHO_DENSITY_MOD_PARAM];
        patchCtrls->echoRepeatsModAmount = params[ECHO_REPEATS_MOD_PARAM];
        patchCtrls->ambienceSpacetimeModAmount = params[AMBIENCE_SPACETIME_MOD_PARAM];
        patchCtrls->ambienceDecayModAmount = params[AMBIENCE_DECAY_MOD_PARAM];

        patchCtrls->filterCutoffCvAmount = params[FILTER_CUTOFF_CV_PARAM];
        patchCtrls->filterResonanceCvAmount = params[RESONANCE_CV_PARAM];
        patchCtrls->resonatorTuneCvAmount = params[RESONATOR_TUNE_CV_PARAM];
        patchCtrls->resonatorFeedbackCvAmount = params[RESONATOR_FEEDBACK_CV_PARAM];
        patchCtrls->echoDensityCvAmount = params[ECHO_DENSITY_CV_PARAM];
        patchCtrls->echoRepeatsCvAmount = params[ECHO_REPEATS_CV_PARAM];
        patchCtrls->ambienceSpacetimeCvAmount = params[AMBIENCE_SPACETIME_CV_PARAM];
        patchCtrls->ambienceDecayCvAmount = params[AMBIENCE_DECAY_CV_PARAM];

        patchCvs->filterCutoff = patchCvs->filterResonance = clamp(0.f / 10.f, -0.5f, 1.f);
        patchCvs->resonatorTune = patchCvs->resonatorFeedback = clamp(0.f / 10.f, -0.5f, 1.f);
        patchCvs->echoDensity = patchCvs->echoRepeats = clamp(0.f / 10.f, -0.5f, 1.f);
        patchCvs->ambienceSpacetime = patchCvs->ambienceDecay = clamp(0.f / 10.f, -0.5f, 1.f);

        patchCtrls->filterCutoffRndAmount = params[FILTER_CUTOFF_RND_PARAM];
        patchCtrls->filterResonanceRndAmount = params[RESONANCE_RND_PARAM];
        patchCtrls->resonatorTuneRndAmount = params[RESONATOR_TUNE_RND_PARAM];
        patchCtrls->resonatorFeedbackRndAmount = params[RESONATOR_FEEDBACK_RND_PARAM];
        patchCtrls->echoDensityRndAmount = params[ECHO_DENSITY_RND_PARAM];
        patchCtrls->echoRepeatsRndAmount = params[ECHO_REPEATS_RND_PARAM];
        patchCtrls->ambienceSpacetimeRndAmount = params[AMBIENCE_SPACETIME_RND_PARAM];
        patchCtrls->ambienceDecayRndAmount = params[AMBIENCE_DECAY_RND_PARAM];

        const int mapMode = (int) std::round(params[MAP_MODE_PARAM]);
        switch (mapMode)
        {
            default:
            case 0: patchCtrls->mapTarget = 0.33f; break;
            case 1: patchCtrls->mapTarget = 0.f; break;
            case 2: patchCtrls->mapTarget = 1.f; break;
        }
    }

    void updateSlewedParams(float sampleTime)
    {
        paramsSlewed.setSlewTime(params[SLEW_TIME_PARAM]);
        for (ParamId id : slewedParamIds) paramsSlewed.update(id, params[id], sampleTime);
    }

    void processButtons()
    {
        auto shiftEvent = shiftButtonTrigger.processEvent(params[SHIFT_PARAM] > 0.f);
        if (shiftEvent == BooleanTrigger::TRIGGERED) patch->buttonChanged(SHIFT_BUTTON, Patch::ON, 0);
        else if (shiftEvent == BooleanTrigger::UNTRIGGERED) patch->buttonChanged(SHIFT_BUTTON, Patch::OFF, 0);

        auto randomButtonEvent = randomButtonTrigger.processEvent(params[RANDOM_PARAM] > 0.f);
        if (randomButtonEvent == BooleanTrigger::TRIGGERED) patch->buttonChanged(RANDOM_BUTTON, Patch::ON, 0);
        else if (randomButtonEvent == BooleanTrigger::UNTRIGGERED) patch->buttonChanged(RANDOM_BUTTON, Patch::OFF, 0);

        auto mapButtonEvent = mapButtonTrigger.processEvent(params[MAP_PARAM] > 0.f);
        if (mapButtonEvent == BooleanTrigger::TRIGGERED) patch->buttonChanged(MAP_BUTTON, Patch::ON, 0);
        else if (mapButtonEvent == BooleanTrigger::UNTRIGGERED) patch->buttonChanged(MAP_BUTTON, Patch::OFF, 0);

        auto randomInputEvent = randomInputTrigger.processEvent(randomVoltage);
        if (randomInputEvent == SchmittTrigger::TRIGGERED) patch->buttonChanged(RANDOM_IN, Patch::ON, 0);
        else if (randomInputEvent == SchmittTrigger::UNTRIGGERED) patch->buttonChanged(RANDOM_IN, Patch::OFF, 0);

        auto syncInputEvent = syncInputTrigger.processEvent(syncVoltage);
        if (syncInputEvent == SchmittTrigger::TRIGGERED) patch->buttonChanged(SYNC_IN, Patch::ON, 0);
        else if (syncInputEvent == SchmittTrigger::UNTRIGGERED) patch->buttonChanged(SYNC_IN, Patch::OFF, 0);
    }

    // Audio in volts: the module divides by 5 on the way in and multiplies by 5 on the way out,
    // so a plugin sample of 1.0 is 5 V. Both outputs patched.
    void process(float sampleTime, float voltsInL, float voltsInR, float& voltsOutL, float& voltsOutR)
    {
        processButtons();
        if (bufferIndex == kBlockSize)
        {
            updateSlewedParams(sampleTime * kBlockSize);
            updatePatchParameters(patch->getPatchCtrls(), patch->getPatchCvs(), patch->getUi());
            bufferOut->copyFrom(*bufferIn);
            patch->processAudio(*bufferOut);
            bufferIndex = 0;
        }
        bufferIn->getSamples(LEFT_CHANNEL)[bufferIndex] = voltsInL / 5.f;
        bufferIn->getSamples(RIGHT_CHANNEL)[bufferIndex] = voltsInR / 5.f;
        voltsOutL = 5.f * bufferOut->getSamples(LEFT_CHANNEL)[bufferIndex];
        voltsOutR = 5.f * bufferOut->getSamples(RIGHT_CHANNEL)[bufferIndex];
        bufferIndex++;
    }
};
} // namespace ref

// ---------------------------------------------------------------------------------------------

extern "C" void arm_srand32(uint32_t s);

static bool syncHigh(long n, float sr)
{
    const long period = (long) (sr * 0.5f);       // 120 BPM quarter notes
    const long width = (long) (sr * 0.005f);      // 5 ms gate
    return (n % period) < width;
}
static bool randomHigh(long n, float sr)
{
    return n >= (long) (1.5f * sr) && n < (long) (1.5f * sr) + (long) (0.02f * sr);
}

static int render(bool reference, int caseIndex, const char* path)
{
    const auto cases = makeCases();
    if (caseIndex < 0 || caseIndex >= (int) cases.size()) return 2;
    const Case& c = cases[(size_t) caseIndex];
    const long total = (long) (kSeconds * c.sampleRate);
    std::vector<float> out((size_t) total * 2);

    hypnos::owlSampleRate = c.sampleRate;
    hypnos::IroiEngine engine;   // also sets up the OWL tables
    if (reference)
    {
        ref::IroiVCV module;     // built at this sample rate, as VCV builds it at the engine's rate
        module.setFrom(c.p);
        for (long n = 0; n < total; ++n)
        {
            float l, r;
            testInput(n, c.sampleRate, l, r);
            l *= 5.f;   // the same signal as a voltage into the module
            r *= 5.f;
            module.syncVoltage = (c.syncPulses && syncHigh(n, c.sampleRate)) ? 10.f : 0.f;
            module.params[ref::IroiVCV::RANDOM_PARAM] = (c.randomPress && randomHigh(n, c.sampleRate)) ? 1.f : 0.f;
            module.process(1.f / c.sampleRate, l, r, out[(size_t) n * 2], out[(size_t) n * 2 + 1]);
        }
    }
    else
    {
        engine.prepare(c.sampleRate);
        engine.setParams(c.p);
        for (long n = 0; n < total; ++n)
        {
            float l, r;
            testInput(n, c.sampleRate, l, r);
            engine.setButton(hypnos::IroiEngine::Button::sync, c.syncPulses && syncHigh(n, c.sampleRate));
            engine.setButton(hypnos::IroiEngine::Button::random, c.randomPress && randomHigh(n, c.sampleRate));
            // The plugin gets what the module computes from that voltage, and its output is
            // compared as the voltage the module would put out.
            const float vl = l * 5.f, vr = r * 5.f;
            float yl, yr;
            engine.processSample(vl / 5.f, vr / 5.f, yl, yr);
            out[(size_t) n * 2] = 5.f * yl;
            out[(size_t) n * 2 + 1] = 5.f * yr;
        }
    }

    FILE* f = std::fopen(path, "wb");
    if (!f) return 2;
    std::fwrite(out.data(), sizeof(float), out.size(), f);
    std::fclose(f);
    return 0;
}

static std::vector<float> load(const std::string& path)
{
    std::vector<float> v;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return v;
    std::fseek(f, 0, SEEK_END);
    long bytes = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    v.resize((size_t) bytes / sizeof(float));
    if (std::fread(v.data(), sizeof(float), v.size(), f) != v.size()) v.clear();
    std::fclose(f);
    return v;
}

int main(int argc, char** argv)
{
    if (argc == 5 && std::strcmp(argv[1], "--render") == 0)
        return render(std::strcmp(argv[2], "ref") == 0, std::atoi(argv[3]), argv[4]);

    const auto cases = makeCases();
    const std::string self = argv[0];
    const char* tmpEnv = std::getenv("TMPDIR");
    const std::string tmp = tmpEnv ? tmpEnv : "/tmp";
    int failures = 0;

    std::printf("Null test: Hypnos engine vs the VCV Rack module's own wrapper logic (%d cases)\n\n", (int) cases.size());
    for (int i = 0; i < (int) cases.size(); ++i)
    {
        const std::string a = tmp + "/hypnos_null_ref_" + std::to_string(i) + ".f32";
        const std::string b = tmp + "/hypnos_null_port_" + std::to_string(i) + ".f32";
        const std::string ca = "\"" + self + "\" --render ref " + std::to_string(i) + " \"" + a + "\"";
        const std::string cb = "\"" + self + "\" --render port " + std::to_string(i) + " \"" + b + "\"";
        if (std::system(ca.c_str()) != 0 || std::system(cb.c_str()) != 0)
        {
            std::printf("  [!!] %-36s could not render\n", cases[(size_t) i].name);
            ++failures;
            continue;
        }
        auto x = load(a), y = load(b);
        if (x.empty() || x.size() != y.size())
        {
            std::printf("  [!!] %-36s renders differ in length\n", cases[(size_t) i].name);
            ++failures;
            continue;
        }
        double maxDiff = 0, energy = 0;
        long firstDiff = -1;
        bool finite = true;
        for (size_t k = 0; k < x.size(); ++k)
        {
            if (!std::isfinite(x[k]) || !std::isfinite(y[k])) finite = false;
            const double d = std::fabs((double) x[k] - (double) y[k]);
            if (d > 0 && firstDiff < 0) firstDiff = (long) (k / 2);
            maxDiff = std::fmax(maxDiff, d);
            energy += (double) x[k] * x[k];
        }
        const double rmsDb = 10 * std::log10(energy / (double) x.size() / 25.0 + 1e-30);  // volts back to plugin level
        const bool identical = maxDiff == 0;
        const bool ok = finite && (identical || maxDiff <= 1e-6);
        if (!ok) ++failures;
        if (identical)
            std::printf("  [ok] %-36s bit-identical   (output %.1f dBFS RMS)\n", cases[(size_t) i].name, rmsDb);
        else
            std::printf("  [%s] %-36s max difference %.1f dBFS from sample %ld%s\n", ok ? "ok" : "!!", cases[(size_t) i].name,
                        20 * std::log10(maxDiff + 1e-30), firstDiff, finite ? "" : " (NaN/inf!)");
        std::remove(a.c_str());
        std::remove(b.c_str());
    }
    std::printf("\nRESULT: %s\n", failures == 0 ? "every case matches" : "MISMATCH");
    return failures == 0 ? 0 : 1;
}
