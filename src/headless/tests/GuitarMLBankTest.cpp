// Every embedded Proteus model must load its own weights and process artificial signals.
#include "UnitTests.h"
#include "processors/drive/GuitarMLAmp.h"
#include "processors/drive/ToneLabGuitarMLBank.h"
#include <bit>
#include <cstdint>

class GuitarMLBankTest : public juce::UnitTest
{
public:
    GuitarMLBankTest() : UnitTest ("GuitarML Bank Test") {}
    void runTest() override
    {
        beginTest ("163 model choices including the original three");
        expectEquals ((int) std::size (ToneLabGuitarMLBank::models) + 3, 163);
        beginTest("Same model state must render identically regardless of previous model selection");
        {
            auto render=[&](GuitarMLAmp& amp)
            {
                amp.prepare(44100.,128);
                std::vector<float> values;juce::AudioBuffer<float> b(2,128);
                for(int k=0;k<24;++k)
                {
                    for(int i=0;i<128;++i){auto x=.035f*std::sin(juce::MathConstants<float>::twoPi*443.17f*float(k*128+i)/44100.f);b.setSample(0,i,x);b.setSample(1,i,x);}
                    amp.processAudio(b);values.insert(values.end(),b.getReadPointer(0),b.getReadPointer(0)+128);
                }
                return values;
            };
            auto compare=[&](const auto& a,const auto& b)
            {
                expectEquals(int(a.size()),int(b.size()));float mx=0.f,peak=0.f;
                for(size_t i=0;i<a.size();++i){mx=std::max(mx,std::abs(a[i]-b[i]));peak=std::max(peak,std::abs(a[i]));}
                expect(peak>1.e-6f);expect(mx<1.e-6f,"Model restoration must not inherit volume compensation");
                juce::Logger::writeToLog(juce::String("Model history max residual: ")+juce::String(mx,8));
            };
            GuitarMLAmp bank;bank.loadModel(3);auto bankState=bank.toXML();
            GuitarMLAmp afterMesa;afterMesa.loadModel(2);afterMesa.fromXML(bankState.get(),chowdsp::Version{std::string_view{"1.3.1"}},false);
            expectEquals(bank.getCurrentModelName(),afterMesa.getCurrentModelName());compare(render(bank),render(afterMesa));
            GuitarMLAmp mesa;mesa.loadModel(2);auto mesaState=mesa.toXML();
            GuitarMLAmp restoredMesa;restoredMesa.fromXML(mesaState.get(),chowdsp::Version{std::string_view{"1.3.1"}},false);
            expectEquals(mesa.getCurrentModelName(),restoredMesa.getCurrentModelName());compare(render(mesa),render(restoredMesa));
        }
        GuitarMLAmp processor;
        constexpr int blockSize = 128;
        constexpr double rate = 44100.0;
        juce::AudioBuffer<float> audio (2, blockSize);
        int index = 3;
        for (const auto& entry : ToneLabGuitarMLBank::models)
        {
            const auto expectedName = juce::String::fromUTF8 (entry.label);
            beginTest ("GuitarML " + juce::String (entry.id));
            processor.loadModel (index++);
            expectEquals (processor.getCurrentModelName(), expectedName, "Silent fallback to another model is not accepted");
            processor.prepare (rate, blockSize);
            double sum = 0.0;
            float peak = 0.0f;
            bool finite = true;
            for (int block = 0; block < 12; ++block)
            {
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < blockSize; ++i)
                    {
                        const auto t = double (block * blockSize + i) / rate;
                        audio.setSample (ch, i, float (0.035 * std::sin (2.0 * juce::MathConstants<double>::pi * 437.0 * t)
                                                  + 0.012 * std::sin (2.0 * juce::MathConstants<double>::pi * 991.0 * t)));
                    }
                processor.processAudio (audio);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < blockSize; ++i)
                    {
                        const float x = audio.getSample (ch, i);
                        if ((std::bit_cast<uint32_t> (x) & 0x7F800000u) == 0x7F800000u) { finite = false; continue; }
                        sum += double (x) * double (x);
                        peak = juce::jmax (peak, std::abs (x));
                    }
            }
            expect (finite, "Non-finite output");
            expect (sum > 1.0e-10, "Unexpected silent output");
            expect (peak < 1.0f, "Nominal low-input signal clips: " + juce::String (peak));
        }
    }
};
static GuitarMLBankTest guitarMLBankTest;
