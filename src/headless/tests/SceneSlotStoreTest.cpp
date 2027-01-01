#include "UnitTests.h"
#include "live/SceneSlotStore.h"
class SceneSlotStoreTest final : public juce::UnitTest
{
public:
    SceneSlotStoreTest():UnitTest("Scene Slot Store Test"){}
    void runTest() override
    {
        beginTest("Seven-slot file roundtrip and key settings");
        auto file=juce::File::createTempFile(".xml");juce::TemporaryFile cleanup(file);
        ToneLabScenes::SlotStore a;ToneLabScenes::GlobalValues v{0.0f,0.5f,0.25f,1.0f,0.25f,0.0f};
        auto chain=[](){auto x=std::make_unique<juce::XmlElement>("proc_chain");x->createNewChildElement("Input");x->createNewChildElement("Output");return x;};
        for(int i=0;i<7;++i)expect(a.storeSlot(i,"Set "+juce::String(i+1),chain(),v,file));
        expect(a.setBinding(SceneKeyMap::Next,{juce::KeyPress::rightKey,0},file));
        expect(!a.setBinding(SceneKeyMap::Previous,{juce::KeyPress::rightKey,0},file));
        ToneLabScenes::SlotStore b;expect(b.load(file));expectEquals(int(b.readyMask()),127);
        for(int i=0;i<7;++i){expectEquals(b.slot(i).name,"Set "+juce::String(i+1));expect(b.slot(i).globals==v);}
        expectEquals(b.keys().getBinding(SceneKeyMap::Next).code,juce::KeyPress::rightKey);
        beginTest("Invalid or duplicate settings never replace loaded slots");
        auto x=b.toXml();x->addChildElement(new juce::XmlElement(*x->getChildByName("slot")));expect(!b.fromXml(*x));expectEquals(int(b.readyMask()),127);
        x=b.toXml();x->getChildByName("slot")->getChildByName("globals")->setAttribute("out_gain",2.0);expect(!b.fromXml(*x));
        expect(!b.storeSlot(-1,"Bad",chain(),v,file));expect(!b.storeSlot(0,"",chain(),v,file));expectEquals(b.slot(0).name,juce::String("Set 1"));
        beginTest("Duplicate binding and unwritable destination rollback");
        auto invalid=file.getChildFile("not-a-dir/scene.xml");expect(!b.storeSlot(0,"Changed",chain(),v,invalid));expectEquals(b.slot(0).name,juce::String("Set 1"));
        expect(!b.setBinding(SceneKeyMap::Next,{juce::KeyPress::leftKey,0},invalid));expectEquals(b.keys().getBinding(SceneKeyMap::Next).code,juce::KeyPress::rightKey);
        file.deleteFile(); // test-created temporary file only
    }
};
static SceneSlotStoreTest sceneSlotStoreTest;
