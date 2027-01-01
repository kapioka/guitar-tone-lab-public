#include <pch.h>
#include "live/MidiFootSettings.h"
#include "live/SceneKeyMap.h"
#include "gui/LiveScenePanel.h"

class MidiFootTest final:public juce::UnitTest
{
public:
    MidiFootTest():UnitTest("MIDI Foot Controller","ToneLab"){}
    void runTest()override
    {
        using namespace ToneLabMidiFoot;
        beginTest("Note, CC and PC mapping / duplicate input rejection and edge behavior");
        Map map;Tracker tracker;
        expect(map.set(0,{Kind::note,1,60,false}));
        expect(!map.set(2,{Kind::note,1,60,false}));
        expect(map.set(2,{Kind::note,2,60,false}));
        expect(map.set(7,{Kind::cc,1,6,false}));
        expect(!map.set(8,{Kind::cc,1,6,true}));
        expect(map.set(8,{Kind::program,1,6,false}));
        auto action=[&](Event e){return map.action(e,tracker.accept(e));};
        expectEquals(action({Kind::note,1,60,127}),0);
        expectEquals(action({Kind::note,1,60,126}),-1);
        expectEquals(action({Kind::note,1,60,0}),-1);
        expectEquals(action({Kind::note,2,60,100}),2);
        expectEquals(action({Kind::note,1,60,90}),0);
        expectEquals(action({Kind::cc,1,6,0}),-1);
        expectEquals(action({Kind::cc,1,6,127}),7);
        expectEquals(action({Kind::cc,1,6,100}),-1);
        expectEquals(action({Kind::cc,1,6,0}),-1);
        expectEquals(action({Kind::cc,1,6,127}),7);
        expectEquals(action({Kind::program,1,6,0,100}),8);
        expectEquals(action({Kind::program,1,6,0,101}),-1);
        expectEquals(action({Kind::program,1,6,0,150}),8);
        for(uint32_t t=155;t<300;t+=5)expectEquals(action({Kind::program,1,6,0,t}),-1);
        expectEquals(action({Kind::program,1,6,0,350}),8);
        expect(map.set(6,{Kind::cc,16,127,true}));
        expectEquals(action({Kind::cc,16,127,127}),6);
        expectEquals(action({Kind::cc,16,127,127}),-1);
        expectEquals(action({Kind::cc,16,127,0}),6);
        expectEquals(action({Kind::cc,16,127,0}),-1);
        expect(!map.set(0,{Kind::cc,17,0,false}));
        expect(!map.set(0,{Kind::cc,1,128,false}));
        expect(!map.set(0,{Kind::note,1,1,true}));
        beginTest("Learning captures press without releases and preserves existing keyboard map");
        SceneKeyMap keys;const auto previous=keys.getBinding(SceneKeyMap::Next);Tracker learnTracker;
        const Event release{Kind::note,1,8,0},press{Kind::note,1,8,127};
        expect(!learn(release,learnTracker.accept(release),false));
        auto learned=learn(press,learnTracker.accept(press),false);expect(learned.has_value());
        if(learned)expect(map.set(4,*learned));
        expect(keys.getBinding(SceneKeyMap::Next)==previous);
        expectEquals(keys.resolve(previous,0,0b101u,true,false,false).value_or(-1),2);
        beginTest("Exact device profiles, stored mapping roundtrip, duplicate and invalid XML rejection");
        Settings config;
        expect(config.select("device-a","Foot A"));if(config.current())expect(config.current()->map.set(0,{Kind::cc,1,7,false}));
        expect(config.select("device-b","Foot B"));if(config.current())expect(config.current()->map.set(1,{Kind::cc,1,7,true}));
        expect(!config.select("device-b","different identity"));
        auto file=juce::File::createTempFile(".midi-foot.xml");
        expect(config.save(file));Settings restored;expect(restored.load(file));expectEquals(restored.selected,juce::String("device-b"));
        expect(restored.current()!=nullptr);if(restored.current())expect(restored.current()->map.get(1).toggle);
        expect(restored.select("device-a","Foot A"));if(restored.current())expect(!restored.current()->map.get(0).toggle);
        const auto xml=config.toXml();auto* p=xml->getChildByName("device");
        expect(p!=nullptr);if(p)
        {
            auto* b=p->getChildByName("binding");expect(b!=nullptr);if(b){auto* duplicate=new juce::XmlElement(*b);duplicate->setAttribute("action",2);p->addChildElement(duplicate);expect(!restored.fromXml(*xml));}
        }
        expect(restored.selected=="device-a");
        expect(file.replaceWithText("<tone_lab_midi_foot version='1' selected='missing' />"));expect(!restored.load(file));expect(restored.selected=="device-a");
        expect(file.deleteFile());
        beginTest("First-use standalone footer: MIDI setup available without a saved file, narrow width and no input device access");
        auto slotFile=juce::File::createTempFile(".slots.xml");expect(slotFile.deleteFile());
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
        BYOD isolated;
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
        LiveScenePanel panel(isolated,slotFile);panel.setSize(500,166);panel.resized();
        auto* midi=panel.findChildWithID("live-midi-foot");auto* actions=panel.findChildWithID("live-key-assign");
        expect(midi!=nullptr);expect(actions!=nullptr);
        if(midi&&actions){expect(midi->isVisible());expect(midi->isEnabled());expect(midi->getWidth()>=90);expect(panel.getLocalBounds().contains(midi->getBounds()));expect(!actions->getBounds().intersects(midi->getBounds()));}
        expect(!slotFile.exists());expect(!slotFile.withFileExtension(".midi-foot-v1.xml").exists());
    }
};
static MidiFootTest midiFootTest;
