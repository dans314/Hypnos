// Hypnos: the original Iroi engine (filter, resonator, echo, ambience, modulation),
// driven exactly the way Befaco's VCV Rack module drives it.
//
// The parameter mapping, the 32-sample blocking and the button handling follow
// IroiVCV::process() and updatePatchParameters() in Befaco's src/Iroi.cpp
// (Copyright (C) VCV and contributors, GPL-3.0-or-later; Iroi module by Ewan Hemingway).
// tests/null/NullTest.cpp checks this file against a copy of that logic.
//
// Plain C++ with no JUCE, so the null test can use it too.
// GPLv3: see LICENSE.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

class Iroi_1_0_0Patch;
class AudioBuffer;

namespace hypnos
{

// Raw values in the same units as the VCV module's parameters.
struct IroiParams
{
    // Main knobs, 0..1
    float filterCutoff = 1.f;
    float filterResonance = 0.f;
    float resonatorTune = 0.5f;
    float resonatorFeedback = 0.f;
    float echoDensity = 0.5f;
    float echoRepeats = 0.f;
    float ambienceSpacetime = 0.8f;
    float ambienceDecay = 0.5f;
    float modLevel = 0.f;
    float modSpeed = 0.5f;

    // The module's four faders, 0..1
    float filterVca = 1.f;
    float resonatorMix = 0.f;
    float echoMix = 0.f;
    float ambienceMix = 0.f;

    // The module's Shift layer
    float modType = 0.f;          // 0..6: random, sine, ramp, inverted ramp, square, S&H, envelope follower
    float filterMode = 0.f;       // 0..3: low-pass, band-pass, high-pass, comb
    float filterPosition = 1.f;   // 1..4
    float resonatorDissonance = 0.f;
    float echoFilter = 0.5f;
    float ambienceAutoPan = 0.5f;

    // How much the module's LFO moves each main knob, 0..1
    float modToCutoff = 0.5f;
    float modToResonance = 0.f;
    float modToTune = 0.f;
    float modToFeedback = 0.f;
    float modToDensity = 0.f;
    float modToRepeats = 0.f;
    float modToSpacetime = 0.f;
    float modToDecay = 0.f;

    // Random amounts (also used by the firmware's own random button handling)
    float rndCutoff = 0.5f;
    float rndResonance = 0.5f;
    float rndTune = 0.5f;
    float rndFeedback = 0.5f;
    float rndDensity = 0.5f;
    float rndRepeats = 0.5f;
    float rndSpacetime = 0.5f;
    float rndDecay = 0.5f;
};

class IroiEngine
{
public:
    static constexpr int kBlockSize = 32;     // the firmware's fixed block
    static constexpr int kLatencySamples = 32;

    enum class Button { random, sync, count };

    IroiEngine();
    ~IroiEngine();
    IroiEngine(const IroiEngine&) = delete;
    IroiEngine& operator=(const IroiEngine&) = delete;

    // Allocates. Call from prepareToPlay, never from the audio thread.
    // The first call builds the patch; later calls rebuild its DSP, which clears every delay line.
    void prepare(float sampleRate);
    bool isPrepared() const noexcept { return patch_ != nullptr; }

    // Taken at the next 32-sample boundary, as the VCV module does.
    void setParams(const IroiParams& p) noexcept { params_ = p; }

    // A button or gate level; an edge reaches the firmware before the next sample.
    void setButton(Button b, bool down) noexcept { wanted_[(std::size_t) b] = down; }

    // One stereo sample in, one out, 32 samples late.
    inline void processSample(float inL, float inR, float& outL, float& outR) noexcept
    {
        dispatchButtons();
        if (index_ == kBlockSize)
        {
            runBlock();
            index_ = 0;
        }
        inL_[index_] = inL;
        inR_[index_] = inR;
        outL = outL_[index_];
        outR = outR_[index_];
        ++index_;
    }

    // The module's LFO, -1..1, for meters and later modulation.
    float modValue() const noexcept;

private:
    void dispatchButtons() noexcept;
    void runBlock() noexcept;
    void applyParams() noexcept;

    Iroi_1_0_0Patch* patch_ = nullptr;
    AudioBuffer* in_ = nullptr;
    AudioBuffer* out_ = nullptr;
    float* inL_ = nullptr;
    float* inR_ = nullptr;
    float* outL_ = nullptr;
    float* outR_ = nullptr;
    int index_ = 0;
    bool firstSample_ = false;
    uint32_t randomState_ = 33641;   // the OWL SDK's own starting seed

    IroiParams params_;
    std::array<bool, (std::size_t) Button::count> wanted_ {};
    std::array<bool, (std::size_t) Button::count> sent_ {};
};

} // namespace hypnos
