#include "UnitTests.h"
#include "live/EffectPresetStore.h"
#include "processors/drive/GuitarMLAmp.h"
#include "processors/tone/amp_irs/AmpIRs.h"

class EffectPresetTest final:public juce::UnitTest
{
public:
    EffectPresetTest():UnitTest("Effect Preset Test"){}
    void runTest() override
    {
        beginTest("Names are scoped by processor type, overwrite explicit, persisted settings survive restart");
        const auto file=juce::File::createTempFile(".xml");
        ToneLabEffects::Store store;
        BYOD plugin;auto& chain=plugin.getProcChain();auto& provider=chain.getProcStore();auto& io=chain.getInputProcessor();
        auto gain=provider.createProcByName("Clean Gain");
        if(!gain){expect(false);return;}
        gain->getVTS().getParameter("gain")->setValueNotifyingHost(.75f);
        gain->getVTS().getParameter("invert")->setValueNotifyingHost(1.0f);
        gain->setPosition({99,101},{0,0,600,400});
        expect(store.saveEffect(*gain,"Bright",file));expect(!store.saveEffect(*gain,"bright",file));
        auto ts=provider.createProcByName("Tube Screamer");expect(ts!=nullptr);
        if(ts)expect(store.saveEffect(*ts,"Bright",file));
        ToneLabEffects::Store reloaded;expect(reloaded.load(file));expectEquals((int)reloaded.entries().size(),2);
        auto* entry=reloaded.find("Clean Gain","Bright");expect(entry!=nullptr);if(entry==nullptr)return;
        expect(!entry->state->hasAttribute("x_pos"));expect(!entry->state->hasAttribute(chowdsp::toString(ParamForwardManager::processorSlotIndexTag)));
        beginTest("Same effect restore preserves cables, position and current power; undo restores old effect");
        auto target=provider.createProcByName("Clean Gain");target->getVTS().getParameter("gain")->setValueNotifyingHost(.2f);
        target->getVTS().getParameter("on_off")->setValueNotifyingHost(0.f);
        auto existing=io.getOutputConnection(0,0);chain.getActionHelper().replaceConnectionWithProcessor(std::move(target),existing);
        auto* before=chain.getProcessors().getLast();const juce::Rectangle<int> bounds{0,0,600,400};before->setPosition({130,90},bounds);const auto position=before->getPosition(bounds);
        expect(ToneLabEffects::Store::applyToChain(chain,*before,*entry));
        auto* after=chain.getProcessors().getLast();if(after==nullptr)return;expect(after!=before);
        expectWithinAbsoluteError(after->getVTS().getParameter("gain")->getValue(),.75f,1.e-5f);
        expectEquals(after->getVTS().getParameter("invert")->getValue(),1.f);expect(after->isBypassed());
        expect(after->getPosition(bounds)==position);expect(io.getOutputConnection(0,0).endProc==after);expect(after->getOutputConnection(0,0).endProc==&chain.getOutputProcessor());
        expect(plugin.getUndoManager().undo());auto* undone=chain.getProcessors().getLast();expect(undone==before);
        expectWithinAbsoluteError(undone->getVTS().getParameter("gain")->getValue(),.2f,1.e-5f);
        beginTest("Reject cross-type and corrupt values without touching target");
        auto* wrong=reloaded.find("Tube Screamer","Bright");if(wrong)expect(!ToneLabEffects::Store::applyToChain(chain,*undone,*wrong));
        ToneLabEffects::Store::Entry invalid{entry->type,entry->name,entry->version,std::make_unique<juce::XmlElement>(*entry->state)};
        ToneLabEffects::findParam(*invalid.state,"gain")->setAttribute("value","nan");
        expect(!ToneLabEffects::Store::applyToChain(chain,*undone,invalid));expect(chain.getProcessors().getLast()==undone);
        beginTest("Actual neural model and embedded IR survive saved settings roundtrip");
        auto roundtrip=[&](BaseProcessor::Ptr source,const juce::String& name)
        {
            const auto type=source->getName();expect(store.saveEffect(*source,name,file));ToneLabEffects::Store saved;expect(saved.load(file));
            const auto* e=saved.find(type,name);if(e==nullptr){expect(false,"Missing saved effect");return;}
            auto clone=provider.createProcByName(type);expect(clone!=nullptr);if(!clone)return;
            expect(ToneLabEffects::validateSettings(*clone,*e->state));
            juce::XmlElement desired(*e->state);clone->fromXML(&desired,chowdsp::Version{e->version},false);
            auto restored=clone->toXML();expect(restored!=nullptr&&ToneLabEffects::sameSettings(desired,*restored),"Settings and embedded data must survive roundtrip");
        };
        auto ml=provider.createProcByName("GuitarML");if(auto* model=dynamic_cast<GuitarMLAmp*>(ml.get())){model->loadModel(5);roundtrip(std::move(ml),"Model 5");}else expect(false);
        auto ir=provider.createProcByName("Amp IRs");if(auto* amp=dynamic_cast<AmpIRs*>(ir.get()))
        {
            auto irFile=juce::File{BYOD_ROOT_DIR}.getChildFile("src/headless/tests/test_ir.wav");amp->loadIRFromStream(irFile.createInputStream(),"Test IR",irFile);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(50);roundtrip(std::move(ir),"Embedded IR");
            ToneLabEffects::Store check;expect(check.load(file));if(auto* e=check.find("Amp IRs","Embedded IR")){expect(e->state->hasAttribute("ir_custom_data"));expect(!e->state->hasAttribute("ir_custom_file"));}
        }else expect(false);
        beginTest("Failed writes and corrupt storage preserve existing in-memory settings");
        auto blocked=file.getChildFile("not-a-folder/store.xml");expect(!store.saveEffect(*gain,"Another",blocked));expect(store.find("Clean Gain","Bright")!=nullptr);
        expect(file.replaceWithText("<broken>"));expect(!reloaded.load(file));expect(reloaded.find("Clean Gain","Bright")!=nullptr);
        file.deleteFile(); // test-created temporary file only
    }
};
static EffectPresetTest effectPresetTest;
