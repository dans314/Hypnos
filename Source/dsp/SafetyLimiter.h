#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>

// Hypnos: the always-on safety limiter at the very end of the chain.
// Iroi's echo, ambience and resonator deliberately push feedback past 1.0 at the top of
// their ranges; this keeps the output under the ceiling without colouring anything below it.
// Peak-following with an instant attack (no look-ahead, so no extra latency) and a smooth release.
// Non-finite samples are replaced by silence so a fault can never reach the speakers.
class SafetyLimiter
{
public:
    void prepare (double sampleRate) noexcept
    {
        releaseCoeff = (float) std::exp (-1.0 / (0.08 * sampleRate));   // 80 ms release
        envelope = 0.f;
        reduction.store (0.f, std::memory_order_relaxed);
    }

    // Processes one stereo sample in place.
    inline void process (float& l, float& r) noexcept
    {
        if (! std::isfinite (l) || ! std::isfinite (r))
        {
            l = r = 0.f;
            return;
        }
        const float peak = std::max (std::abs (l), std::abs (r));
        envelope = peak > envelope ? peak : peak + releaseCoeff * (envelope - peak);
        if (envelope > ceiling)
        {
            const float gain = ceiling / envelope;
            l *= gain;
            r *= gain;
            if (1.f - gain > blockReduction)
                blockReduction = 1.f - gain;
        }
    }

    // Call once per host block: publishes how hard it worked, for the LIMIT light.
    void endBlock() noexcept
    {
        reduction.store (blockReduction, std::memory_order_relaxed);
        blockReduction = 0.f;
    }

    // 0 = idle, up to 1 = full gain reduction, during the last block.
    float getReduction() const noexcept { return reduction.load (std::memory_order_relaxed); }

    static constexpr float ceiling = 0.966f;   // -0.3 dBFS

private:
    float releaseCoeff = 0.f;
    float envelope = 0.f;
    float blockReduction = 0.f;
    std::atomic<float> reduction { 0.f };
};
