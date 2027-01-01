#include "UnitTests.h"
#include "BYOD.h"
#include "gui/LiveScenePanel.h"
#include "gui/LiveQuickControlPanel.h"
#include "gui/utils/LookAndFeels.h"
#include "live/SceneSlotStore.h"
#include "processors/chain/ProcessorChainStateHelper.h"
#include <bit>

class LivePerformanceTest final : public juce::UnitTest
{
public:
    LivePerformanceTest():UnitTest("Live Performance Test"){}
    void runTest() override
    {
        beginTest("Actual standalone processor uses prepared bank only after explicit arming");
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
        BYOD plugin;
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
        constexpr int block=128;constexpr double rate=48000;
        plugin.prepareToPlay(rate,block);
        auto original=plugin.getProcChain().getStateHelper().saveProcChain(true);
        ToneLabScenes::GlobalValues g{};expect(ToneLabScenes::captureGlobals(plugin.getVTS(),g));
        const char* names[2]={"Default_chowpreset","Tube_Screamer_chowpreset"};
        std::array<std::unique_ptr<juce::XmlElement>,2> chain;
        std::array<const juce::XmlElement*,7> states{};std::array<ToneLabScenes::GlobalValues,7> globals{};
        for(int i=0;i<2;++i)
        {
            int n=0;const auto* data=BinaryData::getNamedResource(names[i],n);if(!data||n<=0){expect(false,"Missing preset");return;}
            chowdsp::Preset preset(data,size_t(n));if(!preset.isValid()){expect(false,"Invalid preset");return;}
            chain[size_t(i)]=std::make_unique<juce::XmlElement>(*preset.getState());states[size_t(i*3)]=chain[size_t(i)].get();globals[size_t(i*3)]=g;
        }
        expect(plugin.beginLivePerformance(states,globals));if(!plugin.isLivePerformance())return;
        expect(!plugin.requestLiveSlot(1));
        juce::AudioBuffer<float> signal(2,block);juce::MidiBuffer midi;int phase=0;
        auto run=[&](int blocks)
        {
            double energy=0;bool good=true;
            for(int b=0;b<blocks;++b)
            {
                for(int n=0;n<block;++n,++phase){auto x=.03f*float(std::sin(2.0*juce::MathConstants<double>::pi*437.0*phase/rate));signal.setSample(0,n,x);signal.setSample(1,n,x);}
                plugin.processBlock(signal,midi);
                if(b>=blocks/2)for(int c=0;c<2;++c)for(int n=0;n<block;++n){auto x=signal.getSample(c,n);good=good&&((std::bit_cast<uint32_t>(x)&0x7f800000u)!=0x7f800000u)&&std::abs(x)<=.892f;energy+=double(x)*x;}
            }
            expect(good);return energy;
        };
        plugin.setPeakMetersVisible(true);
        expectEquals(run(12),0.0);
        expect(plugin.readPeakMeter(true)>0.02f);
        expectEquals(plugin.readPeakMeter(false),0.0f);
        plugin.setMonitorArmed(true);
        const auto first=run(40);expect(first>1e-12);
        expect(plugin.readPeakMeter(true)>0.02f);expect(plugin.readPeakMeter(false)>0.f);
        plugin.setPeakMetersVisible(false);
        expectEquals(plugin.readPeakMeter(true),0.f);expectEquals(plugin.readPeakMeter(false),0.f);
        expect(!plugin.endLivePerformance());expect(plugin.requestLiveSlot(3));
        const auto second=run(40);expect(second>1e-12);expectEquals(plugin.getLiveSlot(),3);
        expect(std::abs(first-second)>1e-9);
        beginTest("Live quick controls address only the actual prepared graph and reject stale requests");
        const auto controls=plugin.getLiveControlSnapshot();
        expectEquals(controls.slot,3);expect(!controls.pedals.empty());
        if(!controls.pedals.empty())
        {
            const auto& pedal=controls.pedals.front();
            beginTest("Native performance knobs remain visible and edit the real active processor");
            LiveQuickControlPanel quick(plugin);quick.setSize(1050,540);quick.setPerformanceVisible(true);
            expect(quick.isVisible());
            auto findRec=[&](auto&& self,juce::Component& current,const juce::String& id)->juce::Component*
            {
                if(current.getComponentID()==id)return &current;
                for(auto* child:current.getChildren())if(auto* match=self(self,*child,id))return match;
                return nullptr;
            };
            auto* card=findRec(findRec,quick,"live-quick-pedal-"+juce::String(pedal.index));
            expect(card!=nullptr);if(card!=nullptr)expect(card->getWidth()>200);
            auto normal=std::find_if(pedal.parameters.begin(),pedal.parameters.end(),[](const auto& p){return !p.power;});
            if(normal!=pedal.parameters.end()&&card!=nullptr)
            {
                auto* knob=dynamic_cast<juce::Slider*>(findRec(findRec,*card,normal->id));
                expect(knob!=nullptr);
                if(knob!=nullptr)
                {
                    const auto formatted=knob->getTextFromValue(normal->physical);
                    expect(formatted.isNotEmpty());
                    expectWithinAbsoluteError(float(knob->getValueFromText(formatted)),normal->physical,juce::jmax(0.05f,std::abs(normal->physical)*0.02f));
                    const auto value=normal->physical < (normal->minimum+normal->maximum)*0.5f?normal->maximum:normal->minimum;
                    knob->setValue(value,juce::sendNotificationSync);
                    const auto adjusted=plugin.getLiveControlSnapshot();
                    const auto& actual=adjusted.pedals.front().parameters;
                    auto found=std::find_if(actual.begin(),actual.end(),[&](const auto& p){return p.id==normal->id;});
                    expect(found!=actual.end());if(found!=actual.end())expectWithinAbsoluteError(found->physical,value,0.05f);
                }
            }
            quick.setPerformanceVisible(false);expect(!quick.isVisible());
            auto power=std::find_if(pedal.parameters.begin(),pedal.parameters.end(),[](const auto& p){return p.power;});
            expect(power!=pedal.parameters.end());
            if(power!=pedal.parameters.end())
            {
                const float next=power->normalised>0.5f?0.0f:1.0f;
                expect(!plugin.setLiveControlValue(controls.generation,0,pedal.index,pedal.name,power->id,next));
                expect(!plugin.setLiveControlValue(controls.generation+1,3,pedal.index,pedal.name,power->id,next));
                expect(!plugin.setLiveControlValue(controls.generation,3,pedal.index,"wrong processor",power->id,next));
                expect(!plugin.setLiveControlValue(controls.generation,3,pedal.index,pedal.name,power->id,2.0f));
                expect(plugin.setLiveControlValue(controls.generation,3,pedal.index,pedal.name,power->id,next));
                const auto changed=plugin.getLiveControlSnapshot();
                const auto& actual=changed.pedals.front().parameters;
                auto found=std::find_if(actual.begin(),actual.end(),[&](const auto& p){return p.id==power->id;});
                expect(found!=actual.end());if(found!=actual.end())expectEquals(found->normalised,next);
                std::unique_ptr<juce::XmlElement> saved;
                ToneLabScenes::GlobalValues savedGlobals{};
                expect(!plugin.captureLiveSlotState(controls.generation,3,saved,savedGlobals));
                expect(plugin.requestLiveSlot(0));run(40);expectEquals(plugin.getLiveSlot(),0);
                expect(!plugin.setLiveControlValue(controls.generation,3,pedal.index,pedal.name,power->id,next));
                expect(plugin.requestLiveSlot(3));run(40);expectEquals(plugin.getLiveSlot(),3);
                plugin.setMonitorArmed(false);
                expect(plugin.captureLiveSlotState(controls.generation,3,saved,savedGlobals));
                expect(saved!=nullptr);
                if(saved!=nullptr) expect(!saved->isEquivalentTo(states[3],true));
            }
        }
        plugin.setMonitorArmed(false);expect(plugin.endLivePerformance());expect(!plugin.isLivePerformance());
        auto after=plugin.getProcChain().getStateHelper().saveProcChain(true);expect(after->isEquivalentTo(original.get(),true));
        beginTest("Device reprepare disarms output and invalidates live bank");
        expect(plugin.beginLivePerformance(states,globals));plugin.prepareToPlay(44100,512);expect(!plugin.isLivePerformance());expect(!plugin.isMonitorArmed());
        beginTest("Live panel guides empty banks, puts footswitches below controls, and routes the actual keyboard handler");
        auto file=juce::File::createTempFile(".xml");juce::TemporaryFile cleanup(file);
        file.deleteFile(); // test-owned scratch path, starts without a bank
        {
            LiveScenePanel empty(plugin,file);empty.setSize(800,146);
            auto* hint=dynamic_cast<juce::Label*>(empty.findChildWithID("live-hint"));
            auto* slot=empty.findChildWithID("live-slot-1");
            auto* mode=empty.findChildWithID("live-mode");
            auto* actions=dynamic_cast<juce::TextButton*>(empty.findChildWithID("live-key-assign"));
            expect(hint!=nullptr&&slot!=nullptr&&mode!=nullptr&&actions!=nullptr);
            if(hint&&slot&&mode&&actions)
            {
                expect(hint->getText().contains(juce::String::fromUTF8("2枠以上")));
                expect(slot->getY()>mode->getBottom());expectEquals(slot->getBottom(),141);
                expect(actions->getButtonText().contains(juce::String::fromUTF8("キー割当")));
                expect(!empty.handleKey(juce::KeyPress(' ')));
            }
        }
        ToneLabScenes::SlotStore panelStore;
        expect(panelStore.storeSlot(0,"Clean",std::make_unique<juce::XmlElement>(*states[0]),g,file));
        expect(panelStore.storeSlot(3,"Drive",std::make_unique<juce::XmlElement>(*states[3]),g,file));
        LiveScenePanel panel(plugin,file);panel.setSize(800,146);
        auto* mode=dynamic_cast<juce::TextButton*>(panel.findChildWithID("live-mode"));
        expect(mode!=nullptr);if(mode==nullptr)return;
        mode->onClick();expect(plugin.isLivePerformance());
        plugin.setMonitorArmed(true);run(30);expectEquals(plugin.getLiveSlot(),0);
        expect(panel.handleKey(juce::KeyPress(' ')));run(30);expectEquals(plugin.getLiveSlot(),3);
        expect(panel.handleKey(juce::KeyPress(' ',juce::ModifierKeys::shiftModifier,0)));run(30);expectEquals(plugin.getLiveSlot(),0);
        expect(panel.handleKey(juce::KeyPress('4')));run(30);expectEquals(plugin.getLiveSlot(),3);
        expect(panel.handleKey(juce::KeyPress('2')));run(30);expectEquals(plugin.getLiveSlot(),3);
        plugin.setMonitorArmed(false);mode->onClick();expect(!plugin.isLivePerformance());
        beginTest("Nine clickable footswitches, visible keys and focus-scoped transactional assignment");
        auto getButton=[&](const juce::String& id){return dynamic_cast<juce::TextButton*>(panel.findChildWithID(id));};
        auto* prev=getButton("live-previous");auto* next=getButton("live-next");
        auto* assign=getButton("live-key-assign");auto* one=getButton("live-slot-1");auto* four=getButton("live-slot-4");
        expect(prev&&next&&assign&&one&&four);
        if(prev&&next&&assign&&one&&four)
        {
            expect(prev->getButtonText().contains("Shift+Space"));expect(next->getButtonText().contains("Space"));
            expect(one->getButtonText().contains(juce::String::fromUTF8("キー：1")));
            for(int width:{500,800,1000,1280,1440})
            {
                panel.setSize(width,166);
                std::vector<juce::Component*> all{prev};
                for(int i=1;i<=7;++i)all.push_back(panel.findChildWithID("live-slot-"+juce::String(i)));
                all.push_back(next);
                int right=-1;
                for(auto* c:all)
                {
                    expect(c!=nullptr);
                    if(c){expect(c->getWidth()>=40&&c->getHeight()>=48);expect(panel.getLocalBounds().contains(c->getBounds()));
                        expect(c->getX()>right);right=c->getRight();}
                }
            }
            auto before=juce::XmlDocument::parse(file);
            expect(before!=nullptr);
            assign->onClick();next->onClick();
            expect(panel.handleKey(juce::KeyPress('1'))); // duplicate refused
            auto check=juce::XmlDocument::parse(file);
            expect(before&&check&&check->isEquivalentTo(before.get(),true));
            expect(panel.handleKey(juce::KeyPress(juce::KeyPress::rightKey)));
            expect(next->getButtonText().contains(juce::String::fromUTF8("→")));
            prev->onClick();expect(panel.handleKey(juce::KeyPress(juce::KeyPress::leftKey)));
            expect(prev->getButtonText().contains(juce::String::fromUTF8("←")));
            one->onClick();expect(panel.handleKey(juce::KeyPress('Q',juce::ModifierKeys::ctrlModifier,0)));
            expect(one->getButtonText().contains("Ctrl+Q"));
            auto* clear=getButton("live-key-clear");expect(clear!=nullptr);
            if(clear)
            {
                four->onClick();expect(clear->isVisible()&&clear->isEnabled());clear->onClick();
                expect(four->getButtonText().contains(juce::String::fromUTF8("未設定")));
                four->onClick();expect(panel.handleKey(juce::KeyPress('4')));
            }
            four->onClick();
            auto saved=juce::XmlDocument::parse(file);
            expect(panel.handleKey(juce::KeyPress(juce::KeyPress::escapeKey)));
            auto cancelled=juce::XmlDocument::parse(file);
            expect(saved&&cancelled&&saved->isEquivalentTo(cancelled.get(),true));
            ToneLabScenes::SlotStore reloaded;expect(reloaded.load(file));
            expect(reloaded.keys().getBinding(SceneKeyMap::Next)==SceneKeyMap::Key{juce::KeyPress::rightKey,0});
            expect(reloaded.keys().getBinding(SceneKeyMap::Previous)==SceneKeyMap::Key{juce::KeyPress::leftKey,0});
            expect(reloaded.keys().getBinding(SceneKeyMap::Set1)==SceneKeyMap::Key{'Q',SceneKeyMap::Control});
            expect(reloaded.readyMask()==((1u<<0)|(1u<<3)));
            expect(reloaded.slot(0).state&&reloaded.slot(0).state->isEquivalentTo(states[0],true));
            expect(reloaded.slot(3).state&&reloaded.slot(3).state->isEquivalentTo(states[3],true));
            one->onClick();next->onClick(); // edit target only, no graph load
            auto* save=getButton("live-save");
            expect(save&&save->getButtonText().contains(juce::String::fromUTF8("枠02")));
            prev->onClick();mode->onClick();expect(plugin.isLivePerformance());
            expect(!assign->isVisible());plugin.setMonitorArmed(true);run(30);
            expectEquals(plugin.getLiveSlot(),0);
            next->onClick();run(30);expectEquals(plugin.getLiveSlot(),3);
            next->onClick();run(30);expectEquals(plugin.getLiveSlot(),0);
            prev->onClick();run(30);expectEquals(plugin.getLiveSlot(),3);
            expect(panel.handleKey(juce::KeyPress(juce::KeyPress::rightKey)));run(30);expectEquals(plugin.getLiveSlot(),0);
            expect(panel.handleKey(juce::KeyPress(juce::KeyPress::leftKey)));run(30);expectEquals(plugin.getLiveSlot(),3);
            expect(panel.handleKey(juce::KeyPress('Q',juce::ModifierKeys::ctrlModifier,0)));run(30);expectEquals(plugin.getLiveSlot(),0);
            plugin.setMonitorArmed(false);mode->onClick();expect(!plugin.isLivePerformance());
        }
        file.deleteFile(); // test-owned scratch path

    }
};
static LivePerformanceTest livePerformanceTest;
