#include "UnitTests.h"
#include "ToneCollectionIDs.h"
#include "processors/drive/GuitarMLAmp.h"
#include "processors/drive/ToneLabGuitarMLBank.h"
#include "processors/chain/ProcessorChainStateHelper.h"
#include "state/presets/PresetManager.h"

class ToneCollectionPresetTest final:public juce::UnitTest
{
public:
    ToneCollectionPresetTest():UnitTest("Tone Collection Preset Test"){}
    void runTest()override
    {
        beginTest("Factory list contains every independently created recipe");
        BYOD plugin;auto& store=plugin.getProcChain().getProcStore();auto factory=PresetManager::getFactoryPresets(store);
        juce::StringArray categories{juce::String::fromUTF8("01 クリーン・きらめき"),juce::String::fromUTF8("02 クリーン・メロー"),juce::String::fromUTF8("03 クリーン・カッティング"),juce::String::fromUTF8("04 クランチ・往年のOD"),juce::String::fromUTF8("05 歪み・甘いリード"),juce::String::fromUTF8("06 歪み・ガツンとリズム"),juce::String::fromUTF8("07 歪み・個性派")}; juce::StringArray names; int count=0;for(const auto& p:factory)if(p.getVendor()=="Tone Lab"&&categories.contains(p.getCategory())){++count; names.addIfNotAlreadyThere(p.getName());}
        expectEquals(count,int(std::size(toneCollectionResources)));
        expectEquals(names.size(),count, "All factory display names must be unique");
        for(auto resource:toneCollectionResources)
        {
            beginTest(resource);int bytes=0;auto* data=BinaryData::getNamedResource(resource,bytes);expect(data!=nullptr&&bytes>0);if(!data||bytes<=0)continue;
            chowdsp::Preset preset(data,size_t(bytes));expect(preset.isValid());if(!preset.isValid())continue;
            auto* state=preset.getState();expect(ProcessorChainStateHelper::validateProcChainState(state,store));
            expect(categories.contains(preset.getCategory()), "Factory tone must use a public sound-character category");
            const auto title=preset.getName()+" "+preset.getCategory();
            expect(!title.containsIgnoreCase("VAI")&&!title.contains(juce::String::fromUTF8("ヴァイ"))&&!title.contains(juce::String::fromUTF8("松本")), "Artist name may not appear in owned factory display");
            // The first real processing node is the original soft gate; verifies actual embedded resources.
            const auto* first=state->getFirstChildElement();
            expect(first!=nullptr&&first->hasTagName("Soft_Noise_Gate"), "Factory tone missing first soft gate");
            if(first!=nullptr&&first->hasTagName("Soft_Noise_Gate"))
            {
                const auto* p=first->getChildByName("Parameters");
                expect(p!=nullptr&&p->getNumChildElements()==8);
                if(p!=nullptr)for(const auto* v:p->getChildIterator())expect(v->hasTagName("PARAM")&&v->hasAttribute("value"));
            }
            if(const auto* hard=state->getChildByName("Gate"))
                expect(first!=nullptr&&first->getNextElement()==hard, "Hard gate must be immediately after soft gate");
            for(const auto* x:state->getChildIterator())if(x->hasTagName("GuitarML"))
            {
                auto* param=x->getChildByName("Parameters");if(!param){expect(false);continue;}
                auto id=param->getStringAttribute("tone_lab_bank_id");const char* expected=nullptr;
                for(const auto& model:ToneLabGuitarMLBank::models)if(id==juce::String::fromUTF8(model.id))expected=model.label;
                expect(expected!=nullptr);if(!expected)continue;
                GuitarMLAmp amp;amp.fromXML(const_cast<juce::XmlElement*>(param),chowdsp::Version{std::string_view{"1.3.1"}},false);
                expectEquals(amp.getCurrentModelName(),juce::String::fromUTF8(expected));
                auto persisted=amp.toXML();expect(persisted->hasAttribute("custom_model"));expect(!persisted->hasAttribute("tone_lab_bank_id"));
                // Changing the model then saving must never resurrect the factory ID.
                amp.loadModel(0);auto changed=amp.toXML();changed->setAttribute("tone_lab_bank_id",id);
                GuitarMLAmp restored;restored.fromXML(changed.get(),chowdsp::Version{std::string_view{"1.3.1"}},false);expectEquals(restored.getCurrentModelName(),amp.getCurrentModelName());
            }
        }
    }
};
static ToneCollectionPresetTest toneCollectionPresetTest;
