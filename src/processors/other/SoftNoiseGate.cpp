#include "SoftNoiseGate.h"
#include "../ParameterHelpers.h"
#include "gui/ToneLabUiSupport.h"

namespace
{
class SoftGateMeter final : public Component, private Timer
{
public:
    explicit SoftGateMeter (std::shared_ptr<std::atomic<float>> state) : reduction (std::move (state))
    {
        setComponentID ("soft-noise-gate-reduction");
        setInterceptsMouseClicks (false, false);
        startTimerHz (15);
    }
    ~SoftGateMeter() override { stopTimer(); }
    void paint (Graphics& g) override
    {
        auto bounds = getLocalBounds().reduced (3);
        if (bounds.isEmpty()) return;
        const auto level = current;
        g.setColour (Colour (0xfff9eedc));
        g.setFont (ToneLabUi::font (juce::jlimit (8.0f, 14.0f, bounds.getHeight() * 0.2f)));
        g.drawFittedText (String::fromUTF8 ("減衰メーター"), bounds.removeFromTop (juce::jmax (9, bounds.getHeight()/3)),
                          Justification::centred, 1);
        g.drawFittedText (String (level, 1) + " dB", bounds.removeFromBottom (juce::jmax (9, bounds.getHeight()/2)),
                          Justification::centred, 1);
        if (bounds.isEmpty()) return;
        g.setColour (Colour (0xff202520));
        g.fillRoundedRectangle (bounds.toFloat(), 3.0f);
        g.setColour (Colour (0xffe6ad63));
        g.fillRoundedRectangle (bounds.toFloat().withWidth (bounds.getWidth() * juce::jlimit (0.0f, 1.0f, level / 60.0f)), 3.0f);
    }
private:
    void timerCallback() override
    {
        if (! isShowing()) return;
        const auto v = reduction->load (std::memory_order_relaxed);
        if (std::abs (v - current) >= 0.1f || (v == 0.0f && current != 0.0f))
        {
            current = v;
            repaint();
        }
    }
    std::shared_ptr<std::atomic<float>> reduction;
    float current = 0.0f;
};
} // namespace

SoftNoiseGate::SoftNoiseGate (UndoManager* um)
    : BaseProcessor ("Soft Noise Gate", createParameterLayout(), um)
{
    ParameterHelpers::loadParameterPointer (threshold, vts, "thresh");
    ParameterHelpers::loadParameterPointer (range, vts, "range");
    ParameterHelpers::loadParameterPointer (release, vts, "release");
    ParameterHelpers::loadParameterPointer (ratio, vts, "ratio");
    ParameterHelpers::loadParameterPointer (attack, vts, "attack");
    ParameterHelpers::loadParameterPointer (hold, vts, "hold");
    ParameterHelpers::loadParameterPointer (knee, vts, "knee");
    uiOptions.backgroundColour = Colour (0xff365849);
    uiOptions.powerColour = ToneLabUi::powerOn();
    // Three normal controls + measured meter on the front;
    // the existing r29 selected-effect inspector exposes all seven numeric parameters.
    uiOptions.paramIDsToSkip = { "ratio", "attack", "hold", "knee" };
    uiOptions.info.description = String::fromUTF8 ("弱い音を段階的に減衰させるソフトノイズゲート。無音時のノイズを目安にしきい値と減衰量を調整します。余韻のノイズと演奏が重なる場合は完全分離できません。");
    uiOptions.info.authors = StringArray { "Guitar Tone Lab" };
}

ParamLayout SoftNoiseGate::createParameterLayout()
{
    using namespace ParameterHelpers;
    auto params = createBaseParams();
    createGainDBParameter (params, "thresh", "Threshold", -90.0f, -12.0f, -52.0f);
    createGainDBParameter (params, "range", "Reduction Range", 0.0f, 60.0f, 18.0f);
    createTimeMsParameter (params, "release", "Release", createNormalisableRange (20.0f, 1200.0f, 240.0f), 240.0f);
    createRatioParameter (params, "ratio", "Expansion Ratio", createNormalisableRange (1.0f, 8.0f, 2.5f), 2.5f);
    createTimeMsParameter (params, "attack", "Attack", createNormalisableRange (0.2f, 30.0f, 2.0f), 2.0f);
    createTimeMsParameter (params, "hold", "Hold", createNormalisableRange (0.0f, 300.0f, 70.0f), 70.0f);
    createGainDBParameter (params, "knee", "Soft Knee", 0.0f, 18.0f, 8.0f);
    return { params.begin(), params.end() };
}

void SoftNoiseGate::prepare (double sampleRate, int)
{
    core.prepare (sampleRate);
    meterState->store (0.0f, std::memory_order_relaxed);
}

void SoftNoiseGate::processAudio (AudioBuffer<float>& buffer)
{
    ToneLabSoftGate::Settings s;
    s.thresholdDb = float (*threshold);
    s.rangeDb = float (*range);
    s.releaseMs = float (*release);
    s.ratio = float (*ratio);
    s.attackMs = float (*attack);
    s.holdMs = float (*hold);
    s.kneeDb = float (*knee);
    core.setSettings (s);
    core.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
    meterState->store (core.getReductionDb(), std::memory_order_relaxed);
}

void SoftNoiseGate::processAudioBypassed (AudioBuffer<float>&)
{
    // Leave input verbatim, as the other one-input BYOD modules do.
    // The active-state envelope is preserved; no material is generated.
    meterState->store (0.0f, std::memory_order_relaxed);
}

bool SoftNoiseGate::getCustomComponents (OwnedArray<Component>& comps, chowdsp::HostContextProvider&)
{
    comps.add (std::make_unique<SoftGateMeter> (meterState));
    return false;
}
