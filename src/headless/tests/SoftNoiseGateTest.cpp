#include "processors/ProcessorStore.h"
#include "processors/other/SoftNoiseGate.h"
#include "gui/ToneLabUiText.h"

namespace
{
void setParam (BaseProcessor& proc, const String& id, float value)
{
    auto* p = proc.getVTS().getParameter (id);
    jassert (p != nullptr);
    if (p != nullptr)
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void renderDC (BaseProcessor& proc, AudioBuffer<float>& block, float left, float right, int blocks)
{
    for (int b = 0; b < blocks; ++b)
    {
        FloatVectorOperations::fill (block.getWritePointer (0), left, block.getNumSamples());
        if (block.getNumChannels() > 1)
            FloatVectorOperations::fill (block.getWritePointer (1), right, block.getNumSamples());
        proc.processAudioBlock (block);
    }
}

class SoftNoiseGateTest final : public UnitTest
{
public:
    SoftNoiseGateTest() : UnitTest ("Soft Noise Gate Test") {}
    void runTest() override
    {
        beginTest ("Independent store registration and Japanese label");
        ProcessorStore store;
        auto old = store.createProcByName ("Gate");
        auto p = store.createProcByName ("Soft Noise Gate");
        expect (old != nullptr && p != nullptr);
        if (old == nullptr || p == nullptr) return;
        expectEquals (old->getParameters().size(), 6);
        expectEquals (p->getParameters().size(), 8);
        expectEquals (p->getNumInputs(), 1);
        expectEquals (p->getNumOutputs(), 1);
        expect (ToneLabText::categoryFor ("Soft Noise Gate") == ToneLabText::Category::Basic);
        auto* gate = dynamic_cast<SoftNoiseGate*> (p.get());
        expect (gate != nullptr);
        if (gate == nullptr) return;

        beginTest ("Noise reduction floor, above threshold, stereo opposite phase");
        AudioBuffer<float> block (2, 256);
        p->prepareProcessing (48000.0, block.getNumSamples());
        renderDC (*p, block, 0.0001f, -0.0001f, 400);
        expectWithinAbsoluteError (gate->getReductionDb(), 18.0f, 0.05f);
        expectWithinAbsoluteError (block.getSample (0,255) / 0.0001f, std::pow (10.0f,-18.0f/20.0f), 0.001f);
        expectWithinAbsoluteError (block.getSample (0,255), -block.getSample (1,255), 1.0e-7f);
        renderDC (*p, block, 0.03f, -0.03f, 25);
        expectWithinAbsoluteError (gate->getReductionDb(), 0.0f, 0.001f);
        expectWithinAbsoluteError (block.getSample (0,255), 0.03f, 0.00001f);
        expectWithinAbsoluteError (block.getSample (1,255), -0.03f, 0.00001f);

        beginTest ("Hold, smooth attenuation and range changes");
        // A constant low test signal is not music. It makes gain discontinuities
        // visible independently from waveform phase.
        renderDC (*p, block, 0.0003f, -0.0003f, 16);
        expectLessThan (gate->getReductionDb(), 0.1f);
        float last = 0.0003f;
        float maxJump = 0.0f;
        for (int b = 0; b < 400; ++b)
        {
            renderDC (*p, block, 0.0003f, -0.0003f, 1);
            for (int n = 0; n < block.getNumSamples(); ++n)
            {
                const float now = block.getSample (0,n);
                expect (now >= 0.0f && now <= 0.0003001f);
                maxJump = std::max (maxJump, std::abs (now - last));
                last = now;
            }
        }
        expectLessThan (maxJump, 0.000001f);
        expectGreaterThan (gate->getReductionDb(), 17.0f);
        setParam (*p, "range", 0.0f);
        renderDC (*p, block, 0.0003f, -0.0003f, 1);
        expectLessThan (std::abs (block.getSample (0,0) - last), 0.00001f);
        renderDC (*p, block, 0.0003f, -0.0003f, 30);
        expectWithinAbsoluteError (block.getSample (0,255), 0.0003f, 0.000001f);

        beginTest ("Modulation uses the existing chowdsp parameter path");
        setParam (*p, "range", 18.0f);
        auto* rangeParam = dynamic_cast<chowdsp::FloatParameter*> (p->getVTS().getParameter ("range"));
        expect (rangeParam != nullptr);
        if (rangeParam != nullptr)
        {
            rangeParam->applyMonophonicModulation (-1.0);
            renderDC (*p, block, 0.0003f, -0.0003f, 30);
            expectWithinAbsoluteError (gate->getReductionDb(), 0.0f, 0.001f);
            rangeParam->applyMonophonicModulation (0.0);
            renderDC (*p, block, 0.0003f, -0.0003f, 400);
            expectGreaterThan (gate->getReductionDb(), 17.0f);
        }

        beginTest ("Bypass exact and saved state roundtrip");
        setParam (*p, "range", 23.0f);
        setParam (*p, "thresh", -46.0f);
        setParam (*p, "ratio", 3.1f);
        setParam (*p, "on_off", 0.0f);
        renderDC (*p, block, 0.0025f, -0.0032f, 1);
        expectEquals (gate->getReductionDb(), 0.0f);
        expectEquals (block.getSample (0,255), 0.0025f);
        expectEquals (block.getSample (1,255), -0.0032f);
        auto saved = p->toXML();
        auto clone = store.createProcByName ("Soft Noise Gate");
        expect (clone != nullptr);
        if (clone == nullptr) return;
        clone->fromXML (saved.get(), chowdsp::Version { std::string_view { JucePlugin_VersionString } }, false);
        for (auto* param : p->getParameters())
        {
            auto* r = dynamic_cast<RangedAudioParameter*> (param);
            if (r == nullptr) continue;
            auto* cp = clone->getVTS().getParameter (r->paramID);
            expect (cp != nullptr);
            if (cp != nullptr) expectWithinAbsoluteError (cp->getValue(), r->getValue(), 0.00001f);
        }
        expect (clone->isBypassed());
    }
};
static SoftNoiseGateTest softNoiseGateTest;
} // namespace
