#pragma once
#include <algorithm>
#include <cmath>
#include <bit>
#include <cstdint>
#include <limits>

// Standalone listening safety only. Never modifies the VST3/offline render path.
// This is a digital peak ceiling, not a guarantee about physical speaker volume.
class ToneLabMonitorGuard
{
public:
    void prepare (double sampleRate) noexcept
    {
        const auto rate = std::max (8000.0, sampleRate);
        fadeStep = float (1.0 / (0.025 * rate));
        recovery = float (1.0 - std::exp (-1.0 / (0.100 * rate)));
        reset();
    }

    void reset() noexcept { fade = 0; limit = 1; }

    void process (float* const* channels, int count, int samples, bool armed) noexcept
    {
        if (! armed)
        {
            for (int ch=0; ch<count; ++ch)
                std::fill_n (channels[ch], samples, 0.0f);
            reset();
            return;
        }

        // If invalid input is ever received, mute the whole block and ramp from zero.
        for (int ch=0; ch<count; ++ch)
            for (int i=0; i<samples; ++i)
                if (! finiteSample (channels[ch][i]))
                {
                    for (int c=0; c<count; ++c)
                        std::fill_n (channels[c], samples, 0.0f);
                    reset();
                    return;
                }
        for (int i=0; i<samples; ++i)
        {
            float peak = 0;
            for (int ch=0; ch<count; ++ch)
                peak = std::max (peak, std::abs (channels[ch][i]));
            // Linked channels; deterministic ceiling, fast attack / smooth recovery.
            const float needed = peak > ceiling ? ceiling/peak : 1.0f;
            limit = std::min (needed, limit + (1.0f-limit)*recovery);
            fade = std::min (1.0f, fade+fadeStep);
            const float gain = fade*limit;
            for (int ch=0; ch<count; ++ch)
                channels[ch][i] *= gain;
        }
    }
    static bool finiteSample(float value) noexcept
    {
        static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float)==sizeof(std::uint32_t));
        return (std::bit_cast<std::uint32_t>(value) & 0x7f800000u) != 0x7f800000u;
    }
    static constexpr float ceiling=0.89125094f; // -1 dBFS peak, not true peak
private:
    float fade=0.0f, limit=1.0f, fadeStep=1.0f/(.025f*48000.f), recovery=.0002f;
};
