// Real-time-safe switching policy for seven preloaded graphs. DSP ownership is external.
// Independently authored Guitar Tone Lab component, GPL-3.0.
#pragma once
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>
class SceneTransition
{
public:
    static constexpr int slots = 7;
    static constexpr float fadeMilliseconds = 15.0f;
    struct Block
    {
        int from = -1, to = -1, offset = 0, length = 1;
        bool transitioning() const noexcept { return to >= 0 && from != to; }
        float targetGain(int frame) const noexcept
        {
            return transitioning() ? std::clamp(float(offset + frame) / float(length), 0.0f, 1.0f) : 1.0f;
        }
        float sourceGain(int frame) const noexcept { return 1.0f - targetGain(frame); }
    };
    void prepare(double sampleRate, int initialSlot, uint32_t ready) noexcept
    {
        // Single caller, while playback is stopped. The prepared bank remains immutable during playback.
        fadeLength = std::max(1, int(std::lround(sampleRate * fadeMilliseconds / 1000.0)));
        readyMask.store(ready & ((1u << slots) - 1u), std::memory_order_release);
        active = isReady(initialSlot) ? initialSlot : -1;
        target = active;
        fadeOffset = 0;
        requested.store(active, std::memory_order_release);
        reportedActive.store(active, std::memory_order_release);
    }
    bool request(int slot) noexcept
    {
        if (!isReady(slot)) return false;
        requested.store(slot, std::memory_order_release);
        return true;
    }
    int activeSlot() const noexcept { return reportedActive.load(std::memory_order_acquire); }
    Block beginBlock() noexcept
    {
        // Audio thread only. A rapid request is coalesced to the latest valid slot.
        if (target == active)
        {
            const auto next = requested.load(std::memory_order_acquire);
            if (next != active && isReady(next))
            {
                if (active < 0) { active = next; target = next; reportedActive.store(active,std::memory_order_release); }
                else { target = next; fadeOffset = 0; }
            }
        }
        return {active,target,fadeOffset,fadeLength};
    }
    void endBlock(int frames) noexcept
    {
        if (target == active || frames <= 0) return;
        fadeOffset = std::min(fadeLength, fadeOffset + std::min(frames, fadeLength));
        if (fadeOffset >= fadeLength)
        {
            active = target;
            fadeOffset = 0;
            reportedActive.store(active, std::memory_order_release);
        }
    }
private:
    bool isReady(int slot) const noexcept
    {
        return slot >= 0 && slot < slots && (readyMask.load(std::memory_order_acquire) & (1u << slot)) != 0;
    }
    std::atomic<uint32_t> readyMask {0};
    std::atomic<int> requested {-1}, reportedActive {-1};
    int active = -1, target = -1, fadeOffset = 0, fadeLength = 1;
};
