#include "UnitTests.h"
#include "live/LiveSceneBank.h"
#include "state/StateManager.h"
#include <cmath>

class SpilloverTest final : public juce::UnitTest
{
public:
    SpilloverTest():UnitTest("Spillover Test"){}
    void runTest()override
    {
        auto plain=juce::XmlDocument::parse(R"(<proc_chain><Input><Parameters><PARAM id="on_off" value="1"/></Parameters><port_0 connection_0="-1" connection_end_0="0"/></Input><Output><Parameters><PARAM id="on_off" value="1"/></Parameters></Output></proc_chain>)");
        auto delay=juce::XmlDocument::parse(R"(<proc_chain><Delay><Parameters><PARAM id="on_off" value="1"/><PARAM id="delay_type" value="0"/><PARAM id="ping_pong" value="0"/><PARAM id="tempo_sync" value="0"/><PARAM id="freq" value="8000"/><PARAM id="time_ms" value="180"/><PARAM id="feedback" value="0.65"/><PARAM id="mix" value="1"/></Parameters><port_0 connection_0="-1" connection_end_0="0"/></Delay><Input><Parameters><PARAM id="on_off" value="1"/></Parameters><port_0 connection_0="0" connection_end_0="0"/></Input><Output><Parameters><PARAM id="on_off" value="1"/></Parameters></Output></proc_chain>)");
        beginTest("Real Delay graph retains independent old repeats on new dry graph");
        expect(plain!=nullptr&&delay!=nullptr);if(!plain||!delay)return;
        StateManager::setCurrentPluginVersionInXML(plain.get());StateManager::setCurrentPluginVersionInXML(delay.get());
        LiveSceneBank::Presets states{};states[0]=delay.get();states[1]=plain.get();states[2]=plain.get();
        constexpr int block=128;constexpr double rate=48000;
        LiveSceneBank on,off;
        expect(on.prepare(states,rate,block,nullptr,true)&&off.prepare(states,rate,block));
        if(on.activeSlot()!=0||off.activeSlot()!=0)return;
        AudioBuffer<float> a(2,block),b(2,block);MidiBuffer midi;
        auto feed=[&](LiveSceneBank& bank,AudioBuffer<float>& s,float value,bool impulse=false)
        {
            s.clear();
            if(impulse)s.setSample(0,0,value),s.setSample(1,0,value);
            else for(int c=0;c<2;++c)for(int n=0;n<block;++n)s.setSample(c,n,value);
            bank.process(s,midi);
            double energy=0;
            for(int c=0;c<2;++c)for(int n=0;n<block;++n)
            {
                const float x=s.getSample(c,n);
                if((std::bit_cast<uint32_t>(x)&0x7f800000u)==0x7f800000u)return -1.;
                energy+=double(x)*double(x);
            }
            return energy;
        };
        // Warm delay parameter smoothers with silence before the non-musical impulse.
        for(int i=0;i<200;++i){feed(on,a,0);feed(off,b,0);}
        feed(on,a,.2f,true);feed(off,b,.2f,true);
        expect(on.request(1)&&off.request(1));
        double preserved=0,normal=0;
        for(int i=0;i<240;++i)
        {
            const auto e=feed(on,a,0),f=feed(off,b,0);expect(e>=0&&f>=0);
            if(i>30){preserved+=e;normal+=f;}
        }
        expectEquals(on.activeSlot(),1);expectEquals(off.activeSlot(),1);
        expect(preserved>1e-8,"Old delay repeats should be audible beyond the crossfade");
        expect(normal<1e-12,"No repeats in conventional switch after crossfade");
        beginTest("Third scene request fades previous tail; retired slot cannot revive old data");
        expect(on.request(2));
        for(int i=0;i<40;++i)feed(on,a,0);
        expectEquals(on.activeSlot(),2);
        expect(on.controlGraph(0)==nullptr);
        expect(on.request(0));
        for(int i=0;i<30;++i)feed(on,a,0);
        expectEquals(on.activeSlot(),2);expect(on.spilloverPending());
        on.serviceRetired(2); // reconstruct old Delay graph on message thread
        expect(on.controlGraph(0)!=nullptr);
        for(int i=0;i<40;++i)feed(on,a,0);
        expectEquals(on.activeSlot(),0);
        double after=0;
        for(int i=0;i<300;++i){const auto e=feed(on,a,0);expect(e>=0);after+=e;}
        expect(after<1e-12,"No resurrected repeats from retired first graph");
    }
};
static SpilloverTest spilloverTest;
