#pragma once
#include "../BaseProcessor.h"
#include "SoftNoiseGateCore.h"

class SoftNoiseGate final : public BaseProcessor
{
public:
    explicit SoftNoiseGate (UndoManager* um);
    ProcessorType getProcessorType() const override { return Other; }

    static ParamLayout createParameterLayout();
    void prepare (double sampleRate, int samplesPerBlock) override;
    void processAudio (AudioBuffer<float>& buffer) override;
    void processAudioBypassed (AudioBuffer<float>& buffer) override;
    bool getCustomComponents (OwnedArray<Component>& comps, chowdsp::HostContextProvider&) override;
    float getReductionDb() const noexcept { return meterState->load (std::memory_order_relaxed); }

private:
    ToneLabSoftGate::Core core;
    chowdsp::FloatParameter* threshold = nullptr;
    chowdsp::FloatParameter* range = nullptr;
    chowdsp::FloatParameter* release = nullptr;
    chowdsp::FloatParameter* ratio = nullptr;
    chowdsp::FloatParameter* attack = nullptr;
    chowdsp::FloatParameter* hold = nullptr;
    chowdsp::FloatParameter* knee = nullptr;
    // UI may outlive the graph briefly during rebuild; meter never holds a processor pointer.
    std::shared_ptr<std::atomic<float>> meterState = std::make_shared<std::atomic<float>> (0.0f);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoftNoiseGate)
};
