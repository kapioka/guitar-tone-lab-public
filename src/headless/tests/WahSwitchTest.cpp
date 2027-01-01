#include "UnitTests.h"
#include "processors/other/cry_baby/CryBaby.h"
#include <bit>
#include <cstdint>

// Directly exercise the same analogue-circuit DSP and parameter used by the live UI.
class WahSwitchTest final : public juce::UnitTest
{
    struct ConnectedWah final : CryBaby
    {
        void connectAudio() { inputsConnected.add (AudioInput); }
    };
public:
    WahSwitchTest() : UnitTest ("Wah Switch Test") {}
    void runTest() override
    {
        for (double rate : { 44100.0, 96000.0 })
        for (int block : { 128, 512 })
        {
            beginTest ("Toggle auto/manual repeatedly at " + String (rate) + " Hz, " + String (block));
            ConnectedWah wah;
            wah.prepare (rate, block);
            wah.connectAudio();
            auto* direct = wah.getVTS().getParameter ("direct_control");
            auto* depth = wah.getVTS().getParameter ("depth");
            AudioBuffer<float> input (2, block), scratch (2, block);
            int frame = 0;
            for (int mode = 0; mode < 6; ++mode)
            {
                direct->setValueNotifyingHost (float (mode % 2));
                depth->setValueNotifyingHost (mode % 2 == 0 ? 0.83f : 0.35f);
                double energy = 0; bool finite = true;
                // Let the envelope and ten-millisecond control smoother settle.
                for (int b = 0; b < 20; ++b)
                {
                    const float amplitude = b < 8 ? 0.02f : 0.10f;
                    for (int n = 0; n < block; ++n, ++frame)
                    {
                        auto x = amplitude * float (std::sin (2.0 * MathConstants<double>::pi * 437.0 * frame / rate));
                        input.setSample (0,n,x);input.setSample (1,n,x);
                    }
                    scratch.makeCopyOf (input, true);
                    wah.getInputBufferView (CryBaby::AudioInput) = chowdsp::BufferView<float> { input };
                    wah.processAudio (scratch);
                    auto output = wah.getOutputBuffer (CryBaby::AudioOutput);
                    for (int c=0;c<output.getNumChannels();++c)
                    for (int n=0;n<output.getNumSamples();++n)
                    {
                        auto x=output.getReadPointer(c)[n];
                        auto good=(std::bit_cast<uint32_t>(x)&0x7f800000u)!=0x7f800000u;
                        finite=finite&&good;
                        if (b>=12 && good) energy+=double(x)*double(x);
                    }
                }
                expect (finite, "Wah output must remain finite across every mode change");
                expect (energy>1.0e-12, "Wah must not become silent after switching direct control");
            }
        }
    }
};
static WahSwitchTest wahSwitchTest;
