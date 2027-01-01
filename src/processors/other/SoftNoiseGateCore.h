#pragma once

// Independently authored linked stereo downward expander. GPL-3.0.
// No lookahead, file I/O, allocation or locking on the audio thread.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace ToneLabSoftGate
{
inline bool finite (float value) noexcept
{
    return (std::bit_cast<std::uint32_t> (value) & 0x7f800000u) != 0x7f800000u;
}

inline float bounded (float value, float low, float high, float fallback) noexcept
{
    return finite (value) ? std::clamp (value, low, high) : fallback;
}

struct Settings
{
    float thresholdDb = -52.0f;
    float rangeDb = 18.0f;
    float releaseMs = 240.0f;
    float ratio = 2.5f;
    float attackMs = 2.0f;
    float holdMs = 70.0f;
    float kneeDb = 8.0f;
};

class Core
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = 48000.0f;
        // Use bitwise float check because the upstream build may use fast-math.
        rate = bounded (static_cast<float> (sampleRate), 1000.0f, 384000.0f, rate);
        detector = 0.0f;
        reductionDb = 0.0f;
        holdSamples = 0;
        open = false;
        detectorRelease = coefficient (30.0f);
        setSettings (Settings {});
    }

    void setSettings (Settings s) noexcept
    {
        current.thresholdDb = bounded (s.thresholdDb, -90.0f, -12.0f, -52.0f);
        current.rangeDb = bounded (s.rangeDb, 0.0f, 60.0f, 18.0f);
        current.ratio = bounded (s.ratio, 1.0f, 8.0f, 2.5f);
        current.attackMs = bounded (s.attackMs, 0.2f, 30.0f, 2.0f);
        current.holdMs = bounded (s.holdMs, 0.0f, 300.0f, 70.0f);
        current.releaseMs = bounded (s.releaseMs, 20.0f, 1200.0f, 240.0f);
        current.kneeDb = bounded (s.kneeDb, 0.0f, 18.0f, 8.0f);
        gainOpen = coefficient (current.attackMs);
        gainClose = coefficient (current.releaseMs);
        openThreshold = dbToGain (current.thresholdDb + hysteresis * 0.5f);
        closeThreshold = dbToGain (current.thresholdDb - hysteresis * 0.5f);
        holdLength = static_cast<int> (rate * current.holdMs * 0.001f + 0.5f);
        holdSamples = std::min (holdSamples, holdLength);
    }

    // dB-space C1-continuous expansion knee.
    // Output gain is bounded at [0,range] dB of reduction, never boosted.
    static float targetReduction (float levelDb, float thresholdDb, float ratio,
                                  float kneeDb, float rangeDb) noexcept
    {
        const float distance = thresholdDb - levelDb;
        float below = 0.0f;
        if (kneeDb <= 0.0001f || distance >= kneeDb * 0.5f)
            below = std::max (0.0f, distance);
        else if (distance > -kneeDb * 0.5f)
        {
            const float x = distance + kneeDb * 0.5f;
            below = x * x / (2.0f * kneeDb);
        }
        return std::clamp (below * (ratio - 1.0f), 0.0f, rangeDb);
    }

    void process (float* const* channels, int count, int frames) noexcept
    {
        for (int n = 0; n < frames; ++n)
        {
            // Peak-link using abs(max) rather than a signed mono sum: opposite phase
            // stereo cannot cancel the detector and the stereo image stays intact.
            float peak = 0.0f;
            for (int ch = 0; ch < count; ++ch)
            {
                auto& sample = channels[ch][n];
                if (! finite (sample))
                    sample = 0.0f;
                peak = std::max (peak, std::min (std::abs (sample), 16.0f));
            }
            detector = std::max (peak, detector * detectorRelease);
            if (detector < 1.0e-12f)
                detector = 0.0f;

            if (detector >= openThreshold)
            {
                open = true;
                holdSamples = holdLength;
            }
            else if (open)
            {
                if (detector >= closeThreshold)
                    holdSamples = holdLength;
                else if (holdSamples > 0)
                    --holdSamples;
                else
                    open = false;
            }

            // A 3 dB hysteresis changes the expansion reference while open;
            // the hold stage temporarily freezes gain below close threshold.
            const float reference = current.thresholdDb + (open ? -hysteresis * 0.5f : hysteresis * 0.5f);
            const float detectorDb = 20.0f * std::log10 (std::max (1.0e-12f, detector));
            const float target = open && holdSamples > 0 && detector < closeThreshold
                                    && current.rangeDb > 0.0f && current.ratio > 1.0f
                                    ? reductionDb
                                    : targetReduction (detectorDb, reference, current.ratio,
                                                       current.kneeDb, current.rangeDb);
            // Smooth the gain in dB, including parameter edits. Do not clamp the
            // *current* reduction against newly changed range: that would click.
            // A new range/ratio of zero or unity releases over the attack time.
            const float a = target < reductionDb ? gainOpen : gainClose;
            reductionDb = target + a * (reductionDb - target);
            if (reductionDb < 1.0e-5f)
                reductionDb = 0.0f;
            const float gain = dbToGain (-reductionDb);
            for (int ch = 0; ch < count; ++ch)
                channels[ch][n] *= gain;
        }
    }

    float getReductionDb() const noexcept { return reductionDb; }
    bool isOpen() const noexcept { return open; }

private:
    static float dbToGain (float x) noexcept { return std::pow (10.0f, x * 0.05f); }
    float coefficient (float ms) const noexcept
    {
        return std::exp (-1000.0f / (rate * ms));
    }

    static constexpr float hysteresis = 3.0f;
    Settings current;
    float rate = 48000.0f;
    float detector = 0.0f, reductionDb = 0.0f, detectorRelease = 0.0f;
    float gainOpen = 0.0f, gainClose = 0.0f;
    float openThreshold = 0.0f, closeThreshold = 0.0f;
    int holdLength = 0, holdSamples = 0;
    bool open = false;
};
} // namespace ToneLabSoftGate
