#pragma once
#include <pch.h>
#include "live/MidiFootSettings.h"
#include <atomic>
#include <functional>

namespace ToneLabMidiFoot
{
// MIDI delivery is limited to one explicitly selected device; only the timer on
// the message thread calls UI/scene actions. MIDI callbacks never lock or allocate.
class Controller final:private juce::MidiInputCallback,private juce::Timer
{
public:
    using Notify=std::function<void(const juce::String&)>;
    using Dispatch=std::function<void(int)>;
    Controller(juce::File configFile,Notify notification,Dispatch action,std::function<bool()> playing,bool hardwareAllowed)
        :file(std::move(configFile)),notify(std::move(notification)),dispatch(std::move(action)),isPlaying(std::move(playing)),allowHardware(hardwareAllowed)
    {
        if(!settings.load(file)){storageOK=false;notify(jp("MIDI設定が破損しています。元ファイルを保護して割当を停止しました。"));return;}
        if(allowHardware&&settings.selected.isNotEmpty())connect(settings.selected);
    }
    ~Controller()override {stopTimer();closeInput();}
    static juce::String jp(const char* s){return juce::String::fromUTF8(s);}
    static juce::String actionName(int i){if(i<7)return jp("直接切替 ")+juce::String(i+1);return i==7?jp("次のセット"):jp("前のセット");}
    static juce::String describe(Binding b)
    {
        if(!b.assigned())return jp("未設定");
        const auto type=b.kind==Kind::note?"Note":b.kind==Kind::cc?"CC":"PC";
        return juce::String(type)+" "+juce::String(b.number)+" CH "+juce::String(b.channel)+(b.toggle?jp(" (トグル)"):juce::String{});
    }
    bool isConnected()const noexcept{return input!=nullptr;}
    bool isLearning()const noexcept{return learningAction>=0;}
    bool hasSettings()const noexcept{return storageOK;}
    void setPerformanceMode(bool playing)
    {
        if(performanceMode!=playing){performanceMode=playing;learningAction=-1;epoch.fetch_add(1,std::memory_order_acq_rel);}
    }
    void cancelLearn()
    {
        if(!isLearning())return;
        learningAction=-1;epoch.fetch_add(1,std::memory_order_acq_rel);notify(jp("MIDI割当を中止しました"));
    }
    void openMenu(juce::Component& owner,juce::Component& button)
    {
        if(!allowHardware||!storageOK||isPlaying())return;
        const auto devices=juce::MidiInput::getAvailableDevices();
        juce::PopupMenu menu, deviceMenu,learnMenu,toggleMenu,clearMenu;
        deviceMenu.addItem(1,jp("接続しない"),true,settings.selected.isEmpty());
        if(devices.isEmpty())deviceMenu.addItem(-100,jp("入力機器なし"),false);
        for(int i=0;i<juce::jmin(devices.size(),100);++i)
        {
            const auto& d=devices.getReference(i);
            auto description=d.name;
            if(d.identifier==settings.selected)description+=isConnected()?jp(" (接続中)"):jp(" (再接続)");
            if(std::count_if(devices.begin(),devices.end(),[&](const auto& x){return x.name==d.name;})>1)description+=" ["+d.identifier+"]";
            deviceMenu.addItem(100+i,description,true,d.identifier==settings.selected&&isConnected());
        }
        menu.addSubMenu(jp("入力機器を選ぶ"),deviceMenu);
        const auto* p=settings.current();
        for(int i=0;i<actionCount;++i)
        {
            const auto b=p?p->map.get(i):Binding{};const auto label=actionName(i)+" : "+describe(b);
            learnMenu.addItem(200+i,label,isConnected());
            toggleMenu.addItem(300+i,label,isConnected());
            clearMenu.addItem(400+i,label,p!=nullptr&&b.assigned());
        }
        menu.addSubMenu(jp("割当：ペダルを踏む (通常)"),learnMenu,isConnected());
        menu.addSubMenu(jp("割当：CCトグル型"),toggleMenu,isConnected());
        menu.addSubMenu(jp("割当解除"),clearMenu,p!=nullptr);
        menu.addItem(2,jp("学習を中止"),isLearning());
        auto safe=juce::Component::SafePointer<juce::Component>(&owner);
        auto weak=juce::WeakReference<Controller>(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&button),[weak,safe,devices](int choice){
            auto* self=weak.get();if(self==nullptr||safe==nullptr||self->isPlaying()||choice==0)return;
            if(choice==1){self->selectDevice({},{});return;}
            if(choice==2){self->cancelLearn();return;}
            // Keep device menu identifiers disjoint from actions even for many devices.
            if(choice>=100&&choice<200&&choice-100<devices.size())
            {const auto d=devices[choice-100];self->selectDevice(d.identifier,d.name);return;}
            if(choice>=200&&choice<200+actionCount){self->beginLearn(choice-200,false);if(self->isLearning()&&safe->isShowing())safe->grabKeyboardFocus();return;}
            if(choice>=300&&choice<300+actionCount){self->beginLearn(choice-300,true);if(self->isLearning()&&safe->isShowing())safe->grabKeyboardFocus();return;}
            if(choice>=400&&choice<400+actionCount)self->saveBinding(choice-400,{});
        });
    }
private:
    // The callback producer may never wait. If an unusual concurrent callback or
    // a flood overflows the queue, stop the input and require explicit reconnect.
    static constexpr uint32_t capacity=128;
    std::array<Event,capacity> queue{};
    std::atomic<uint32_t> head{0},tail{0},epoch{1};
    std::atomic_flag producing=ATOMIC_FLAG_INIT;
    std::atomic<bool> fault{false};
    juce::File file;
    Notify notify;Dispatch dispatch;std::function<bool()> isPlaying;
    bool allowHardware=false,storageOK=true,performanceMode=false,toggleLearn=false;
    Settings settings;
    Tracker tracker;
    std::unique_ptr<juce::MidiInput> input;
    int learningAction=-1,enumerationTick=0;
    void closeInput()
    {
        if(input!=nullptr){input->stop();input.reset();}
        // stop() quiesces callbacks before releasing device.
        head.store(0);tail.store(0);fault.store(false);tracker=Tracker{};
        learningAction=-1;epoch.fetch_add(1,std::memory_order_acq_rel);
    }
    bool connect(const juce::String& id)
    {
        closeInput();stopTimer();
        if(!allowHardware||!storageOK||id.isEmpty())return false;
        const auto* profile=settings.find(id);if(!profile)return false;
        const auto devices=juce::MidiInput::getAvailableDevices();
        bool exact=false;for(const auto& d:devices)if(d.identifier==id&&d.name==profile->name){exact=true;break;}
        if(!exact){notify(jp("MIDI機器未接続。設定で同じ機器を再選択してください。"));return false;}
        input=juce::MidiInput::openDevice(id,this);
        if(!input){notify(jp("MIDI機器を開けません。接続を確認して再選択してください"));return false;}
        input->start();enumerationTick=0;startTimerHz(60);
        notify(jp("MIDI接続：")+profile->name);return true;
    }
    void selectDevice(const juce::String& id,const juce::String& name)
    {
        if(isPlaying()||!storageOK||!allowHardware)return;
        auto next=settings;
        if(id.isEmpty())next.selected=juce::String{};
        else if(!next.select(id,name)){notify(jp("機器の識別情報が変わったか、設定できる上限に達しました"));return;}
        if(!next.save(file)){notify(jp("MIDI機器設定の保存に失敗。元の設定は保持されています"));return;}
        settings=std::move(next);
        if(id.isEmpty()){stopTimer();closeInput();notify(jp("MIDI接続を解除しました"));}
        else connect(id);
    }
    void beginLearn(int action,bool ccToggle)
    {
        if(!storageOK||!isConnected()||isPlaying()||action<0||action>=actionCount)return;
        epoch.fetch_add(1,std::memory_order_acq_rel);learningAction=action;toggleLearn=ccToggle;
        notify(actionName(action)+jp(" に割当：ペダルを踏む（Escで中止）"));
    }
    void saveBinding(int action,Binding b)
    {
        if(!storageOK||isPlaying())return;
        auto next=settings;auto* profile=next.current();
        if(!profile||!profile->map.set(action,b)){notify(jp("他の操作とMIDI信号が重複しています。元の割当は保持しました"));return;}
        if(!next.save(file)){notify(jp("MIDI割当の保存に失敗。元の設定は保持しています"));return;}
        settings=std::move(next);notify(actionName(action)+" : "+describe(b)+jp(" を保存しました"));
    }
    void handleIncomingMidiMessage(juce::MidiInput*,const juce::MidiMessage& m)override
    {
        Event e{};e.channel=m.getChannel();e.milliseconds=juce::Time::getMillisecondCounter();e.epoch=epoch.load(std::memory_order_acquire);
        if(m.isNoteOnOrOff()){e.kind=Kind::note;e.number=m.getNoteNumber();e.value=m.isNoteOn()?int(m.getVelocity()):0;}
        else if(m.isController()){e.kind=Kind::cc;e.number=m.getControllerNumber();e.value=m.getControllerValue();}
        else if(m.isProgramChange()){e.kind=Kind::program;e.number=m.getProgramChangeNumber();}
        else return;
        if(!e.valid())return;
        if(producing.test_and_set(std::memory_order_acquire)){fault.store(true,std::memory_order_release);return;}
        const auto write=head.load(std::memory_order_relaxed);
        if(write-tail.load(std::memory_order_acquire)>=capacity)fault.store(true,std::memory_order_release);
        else{queue[write%capacity]=e;head.store(write+1,std::memory_order_release);}
        producing.clear(std::memory_order_release);
    }
    void timerCallback()override
    {
        if(fault.load(std::memory_order_acquire)){stopTimer();closeInput();notify(jp("MIDI入力過多で安全停止しました。機器を再選択してください"));return;}
        if(++enumerationTick>=60)
        {
            enumerationTick=0;const auto* selected=settings.current();bool found=false;
            if(selected)for(const auto& d:juce::MidiInput::getAvailableDevices())if(d.identifier==selected->identifier&&d.name==selected->name){found=true;break;}
            if(!found){stopTimer();closeInput();notify(jp("MIDI機器が切断されました。現在の音は維持。再選択してください"));return;}
        }
        const auto end=head.load(std::memory_order_acquire);
        auto read=tail.load(std::memory_order_relaxed);
        while(read!=end)
        {
            const auto event=queue[read%capacity];tail.store(++read,std::memory_order_release);
            const auto edges=tracker.accept(event); // even discarded epochs update held-key state
            if(event.epoch!=epoch.load(std::memory_order_acquire))continue;
            if(isLearning())
            {
                if(isPlaying()){cancelLearn();continue;}
                const auto b=learn(event,edges,toggleLearn);if(!b)continue;
                const auto action=learningAction;learningAction=-1;epoch.fetch_add(1,std::memory_order_acq_rel);
                saveBinding(action,*b);continue;
            }
            if(!performanceMode||!isPlaying()||juce::Component::getNumCurrentlyModalComponents()!=0)continue;
            const auto* profile=settings.current();if(!profile)continue;
            const auto action=profile->map.action(event,edges);if(action>=0)dispatch(action);
        }
    }
    JUCE_DECLARE_WEAK_REFERENCEABLE(Controller)
};
}
