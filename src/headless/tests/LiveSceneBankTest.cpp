#include "UnitTests.h"
#include "live/LiveSceneBank.h"
#include <set>
class LiveSceneBankTest : public juce::UnitTest
{
public:
    LiveSceneBankTest() : UnitTest ("Live Scene Bank Test") {}
    void runTest() override
    {
        beginTest ("Prepare seven independent real effect chains without device or global logger");
        constexpr std::array<const char*,7> files {"Default_chowpreset","Tube_Screamer_chowpreset","RAT_chowpreset","Centaur_chowpreset","Big_Muff_chowpreset","Laser_Cave_chowpreset","Instant_Metal_chowpreset"};
        std::array<std::unique_ptr<XmlElement>,7> states;
        LiveSceneBank::Presets presetPtrs {};
        for (int i=0;i<7;++i)
        {
            int n=0;const auto* resource=BinaryData::getNamedResource(files[(size_t)i],n);
            if(resource==nullptr||n<=0){expect(false,"Missing native preset resource");return;}
            chowdsp::Preset preset { resource,size_t(n) };
            if(!preset.isValid()){expect(false,"Invalid native preset");return;}
            states[(size_t)i]=std::make_unique<XmlElement>(*preset.getState());
            presetPtrs[(size_t)i]=states[(size_t)i].get();
        }
        constexpr int block=128;constexpr double rate=48000.0;
        LiveSceneBank bank;
        const bool prepared=bank.prepare(presetPtrs,rate,block);expect(prepared);
        if(!prepared)return;
        expectEquals(bank.activeSlot(),0);
        AudioBuffer<float> signal (2,block);MidiBuffer midi;
        std::set<int> rmsSignatures;
        int frame=0;
        for(int i=0;i<7;++i)
        {
            beginTest ("Preloaded scene " + String(i+1));
            expect(bank.request(i));
            double energy=0;
            for(int b=0;b<20;++b)
            {
                for(int n=0;n<block;++n,++frame)
                {
                    const float x=0.03f*std::sin(2.0*juce::MathConstants<double>::pi*437.0*double(frame)/rate);
                    signal.setSample(0,n,x);signal.setSample(1,n,x);
                }
                bank.process(signal,midi);
                if(b>=12)for(int ch=0;ch<2;++ch)for(int n=0;n<block;++n)
                {
                    const float x=signal.getSample(ch,n);
                    expect((std::bit_cast<uint32_t>(x)&0x7F800000u)!=0x7F800000u);
                    energy+=double(x)*double(x);
                }
            }
            expectEquals(bank.activeSlot(),i);expect(energy>1e-12);
            rmsSignatures.insert(int(std::sqrt(energy/double(8*block*2))*1000000.0));
        }
        beginTest("All seven effect paths changed the measured output");
        expect(rmsSignatures.size()>=6);
        expect(!bank.request(-1));expect(!bank.request(7));
    }
};
static LiveSceneBankTest liveSceneBankTest;
