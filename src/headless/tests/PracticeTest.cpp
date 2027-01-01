#include "UnitTests.h"
#include "BYOD.h"
#include "gui/PracticeFiles.h"
#include "gui/BYODPluginEditor.h"

class PracticeTest final : public juce::UnitTest {
public:
    PracticeTest():juce::UnitTest("Practice Test"){}
    void runTest()override{
        beginTest("Standalone actual processor tap excludes audible metronome and previous take");
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
        BYOD p;juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
        p.prepareToPlay(48000,128);p.setMonitorArmed(true);juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;
        auto& e=p.getPracticeEngine();expect(e.setSettings({120,4,0,0}));e.setClick(true);
        // Use bypassed actual processing to give deterministic pristine test guitar signal.
        audio.clear();p.processBlockBypassed(audio,midi);
        expect(audio.getMagnitude(0,128)>0);
        ToneLabPractice::Clip bg;bg.name="Synthetic";bg.rate=48000;bg.left.assign(4800,.1f);bg.right.assign(4800,.12f);bg.backing=true;
        expect(e.addClip(std::move(bg)));expect(e.seek(0));expect(e.record(p.getPracticeLatency()));
        for(int i=0;i<20;++i){audio.clear();p.processBlockBypassed(audio,midi);}
        e.stop();expectEquals(int(e.clipCount()),2);
        if(e.clipCount()==2){const auto& c=e.getClips()[1];expect(c.complete);for(auto v:c.left)expectEquals(v,0.f);}
        beginTest("Exact 3-beat count-in, live waveform excludes click and track deletion is guarded");
        ToneLabPractice::Engine probe;probe.prepare(8000);expect(probe.setSettings({120,4,0,3}));
        expectEquals(probe.getSettings().countIn,3);expect(probe.record());
        float left[1000]{},right[1000]{};float* samples[]{left,right};
        expectEquals(probe.countInBeatsRemaining(),3);
        for(int block=0;block<12;++block){
            std::fill_n(left,1000,.25f);std::fill_n(right,1000,.25f);
            probe.process(samples,2,1000,true,0);
        }
        expect(!probe.isCountIn());expectEquals(probe.recordedSeconds(),0.);
        std::fill_n(left,1000,.25f);std::fill_n(right,1000,.25f);probe.process(samples,2,1000,true,0);
        expectWithinAbsoluteError(probe.recordedSeconds(),.125,1e-8);
        expectWithinAbsoluteError(probe.recordingPeak(0),.25f,1e-6f);
        expect(!probe.removeClip(0));expect(!probe.clearSession());probe.stop();
        expectEquals(int(probe.clipCount()),1);expectEquals(int(probe.getClips()[0].size()),1000);
        expect(!probe.removeClip(1));expect(probe.removeClip(0));expectEquals(int(probe.clipCount()),0);
        beginTest("Bar grid follows tempo and meter, with 1-based start and exact loop duration");
        expectWithinAbsoluteError(ToneLabPractice::barSeconds({120,4,0,0}),2.,1e-9);
        expectWithinAbsoluteError(ToneLabPractice::barStartSeconds(5,{120,4,0,0}),8.,1e-9);
        expectWithinAbsoluteError(ToneLabPractice::barStartSeconds(3,{120,3,0,0}),3.,1e-9);
        expectWithinAbsoluteError(ToneLabPractice::barSeconds({90,6,0,0}),4.,1e-9);
        expectEquals(ToneLabPractice::barAtSeconds(7.99999,{120,4,0,0}),5);
        ToneLabPractice::Engine barProbe;barProbe.prepare(8000);expect(barProbe.setSettings({120,3,0,0}));
        expect(barProbe.seek(ToneLabPractice::barStartSeconds(3,barProbe.getSettings())));
        expect(barProbe.record(0,2*ToneLabPractice::barSeconds(barProbe.getSettings())));
        for(int block=0;block<48;++block){std::fill_n(left,1000,.25f);std::fill_n(right,1000,.25f);barProbe.process(samples,2,1000,true,0);}
        barProbe.stop();expectEquals(int(barProbe.clipCount()),2);
        if(barProbe.clipCount()==2)for(const auto& take:barProbe.getClips()){
            expectWithinAbsoluteError(take.startSeconds,3.,1e-9);expectEquals(int(take.size()),24000);expect(take.complete);
        }
        beginTest("Every loop repeats preparation without capturing it, including DSP latency compensation");
        ToneLabPractice::Engine prepProbe;prepProbe.prepare(8000);expect(prepProbe.setSettings({120,4,0,0}));
        // Start bar 2: 2 seconds lead; one bar of capture. Synthetic delayed samples
        // distinguish preparation from the recorded section, including across wraps.
        expect(prepProbe.seek(2.));expect(prepProbe.record(100,2.,2.));
        expect(prepProbe.loopProgress().preparing);expectWithinAbsoluteError(prepProbe.seconds(),0.,1e-9);
        constexpr int lead=16000, take=16000, cycle=lead+take, delay=100;
        float a[100]{},b[100]{};float* stereo[]{a,b};
        auto runPrep=[&](int from,int to){
            for(int base=from;base<to;base+=100){
                for(int n=0;n<100;++n){const auto original=base+n-delay;a[n]=b[n]=original>=0&&original%cycle>=lead?.25f:.1f;}
                prepProbe.process(stereo,2,100,true,delay);
            }
        };
        auto saveWave=[&](const char* name){
            const auto dir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
            if(dir.isNotEmpty()&&juce::File(dir).isDirectory()){
                ToneLabPractice::WavePreview preview;preview.setSize(580,130);preview.setRecording(prepProbe);
                auto im=preview.createComponentSnapshot(preview.getLocalBounds(),true,1.f);
                if(auto out=juce::File(dir).getChildFile(name).createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat png;expect(png.writeImageToStream(im,*out));}
            }
        };
        runPrep(0,8000);expect(prepProbe.loopProgress().preparing);expectEquals(prepProbe.recordedSeconds(),0.);saveWave("native-loop-preparation.png");
        runPrep(8000,24000);expect(!prepProbe.loopProgress().preparing);expect(prepProbe.recordedSeconds()>.9&&prepProbe.recordedSeconds()<1.);saveWave("native-loop-recording.png");
        runPrep(24000,cycle+8000);expect(prepProbe.loopProgress().preparing);expectEquals(prepProbe.loopProgress().pass,2);
        expectWithinAbsoluteError(prepProbe.recordedSeconds(),2.,1e-9);
        runPrep(cycle+8000,cycle*2+delay);prepProbe.stop();
        expectEquals(int(prepProbe.clipCount()),2);
        if(prepProbe.clipCount()==2)for(const auto& clip:prepProbe.getClips()){
            expect(clip.complete);expectEquals(int(clip.size()),take);expectWithinAbsoluteError(clip.startSeconds,2.,1e-9);
            expect(std::all_of(clip.left.begin(),clip.left.end(),[](float v){return v==.25f;}));
        }
        beginTest("Ordinary recording shares the start-bar lead and excludes preparation");
        ToneLabPractice::Engine single;single.prepare(8000);expect(single.setSettings({120,4,0,0}));expect(single.seek(2.));
        expect(single.record(100,0,2.));expect(single.preparationProgress().active);expectWithinAbsoluteError(single.seconds(),0.,1e-9);
        for(int base=0;base<24100;base+=100){
            for(int n=0;n<100;++n)a[n]=b[n]=base+n-100>=16000?.25f:.1f;
            single.process(stereo,2,100,true,100);
            if(base==7900){expect(single.preparationProgress().active);expectEquals(single.recordedSeconds(),0.);}
        }
        expect(!single.preparationProgress().active);expectWithinAbsoluteError(single.recordedSeconds(),1.,1e-9);
        single.stop();expectEquals(int(single.clipCount()),1);
        if(single.clipCount()==1){const auto& clip=single.getClips()[0];expectEquals(int(clip.size()),8000);expectWithinAbsoluteError(clip.startSeconds,2.,1e-9);
            expect(std::all_of(clip.left.begin(),clip.left.end(),[](float v){return v==.25f;}));}
        beginTest("WAV session write/read preserves individual source track and clock");
        const auto folder=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("tone-lab-practice-test","",false);
        expect(ToneLabPractice::saveSession(folder,e.getClips(),e.getSettings()));
        std::vector<ToneLabPractice::Clip> loaded;ToneLabPractice::ClickSettings settings;
        expect(ToneLabPractice::readSession(folder.getChildFile("session.xml"),loaded,settings));expectEquals(int(loaded.size()),2);
        if(loaded.size()==2){expectEquals(loaded[0].left[100],e.getClips()[0].left[100]);expect(loaded[0].backing);expectEquals(loaded[1].startSeconds,e.getClips()[1].startSeconds);}
        bool adjusted=false;expect(ToneLabPractice::exportMix(folder.getChildFile("only-guitar.wav"),e.getClips(),false,48000,adjusted));
        ToneLabPractice::Clip exported;expect(ToneLabPractice::readWav(folder.getChildFile("only-guitar.wav"),exported,10000));
        for(float x:exported.left)expectWithinAbsoluteError(x,0.f,1e-6f);
        // Only this unit test's synthetic temporary folder is removed.
        folder.deleteRecursively();
        beginTest("Standalone gear has all device and state commands, gated during output");
        juce::Component root;SettingsButton gear(p,nullptr);root.addAndMakeVisible(gear);
        juce::PopupMenu absent;expect(!gear.appendStandaloneOptions(absent));
        root.getProperties().set("tone-lab-standalone-options",true);
        p.setMonitorArmed(false);
        juce::PopupMenu menu;expect(gear.appendStandaloneOptions(menu));
        int actions=0;juce::PopupMenu::MenuItemIterator it(menu);
        while(it.next()){const auto& item=it.getItem();if(item.action){++actions;expect(item.isEnabled);}}
        expectEquals(actions,4);
        p.setMonitorArmed(true);juce::PopupMenu disabled;expect(gear.appendStandaloneOptions(disabled));
        juce::PopupMenu::MenuItemIterator dit(disabled);actions=0;
        while(dit.next()){const auto& item=dit.getItem();if(item.action){++actions;expect(!item.isEnabled);}}
        expectEquals(actions,4);p.setMonitorArmed(false);
        beginTest("Main strip contains only a practice-window opener and status; all actions live in the window");
        p.setMonitorArmed(false);ToneLabPractice::PracticeToolbar panel(p);panel.setSize(1000,35);
        expectEquals(panel.getNumChildComponents(),2);
        for(const char* id:{"practice-details","practice-status"}){
            auto* c=panel.findChildWithID(id);expect(c!=nullptr);
            if(c!=nullptr){expect(c->getWidth()>100);expect(c->getHeight()>20);}
        }
        for(const char* id:{"practice-record","practice-play","practice-stop","practice-click","practice-save"})
            expect(panel.findChildWithID(id)==nullptr);
        juce::StringArray ids{"practice-record","practice-loop-record","practice-play","practice-stop","practice-click",
            "practice-tempo","practice-tap","practice-click-volume","practice-click-style","practice-meter",
            "practice-position","practice-loop-duration","practice-track-list","practice-delete-selected","practice-delete-all","practice-wave","practice-gain","practice-pan",
            "practice-mute","practice-solo","practice-preview","practice-adopt","practice-backing","practice-save",
            "practice-load","practice-new","practice-export-all","practice-export-guitar","practice-export-one","practice-window-status"};
        // Actual native-window content in peerless mode; no endpoint opened and no audible output.
        ToneLabPractice::PracticeWindow detail(p,false);
        expect(detail.getMaximiseButton()!=nullptr);
        {
            juce::Component desktop;desktop.setSize(1920,1080);
            desktop.addAndMakeVisible(detail);
            detail.setBounds(40,50,920,680);
            detail.maximiseButtonPressed();
            expect(detail.isFullScreen());expectEquals(detail.getWidth(),1920);expectEquals(detail.getHeight(),1080);
            detail.maximiseButtonPressed();expect(!detail.isFullScreen());
            desktop.removeChildComponent(&detail);
            detail.setSize(920,680);
        }
        auto* content=detail.getContentComponent();expect(content!=nullptr);
        if(content!=nullptr){
            expect(content->findChildWithID("practice-count")==nullptr);
            for(auto size:{juce::Point<int>{860,620},juce::Point<int>{920,650},juce::Point<int>{1180,760}}){
                content->setSize(size.x,size.y);
                std::vector<juce::Component*> controls;
                for(const auto& id:ids){
                    auto* c=content->findChildWithID(id);expect(c!=nullptr,id);
                    if(c==nullptr)continue;
                    expect(c->isVisible(),id);expect(content->getLocalBounds().contains(c->getBounds()),id+" outside");
                    expect(c->getWidth()>=40&&c->getHeight()>=23,id+" too small");controls.push_back(c);
                }
                for(size_t i=0;i<controls.size();++i)for(size_t j=i+1;j<controls.size();++j)
                    expect(!controls[i]->getBounds().intersects(controls[j]->getBounds()),controls[i]->getComponentID()+" / "+controls[j]->getComponentID());
            }
            const auto dir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
            if(dir.isNotEmpty()&&juce::File(dir).isDirectory())
            {
                content->setSize(920,650);
                const auto im=content->createComponentSnapshot(content->getLocalBounds(),true,1.f);
                auto path=juce::File(dir).getChildFile("native-practice-window-revised.png");
                if(auto out=path.createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat png;expect(png.writeImageToStream(im,*out));}
            }
            auto* rec=dynamic_cast<juce::TextButton*>(content->findChildWithID("practice-record"));
            auto* loop=dynamic_cast<juce::TextButton*>(content->findChildWithID("practice-loop-record"));
            auto* play=dynamic_cast<juce::TextButton*>(content->findChildWithID("practice-play"));
            auto* click=dynamic_cast<juce::TextButton*>(content->findChildWithID("practice-click"));
            auto* volume=dynamic_cast<juce::Slider*>(content->findChildWithID("practice-click-volume"));
            auto* tracks=dynamic_cast<juce::ListBox*>(content->findChildWithID("practice-track-list"));
            auto* pu=dynamic_cast<juce::Button*>(content->findChildWithID("practice-position-up"));
            auto* pd=dynamic_cast<juce::Button*>(content->findChildWithID("practice-position-down"));
            auto* lu=dynamic_cast<juce::Button*>(content->findChildWithID("practice-loop-up"));
            auto* ld=dynamic_cast<juce::Button*>(content->findChildWithID("practice-loop-down"));
            expect(pu&&pd&&lu&&ld);
            expect(rec&&loop&&play&&click&&volume&&tracks);
            if(rec&&loop&&play&&click&&volume&&tracks){
                expect(!rec->isEnabled()&&!loop->isEnabled()&&!play->isEnabled());
                expectEquals(tracks->getModel()->getNumRows(),2);
                expectEquals(tracks->getSelectedRow(),1);
                click->setToggleState(false,juce::dontSendNotification);click->onClick();
                expect(!e.clickEnabled());click->setToggleState(true,juce::dontSendNotification);click->onClick();
                expect(e.clickEnabled());
                volume->setValue(100,juce::sendNotificationSync);
                expectWithinAbsoluteError(e.getClickGain(),.45f,1e-6f);
                volume->setValue(33,juce::sendNotificationSync);
                expectWithinAbsoluteError(e.getClickGain(),.1485f,1e-6f);
                tracks->selectRow(0);expectEquals(tracks->getSelectedRow(),0);
                auto* startBar=dynamic_cast<juce::Slider*>(content->findChildWithID("practice-position"));
                auto* lengthBars=dynamic_cast<juce::Slider*>(content->findChildWithID("practice-loop-duration"));
                auto* bpm=dynamic_cast<juce::Slider*>(content->findChildWithID("practice-tempo"));
                auto* meter=dynamic_cast<juce::ComboBox*>(content->findChildWithID("practice-meter"));
                expect(startBar&&lengthBars&&bpm&&meter);
                if(startBar&&lengthBars&&bpm&&meter){
                    expectEquals(startBar->getMinimum(),1.);expectEquals(startBar->getInterval(),1.);
                    expectEquals(lengthBars->getMinimum(),1.);expectEquals(lengthBars->getInterval(),1.);
                    if(pu&&pd&&lu&&ld){
                        startBar->setValue(1,juce::sendNotificationSync);expect(!pd->isEnabled()&&pu->isEnabled());
                        pu->onClick();expectEquals(startBar->getValue(),2.);expectWithinAbsoluteError(e.seconds(),2.,1e-6);
                        pd->onClick();expectEquals(startBar->getValue(),1.);expect(!pd->isEnabled());
                        lengthBars->setValue(1,juce::sendNotificationSync);expect(!ld->isEnabled()&&lu->isEnabled());
                        lu->onClick();expectEquals(lengthBars->getValue(),2.);
                        ld->onClick();expectEquals(lengthBars->getValue(),1.);
                        for(auto* b:{pu,pd,lu,ld}){
                            expect(b->isVisible()&&b->getWidth()>=16&&b->getHeight()>=12);
                            expect(content->getLocalBounds().contains(b->getBounds()));
                            expect(!b->getBounds().intersects(startBar->getBounds())&&!b->getBounds().intersects(lengthBars->getBounds()));
                        }
                    }
                    startBar->setValue(5,juce::sendNotificationSync);
                    expectWithinAbsoluteError(e.seconds(),8.,1e-6);
                    bpm->setValue(100,juce::sendNotificationSync);
                    expectWithinAbsoluteError(e.seconds(),9.6,1e-6);
                    expect(meter->getItemText(meter->indexOfItemId(5))=="5/4");
                    expect(meter->getItemText(meter->indexOfItemId(7))=="7/4");
                    meter->setSelectedId(5,juce::sendNotificationSync);expectWithinAbsoluteError(e.seconds(),12.,1e-6);
                    meter->setSelectedId(7,juce::sendNotificationSync);expectWithinAbsoluteError(e.seconds(),16.8,1e-6);
                    meter->setSelectedId(3,juce::sendNotificationSync);
                    expectWithinAbsoluteError(e.seconds(),7.2,1e-6);
                    expectEquals(startBar->getValue(),5.);
                    lengthBars->setValue(2,juce::sendNotificationSync);
                    p.setMonitorArmed(true);loop->onClick();expect(e.isRecording());
                    if(pu&&pd&&lu&&ld){
                        expect(!pu->isEnabled()&&!pd->isEnabled()&&!lu->isEnabled()&&!ld->isEnabled());
                        const auto before=startBar->getValue();pu->onClick();expectEquals(startBar->getValue(),before);
                    }
                    expectWithinAbsoluteError(e.seconds(),0.,1e-6);
                    expect(e.loopProgress().preparing);expectWithinAbsoluteError(e.loopProgress().preparation,7.2,1e-6);
                    e.stop();p.setMonitorArmed(false);
                    // A legacy loaded count-in must never add a second wait.
                    expect(e.setSettings({100,3,0,4}));p.setMonitorArmed(true);
                    rec->onClick();expect(e.isRecording());expect(!e.isCountIn());expectEquals(e.getSettings().countIn,0);
                    expect(e.preparationProgress().active);expectWithinAbsoluteError(e.preparationProgress().duration,7.2,1e-6);
                    e.stop();p.setMonitorArmed(false);
                }
            }
        }
    }
};
static PracticeTest practiceTest;
