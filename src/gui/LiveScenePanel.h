#pragma once
#include <pch.h>
#include "BYOD.h"
#include "live/SceneSlotStore.h"
#include "gui/MidiFootController.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/ToneLabHardwareSkin.h"
#include "state/StateManager.h"
#include "processors/chain/ProcessorChainStateHelper.h"
#include "state/presets/PresetManager.h"

// Standalone-only live set UI. The normal pedalboard remains the editor, never the preloaded bank.
class LiveScenePanel final : public juce::Component, private juce::Timer, private chowdsp::PresetManager::Listener
{
    class SlotButton final : public juce::TextButton
    {
    public:
        void setSceneState(bool active,bool ready,bool target)
        {
            if(active!=selected||ready!=populated||target!=learning)
            {selected=active;populated=ready;learning=target;repaint();}
        }
        void setLabels(const juce::String& heading,const juce::String& tone,const juce::String& key)
        {
            if(header==heading&&name==tone&&binding==key)return;
            header=heading;name=tone;binding=key;
            setButtonText(header+" "+name+"  "+juce::String::fromUTF8("キー：")+binding);
            repaint();
        }
        void paintButton(juce::Graphics& g,bool hover,bool down) override
        {
            const auto accent=learning?juce::Colour(0xFF8DE4EB):selected?ToneLabSkin::amber():ToneLabSkin::neutral();
            auto b=getLocalBounds().reduced(3,1);
            const auto opacity=isEnabled()?1.f:0.55f;
            const auto topHeight=juce::jmin(b.getWidth(),juce::jlimit(22,58,b.getHeight()/2));
            auto head=b.removeFromTop(topHeight);
            const bool numbered=getComponentID().startsWith("live-slot-");
            auto cap=numbered?head.withSizeKeepingCentre(topHeight,topHeight):head.reduced(8,0);
            ToneLabSkin::buttonSurface(g,cap.toFloat(),accent,isEnabled(),hover,down,selected||learning,hasKeyboardFocus(true));
            g.setColour((selected&&!learning?ToneLabSkin::selectedInk():ToneLabSkin::ivory()).withMultipliedAlpha(opacity));
            g.setFont(ToneLabUi::font(numbered?24.f:18.f,true));
            g.drawFittedText(header,cap.reduced(2),juce::Justification::centred,1,.75f);
            auto keyArea=b.removeFromBottom(20);
            g.setColour((learning?ToneLabSkin::ivory():juce::Colour(0xFFBDBAB2)).withMultipliedAlpha(opacity));
            g.setFont(ToneLabUi::font(13.f,true));
            g.drawFittedText(learning?juce::String::fromUTF8("キー入力…"):binding,keyArea,juce::Justification::centred,1,.55f);
            g.setColour(ToneLabSkin::ivory().withMultipliedAlpha(opacity));
            g.setFont(ToneLabUi::font(15.f,true));
            g.drawFittedText(name,b,juce::Justification::centred,2,.70f);
        }
    private:
        bool selected=false,populated=false,learning=false;
        juce::String header,name,binding;
    };
    using Key=SceneKeyMap::Key;
    using Action=SceneKeyMap::Action;
    static juce::String jp(const char* s){return juce::String::fromUTF8(s);}
public:
    explicit LiveScenePanel(BYOD& p,juce::File slotFile=ToneLabScenes::SlotStore::defaultFile()):plugin(p),file(std::move(slotFile))
    {
        setWantsKeyboardFocus(true);
        status.setFont(ToneLabUi::font(13.f));status.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(status);
        spill.setButtonText(jp("残音保持：OFF"));
        spill.setClickingTogglesState(true);
        spill.setComponentID("live-spillover");
        spill.setToggleState(plugin.getLiveSpillover(),juce::dontSendNotification);
        spill.setTooltip(jp("前のディレイ・リバーブの余韻を独立して残します。演奏準備の前に選択。連続切替では古い余韻が短くなります。"));
        spill.setWantsKeyboardFocus(false);addAndMakeVisible(spill);
        spill.onClick=[this]
        {
            if(!plugin.setLiveSpillover(spill.getToggleState()))
            {spill.setToggleState(plugin.getLiveSpillover(),juce::dontSendNotification);notify(jp("演奏中は変更できません。出力OFF → 編集に戻ってから設定してください"));}
            else notify(jp("残音保持は次の演奏モード開始時に適用されます"));
            refresh();
        };
        hint.setFont(ToneLabUi::font(13.f,true));hint.setJustificationType(juce::Justification::centredLeft);hint.setComponentID("live-hint");addAndMakeVisible(hint);
        for(int i=0;i<7;++i)
        {
            auto& b=slots[size_t(i)];b.setWantsKeyboardFocus(false);b.setMouseClickGrabsKeyboardFocus(false);b.setComponentID("live-slot-"+juce::String(i+1));addAndMakeVisible(b);
            b.onClick=[this,i]{invokeFootAction(Action(i));};
        }
        previous.setComponentID("live-previous");next.setComponentID("live-next");
        for(auto* b:{&previous,&next})
        {b->setWantsKeyboardFocus(false);b->setMouseClickGrabsKeyboardFocus(false);addAndMakeVisible(*b);}
        previous.onClick=[this]{invokeFootAction(SceneKeyMap::Previous);};
        next.onClick=[this]{invokeFootAction(SceneKeyMap::Next);};
        for(auto* label:{&libraryLabel,&slotLabel,&bankLabel,&footLabel,&prepLabel})
        {
            label->setFont(ToneLabUi::font(17.f,true));
            label->setColour(juce::Label::textColourId,ToneLabSkin::amber());
            label->setJustificationType(juce::Justification::centredLeft);
            label->setInterceptsMouseClicks(false,false);addAndMakeVisible(*label);
        }
        libraryLabel.setText(jp("音色ライブラリ"),juce::dontSendNotification);
        slotLabel.setComponentID("live-selected-slot-caption");
        bankLabel.setText(jp("7枠セット"),juce::dontSendNotification);
        footLabel.setText(jp("足元の操作"),juce::dontSendNotification);
        prepLabel.setText(jp("演奏準備"),juce::dontSendNotification);
        for(auto* b:{&save,&load,&live,&bind}){b->setWantsKeyboardFocus(false);addAndMakeVisible(*b);}
        live.setComponentID("live-mode");bind.setComponentID("live-key-assign");save.setComponentID("live-save");load.setComponentID("live-load");status.setComponentID("live-key-status");
        save.setButtonText(jp("現在の音を保存"));load.setButtonText(jp("編集へ読込"));live.setButtonText(jp("演奏モードへ"));bind.setButtonText(jp("キー割当"));
        save.onClick=[this]{saveSelected();};load.onClick=[this]{loadSelected();};live.onClick=[this]{toggleLive();};
        bind.setMouseClickGrabsKeyboardFocus(false);
        clearBinding.setComponentID("live-key-clear");clearBinding.setButtonText(jp("割当解除"));
        clearBinding.setWantsKeyboardFocus(false);clearBinding.setMouseClickGrabsKeyboardFocus(false);
        clearBinding.setTooltip(jp("選択したスイッチのキーだけを解除します。置換・入替にも使えます"));
        addAndMakeVisible(clearBinding);
        clearBinding.onClick=[this]
        {
            if(!assigning||!captureTarget||!storageOK)return;
            if(!store.setBinding(*captureTarget,Key{},file)){notify(jp("解除を保存できませんでした"));return;}
            notify(actionName(*captureTarget)+jp("のキーを解除しました"));
            captureTarget.reset();refresh();
        };
        bind.setTooltip(jp("キー割当 → 対象のスイッチをクリック → キーを押す。Escで中止"));
        bind.onClick=[this]
        {
            if(plugin.isLivePerformance()||!storageOK)return;
            if(assigning){cancelAssignment(jp("キー割当を終了しました"));return;}
            if(midiFoot)midiFoot->cancelLearn();
            assigning=true;captureTarget.reset();
            notify(jp("キーを変えるスイッチをクリックしてください（Escで終了）"));
            if(isShowing())grabKeyboardFocus();
            refresh();resized();
        };
        if(!store.load(file)){storageOK=false;notify(jp("保存データを読み込めません。元ファイルを保護するため保存を停止しました。"));}
        midiButton.setComponentID("live-midi-foot");midiButton.setButtonText("MIDI");
        midiButton.setTooltip(jp("USB MIDIフットコントローラーの機器選択・割当"));
        midiButton.setWantsKeyboardFocus(false);midiButton.setMouseClickGrabsKeyboardFocus(false);addAndMakeVisible(midiButton);
        midiFoot=std::make_unique<ToneLabMidiFoot::Controller>(file.withFileExtension(".midi-foot-v1.xml"),
            [this](const juce::String& text){notify(text);},[this](int action){dispatchMidiFoot(action);},
            [this]{return plugin.isLivePerformance();},juce::JUCEApplicationBase::isStandaloneApp());
        midiButton.onClick=[this]{cancelAssignment({});if(midiFoot)midiFoot->openMenu(*this,midiButton);};
        bankSave.setComponentID("live-bank-save");bankLoad.setComponentID("live-bank-load");
        bankSave.setButtonText(jp("一括保存"));bankLoad.setButtonText(jp("一括読込"));
        bankSave.setTooltip(jp("登録済みの7枠一式を名前付きファイルへ保存。元の枠は変更しません"));
        bankLoad.setTooltip(jp("保存した7枠一式を読み込む。既存のキー割当は維持します"));
        for(auto* b:{&bankSave,&bankLoad}){b->setWantsKeyboardFocus(false);addAndMakeVisible(*b);}
        bankSave.onClick=[this]{chooseBank(true);};bankLoad.onClick=[this]{chooseBank(false);};
        plugin.getPresetManager().addListener(this);rememberPresetBaseline();
        select(0);refresh();startTimerHz(12);
    }
    ~LiveScenePanel() override {stopTimer();plugin.getPresetManager().removeListener(this);}
    std::function<void(bool)> onModeChanged;
    std::function<void(const juce::String&)> onActiveChanged;
    void stepLiveSlot(int direction)
    {
        if(direction!=1&&direction!=-1)return;
        if(!plugin.isLivePerformance())
        {
            select((selected+direction+7)%7); // editing only changes the save target
            return;
        }
        // Use the same stored action/ready-mask semantics as the keyboard path,
        // including wrap and skipping empty slots.
        const auto action=direction>0?SceneKeyMap::Next:SceneKeyMap::Previous;
        auto destination=store.keys().resolveAction(action,selected,store.readyMask());
        if(destination)select(*destination);
    }
    void refreshFromEditor(){lastActive=-1;lastMode=!plugin.isLivePerformance();refresh();}
    juce::Rectangle<int> getToneDisplayBounds()const noexcept{return toneDisplayBounds;}
    juce::Rectangle<int> getPresetSelectorBounds()const noexcept{return presetSelectorBounds;}
    void requestResetTone()
    {
        if(plugin.isLivePerformance()||plugin.isMonitorArmed()){notify(jp("出力OFF・編集モードでリセットしてください"));return;}
        if(!resetState){notify(jp("先に音色を読み込んでください"));return;}
        auto safe=juce::Component::SafePointer<LiveScenePanel>(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle(jp("調整をリセット")).withMessage(jp("読み込んだ時点の設定に戻しますか？ 保存済みの音色と7枠は変更しません。"))
            .withButton(jp("リセット")).withButton(jp("キャンセル")).withAssociatedComponent(this),
            [safe](int r){if(r==1&&safe!=nullptr)safe->resetEditedTone();});
    }
    bool resetEditedTone()
    {
        if(plugin.isMonitorArmed()||plugin.isLivePerformance()||!resetState)return false;
        auto& c=plugin.getProcChain();
        if(!ProcessorChainStateHelper::validateProcChainState(resetState.get(),c.getProcStore())||!ToneLabScenes::applyGlobals(plugin.getVTS(),resetGlobals))return false;
        c.getStateHelper().loadProcChain(resetState.get(),StateManager::getPluginVersionFromXML(resetState.get()),true);
        plugin.getPresetManager().setIsDirty(loadedEditScene.isNotEmpty());
        notify(jp("読み込んだ時点の音色に戻しました"));refresh();return true;
    }
    bool exportBank(const juce::File& destination) const
    {return storageOK&&store.readyMask()!=0&&destination!=file&&store.save(destination);}
    bool importBank(const juce::File& source)
    {
        if(!storageOK||plugin.isLivePerformance()||plugin.isMonitorArmed()||source==file||!source.existsAsFile())return false;
        ToneLabScenes::SlotStore incoming;if(!incoming.load(source)||!incoming.readyMask())return false;
        auto& procStore=plugin.getProcChain().getProcStore();
        for(int i=0;i<7;++i)if(auto* state=incoming.slot(i).state.get())if(!ProcessorChainStateHelper::validateProcChainState(state,procStore))return false;
        // Retain the current keyboard and MIDI assignments (MIDI lives in a separate file).
        if(!incoming.copyBindingsFrom(store)||!incoming.save(file))return false;
        store=std::move(incoming);select(selected);notify(jp("7枠一式を読み込みました"));return true;
    }
    void paint(juce::Graphics& g)override
    {
        g.fillAll(juce::Colour(0xFF242426));
        if(plugin.isLivePerformance())return;
        g.setColour(ToneLabSkin::neutral().withAlpha(.44f));
        for(const auto& r:dividers)if(!r.isEmpty())g.fillRect(r);
    }
    void resized()override
    {
        auto a=getLocalBounds().reduced(6,3);auto bottom=a.removeFromBottom(juce::jlimit(0,114,a.getHeight()-(getHeight()>=200?(plugin.isLivePerformance()?81:125):(plugin.isLivePerformance()?69:101))));
        // All nine actual footswitches share a consistent row, including narrow windows.
        previous.setBounds(bottom.removeFromLeft(bottom.getWidth()/9).reduced(2));
        next.setBounds(bottom.removeFromRight(bottom.getWidth()/8).reduced(2));
        for(int i=0;i<7;++i)slots[size_t(i)].setBounds(bottom.removeFromLeft(bottom.getWidth()/(7-i)).reduced(2));
        auto hintRow=a.removeFromTop(20);
        hint.setBounds(hintRow.reduced(2));
        auto middle=a.removeFromTop(getHeight()>=200?40:28);int w=middle.getWidth();
        if(plugin.isLivePerformance())
        {
            spill.setBounds(middle.removeFromRight(w*17/100).reduced(2));
            live.setBounds(middle.removeFromRight(w*18/100).reduced(2));
            save.setBounds(middle.removeFromRight(w*23/100).reduced(2));
            presetSelectorBounds={};
            // Current tone occupies the former MIDI area; MIDI moves to its right,
            // before the unchanged Save/Return actions.
            midiButton.setBounds(middle.removeFromRight(juce::jmin(120,middle.getWidth())).reduced(2));
            toneDisplayBounds=middle.reduced(2);
            status.setBounds(a.reduced(2));return;
        }
        const bool wide=w>=850;
        const int gap=wide?8:2;
        auto library=middle.removeFromLeft(w*44/100);
        auto boundary=library.removeFromRight(gap);
        dividers[0]=boundary.withWidth(1).withCentre(boundary.getCentre()).reduced(0,3);
        if(wide)libraryLabel.setBounds(library.removeFromLeft(juce::jlimit(100,126,w*10/100)).reduced(3,0));
        else libraryLabel.setBounds({});
        presetSelectorBounds=library.reduced(2,1);
        middle.removeFromLeft(gap);
        // Keep the selected target separate from the editor's actual tone.
        const int titleWidth=wide?middle.getWidth()*43/100:middle.getWidth()*34/100;
        slotLabel.setBounds(middle.removeFromLeft(titleWidth).reduced(2,0));
        load.setBounds(middle.removeFromLeft(middle.getWidth()/2).reduced(2));
        save.setBounds(middle.reduced(2));
        toneDisplayBounds={};
        auto lower=a.removeFromTop(getHeight()>=200?39:27);w=lower.getWidth();
        auto group1=lower.removeFromLeft(w*34/100);
        auto split1=group1.removeFromRight(gap);dividers[1]=split1.withWidth(1).withCentre(split1.getCentre()).reduced(0,3);
        if(wide)bankLabel.setBounds(group1.removeFromLeft(juce::jlimit(84,100,w*8/100)).reduced(2,0));else bankLabel.setBounds({});
        bankLoad.setBounds(group1.removeFromLeft(group1.getWidth()/2).reduced(2));bankSave.setBounds(group1.reduced(2));
        lower.removeFromLeft(gap);
        auto group2=lower.removeFromLeft(w*32/100);
        auto split2=group2.removeFromRight(gap);dividers[2]=split2.withWidth(1).withCentre(split2.getCentre()).reduced(0,3);
        if(wide)footLabel.setBounds(group2.removeFromLeft(juce::jlimit(85,106,w*8/100)).reduced(2,0));else footLabel.setBounds({});
        const int midiWidth=juce::jmin(group2.getWidth(),juce::jmax(94,group2.getWidth()/2));
        midiButton.setBounds(group2.removeFromRight(midiWidth).reduced(2));
        if(assigning){bind.setBounds(group2.removeFromTop(group2.getHeight()/2).reduced(2,0));clearBinding.setBounds(group2.reduced(2,0));}
        else {bind.setBounds(group2.reduced(2));clearBinding.setBounds({});}
        lower.removeFromLeft(gap);
        if(wide)prepLabel.setBounds(lower.removeFromLeft(juce::jlimit(77,94,w*7/100)).reduced(2,0));else prepLabel.setBounds({});
        spill.setBounds(lower.removeFromLeft(lower.getWidth()/2).reduced(2));
        live.setBounds(lower.reduced(2));
        status.setBounds(a.reduced(2));repaint();
    }
    bool handleKey(const juce::KeyPress& press)
    {
        if(assigning&&press==juce::KeyPress::escapeKey){cancelAssignment(jp("キー割当を中止しました"));return true;}
        if(dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent())!=nullptr)return false;
        if(midiFoot&&midiFoot->isLearning()&&press==juce::KeyPress::escapeKey){midiFoot->cancelLearn();return true;}
        const auto k=key(press);
        if(assigning)
        {
            if(!captureTarget)return false;
            if(!press.isValid())return true;
            // Escape remains the cancel key. Reject duplicate bindings atomically.
            // Cmd/Win modifiers are not part of the format and must not be silently dropped.
            if(press.getModifiers().isCommandDown()&&!press.getModifiers().isCtrlDown())
            {notify(jp("この修飾キーは未対応です。別のキーを押してください"));return true;}
            if(!storageOK||!store.setBinding(*captureTarget,k,file))
            {
                notify(jp("重複または保存不可：別のキーを押してください（Escで中止）"));
                return true;
            }
            const auto saved=actionName(*captureTarget)+jp("：")+bindingText(*captureTarget);
            captureTarget.reset();
            notify(saved+jp(" を保存。次のスイッチを選択、または完了"));
            refresh();return true;
        }
        if(!plugin.isLivePerformance())return false;
        if(lastKey&&*lastKey==k&&juce::KeyPress::isKeyCurrentlyDown(k.code))return true;
        auto next=store.keys().resolve(k,selected,store.readyMask(),true,false,false);
        if(!next)
        {
            // A mapped key must not accidentally activate another button when no slot is available.
            for(int i=0;i<SceneKeyMap::Count;++i)if(store.keys().getBinding(Action(i))==k)
            {notify(jp("切替先がありません。ライブ枠を2つ以上保存してください"));return true;}
            return false;
        }
        lastKey=k;select(*next);return true;
    }
    bool keyPressed(const juce::KeyPress& press) override{return handleKey(press);}
    bool keyStateChanged(bool isKeyDown) override { if(!isKeyDown&&lastKey&&!juce::KeyPress::isKeyCurrentlyDown(lastKey->code))lastKey.reset();return false; }
private:
    static Key key(const juce::KeyPress& p)
    {
        auto m=p.getModifiers();return {p.getKeyCode(),uint8_t((m.isShiftDown()?SceneKeyMap::Shift:0)|(m.isCtrlDown()?SceneKeyMap::Control:0)|(m.isAltDown()?SceneKeyMap::Alt:0))};
    }
    void notify(const juce::String& s){status.setText(s,juce::dontSendNotification);status.setTooltip(s);}
    static juce::String actionName(Action a)
    {
        if(a==SceneKeyMap::Previous)return jp("前へ");
        if(a==SceneKeyMap::Next)return jp("次へ");
        return jp("セット ")+juce::String(int(a)+1);
    }
    juce::String bindingText(Action a)const
    {
        auto k=store.keys().getBinding(a);
        if(k.code==0)return jp("未設定");
        juce::String mods;
        if(k.modifiers&SceneKeyMap::Control)mods+="Ctrl+";
        if(k.modifiers&SceneKeyMap::Shift)mods+="Shift+";
        if(k.modifiers&SceneKeyMap::Alt)mods+="Alt+";
        if(k.code==' ')return mods+"Space";
        if(k.code==juce::KeyPress::leftKey)return mods+jp("←");
        if(k.code==juce::KeyPress::rightKey)return mods+jp("→");
        if(k.code==juce::KeyPress::upKey)return mods+jp("↑");
        if(k.code==juce::KeyPress::downKey)return mods+jp("↓");
        return mods+juce::KeyPress(k.code,{},0).getTextDescription();
    }
    void cancelAssignment(const juce::String& message)
    {
        const bool was=assigning;
        assigning=false;captureTarget.reset();
        if(message.isNotEmpty())notify(message);
        if(was){refresh();resized();}
    }
    void invokeFootAction(Action action)
    {
        if(assigning)
        {
            captureTarget=action;
            notify(actionName(action)+jp("：新しいキーを押す（Escで中止）"));
            if(isShowing())grabKeyboardFocus();
            refresh();return;
        }
        if(action==SceneKeyMap::Previous){stepLiveSlot(-1);return;}
        if(action==SceneKeyMap::Next){stepLiveSlot(1);return;}
        select(int(action));
    }
    void dispatchMidiFoot(int action)
    {
        if(!plugin.isLivePerformance()||assigning)return;
        if(action>=0&&action<7){if(store.readyMask()&(1u<<action))select(action);}
        else if(action==7)stepLiveSlot(1);
        else if(action==8)stepLiveSlot(-1);
    }
    void select(int i)
    {
        if(i<0||i>=7)return;
        if(plugin.isLivePerformance())
        {
            if(!plugin.requestLiveSlot(i))return;
            selected=i;if(isShowing())grabKeyboardFocus();
        }
        else
        {
            selected=i;
        }
        refresh();
    }
    void saveSelected()
    {
        if(!storageOK)return;
        if(plugin.isLivePerformance()&&plugin.isMonitorArmed()){notify(jp("出力をOFFにしてから調整済みの音を保存してください"));return;}
        const auto index=selected;
        const bool playing=plugin.isLivePerformance();
        const auto snapshot=playing?plugin.getLiveControlSnapshot():ToneLabLiveControls::Snapshot{};
        if(playing&&snapshot.slot!=index){notify(jp("セット切替完了後に保存してください"));return;}
        auto safe=juce::Component::SafePointer<LiveScenePanel>(this);
        const auto& old=store.slot(index);
        if(playing)
        {
            const auto text=old.name;
            if(text.isEmpty())return;
            juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
                .withTitle(jp("ライブ枠の上書き")).withMessage(jp("この枠を現在のエフェクトと音量設定で置き換えますか？"))
                .withButton(jp("保存")).withButton(jp("キャンセル")).withAssociatedComponent(this),
                [safe,index,text,generation=snapshot.generation](int result){if(result==1&&safe!=nullptr)safe->saveSlot(index,text,true,generation);});
            return;
        }
        // The dialog owns the name field; selecting a target never changes stored data.
        auto suggested=old.state?old.name:currentEditTone();
        if(suggested.isEmpty())suggested=jp("セット ")+juce::String(index+1);
        auto* dialog=new juce::AlertWindow(jp("枠")+slotNumber(index)+jp("に保存"),
            old.state?jp("現在の音色でこの枠を上書きします。名前を確認してください。"):jp("この音色に名前をつけて保存します。"),
            juce::MessageBoxIconType::NoIcon,this);
        dialog->addTextEditor("scene-name",suggested,jp("保存する音色名"));
        if(auto* field=dialog->getTextEditor("scene-name")){
            field->setFont(ToneLabUi::font(16.f));field->setInputRestrictions(40);
            field->setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff191815));
            field->setColour(juce::TextEditor::textColourId,juce::Colour(0xffefe8dc));
            field->setColour(juce::TextEditor::outlineColourId,juce::Colour(0xff625649));
            field->setColour(juce::TextEditor::focusedOutlineColourId,juce::Colour(0xffbba071));
        }
        dialog->addButton(jp("保存"),1,juce::KeyPress(juce::KeyPress::returnKey));
        dialog->addButton(jp("キャンセル"),0,juce::KeyPress(juce::KeyPress::escapeKey));
        auto dialogSafe=juce::Component::SafePointer<juce::AlertWindow>(dialog);
        dialog->enterModalState(true,juce::ModalCallbackFunction::create([safe,dialogSafe,index](int result)
        {
            if(result!=1||safe==nullptr||dialogSafe==nullptr)return;
            auto text=dialogSafe->getTextEditorContents("scene-name").trim();
            if(text.isEmpty()){safe->notify(jp("名前が空のため保存しませんでした"));return;}
            safe->saveSlot(index,text,false,0);
        }),true);
    }
    static juce::String slotNumber(int i){return juce::String(i+1).paddedLeft('0',2);}
    juce::String currentEditTone()const
    {
        auto& presets=plugin.getPresetManager();auto* current=presets.getCurrentPreset();
        return loadedEditScene.isNotEmpty()&&current==loadedFromPreset&&presets.getIsDirty()?loadedEditScene:
            current!=nullptr?current->getName():juce::String{};
    }
    void saveSlot(int index,const juce::String& text,bool playing,uint64_t generation)
    {
        if(!storageOK||playing!=plugin.isLivePerformance())return;
        ToneLabScenes::GlobalValues g{};
        std::unique_ptr<juce::XmlElement> x;
        if(playing)
        {
            if(!plugin.captureLiveSlotState(generation,index,x,g)){notify(jp("出力停止と現在のセットを確認してください"));return;}
        }
        else
        {
            if(!ToneLabScenes::captureGlobals(plugin.getVTS(),g)){notify(jp("共通設定を取得できません"));return;}
            x=plugin.getProcChain().getStateHelper().saveProcChain(true);StateManager::setCurrentPluginVersionInXML(x.get());
        }
        if(!store.storeSlot(index,text,std::move(x),g,file)){notify(jp("保存に失敗しました。以前の枠は保持しています"));return;}
        notify(jp("ライブ枠を保存しました"));refresh();
    }
    void loadSelected()
    {
        if(plugin.isLivePerformance()||plugin.isMonitorArmed()){notify(jp("出力を停止してから読み込んでください"));return;}
        const auto& s=store.slot(selected);if(!s.state)return;
        auto& c=plugin.getProcChain();
        if(!ProcessorChainStateHelper::validateProcChainState(s.state.get(),c.getProcStore())){notify(jp("無効なセットです"));return;}
        if(!ToneLabScenes::applyGlobals(plugin.getVTS(),s.globals)){notify(jp("音量設定が無効です"));return;}
        c.getStateHelper().loadProcChain(s.state.get(),StateManager::getPluginVersionFromXML(s.state.get()),true);
        plugin.getPresetManager().setIsDirty(true);
        loadedEditScene=s.name;loadedFromPreset=plugin.getPresetManager().getCurrentPreset();
        resetState=std::make_unique<juce::XmlElement>(*s.state);resetGlobals=s.globals;
        notify(jp("編集画面へ読み込みました"));refresh();
    }
    void toggleLive()
    {
        cancelAssignment({});
        if(midiFoot)midiFoot->cancelLearn();
        if(plugin.isMonitorArmed()){notify(jp("安全のため、出力を停止してから切り替えてください"));return;}
        if(plugin.isLivePerformance())
        {
            plugin.endLivePerformance();notify(jp("編集モード。元の編集内容は保持されています"));
        }
        else
        {
            if(!storageOK||!store.readyMask()){notify(jp("まず現在の音を1枠以上に保存してください"));return;}
            std::array<const juce::XmlElement*,7> states{};std::array<ToneLabScenes::GlobalValues,7> g{};
            for(int i=0;i<7;++i){states[size_t(i)]=store.slot(i).state.get();g[size_t(i)]=store.slot(i).globals;}
            if(!plugin.beginLivePerformance(states,g)){notify(jp("演奏準備に失敗。外部VST3（試験）は7枠未対応です。各枠のオーバーサンプリング設定も確認してください"));return;}
            if(!(store.readyMask()&(1u<<selected)))selected=plugin.getLiveSlot();
            plugin.requestLiveSlot(selected);notify(jp("準備完了。出力ONで演奏開始"));if(isShowing())grabKeyboardFocus();
        }
        refresh();
    }
    void refresh()
    {
        const bool now=plugin.isLivePerformance();
        spill.setEnabled(true);
        spill.setToggleState(plugin.getLiveSpillover(),juce::dontSendNotification);
        spill.setButtonText(plugin.getLiveSpillover()?jp("残音保持：ON"):jp("残音保持：OFF"));
        spill.setTooltip(now?jp("演奏中は固定。出力OFF → 編集に戻って設定"):jp("次の演奏モードで前の音色の残響を保持するか設定します"));
        bankSave.setVisible(!now);bankLoad.setVisible(!now);
        bankSave.setEnabled(!now&&storageOK&&store.readyMask()!=0);bankLoad.setEnabled(!now&&storageOK&&!plugin.isMonitorArmed());
        if(now!=lastMode){lastMode=now;if(onModeChanged)onModeChanged(now);resized();}
        if(now){assigning=false;captureTarget.reset();}
        save.setEnabled(!assigning&&storageOK);
        load.setEnabled(!now&&!assigning&&store.slot(selected).state!=nullptr);bind.setEnabled(!now&&storageOK);
        for(auto* label:{&libraryLabel,&slotLabel,&bankLabel,&footLabel,&prepLabel})label->setVisible(!now);
        load.setVisible(!now);bind.setVisible(!now);
        const auto& target=store.slot(selected);
        slotLabel.setText(jp("選択中の枠 ")+slotNumber(selected)+"  "+(target.state?target.name:jp("空")),juce::dontSendNotification);
        slotLabel.setTooltip(slotLabel.getText());
        load.setButtonText(jp("枠")+slotNumber(selected)+jp("を編集に読込"));
        clearBinding.setVisible(!now&&assigning);clearBinding.setEnabled(assigning&&captureTarget.has_value()&&storageOK);
        bind.setButtonText(assigning?jp("キー割当：完了"):jp("キー割当"));
        bind.setColour(juce::TextButton::buttonColourId,assigning?juce::Colour(0xFF387D81):juce::Colour(0xFF363437));
        if(midiFoot)
        {
            midiFoot->setPerformanceMode(now);
            midiButton.setEnabled(!now&&midiFoot->hasSettings());
            const auto label=midiFoot->isLearning()?jp("MIDI 学習中"):midiFoot->isConnected()?jp("MIDI 接続済"):now?jp("MIDI 未接続"):jp("MIDI 設定");
            if(midiButton.getButtonText()!=label)midiButton.setButtonText(label);
        }
        save.setButtonText(now?juce::String(selected+1)+jp("番に今の音を保存"):jp("今の音色を枠")+slotNumber(selected)+jp("に保存"));
        save.setColour(juce::TextButton::buttonColourId,juce::Colour(0xFFE9AF64));save.setColour(juce::TextButton::textColourOffId,juce::Colour(0xFF181511));
        live.setButtonText(now?jp("編集に戻る"):jp("演奏モードへ"));
        live.setTooltip(now?jp("出力OFF後、エフェクト編集に戻ります"):jp("登録した音色を事前読込し、7枠を素早く切替できる演奏状態にします。出力OFFで開始"));
        const auto ready=std::popcount(store.readyMask());
        hint.setText(assigning?jp("キー割当中：下の枠・前へ・次へを選択 → キー入力 → 完了（Escで終了）"):now?(plugin.liveSpilloverFailed()?jp("切替準備に失敗した枠あり：演奏停止後に演奏モードを再開始してください")
            :plugin.liveSpilloverPending()?jp("切替準備中：前の残響を安全に処理しています"):jp("演奏中：登録済みの枠だけ切替可能"))
            :ready==0?jp("音色を選ぶ → 下の枠を選択 → 現在の音を保存（2枠以上で切替）")
            :ready==1?jp("1枠保存済み：別の音色をもう1枠保存すると切替できます")
            :jp("登録済み ")+juce::String(ready)+jp(" 枠：出力OFF → 演奏モードへ → 出力ON"),juce::dontSendNotification);
        const auto active=now?plugin.getLiveSlot():selected;
        if(now&&active>=0&&active<7&&active!=lastActive)
        {
            lastActive=active;if(onActiveChanged)onActiveChanged(juce::String(active+1)+": "+store.slot(active).name);
        }
        if(!now)
        {
            lastActive=-1;
            auto& presets=plugin.getPresetManager();const auto* current=presets.getCurrentPreset();
            if(current!=loadedFromPreset||!presets.getIsDirty())loadedEditScene={};
            auto tone=loadedEditScene.isNotEmpty()?loadedEditScene:current!=nullptr?current->getName():jp("未選択");
            if(presets.getIsDirty())tone+=" *";
            if(onActiveChanged)onActiveChanged(tone);
        }
        for(int i=0;i<7;++i)
        {
            const auto& s=store.slot(i);auto& b=slots[size_t(i)];const auto action=Action(i);
            b.setLabels(juce::String(i+1).paddedLeft('0',2),s.state?s.name:jp("空"),bindingText(action));
            b.setTooltip(actionName(action)+jp("：")+bindingText(action)+jp(" ／ 編集時は保存枠の選択、演奏中は音色切替"));
            b.setEnabled(!now||s.state!=nullptr);b.setSceneState(i==active,s.state!=nullptr,captureTarget==action);
        }
        for(auto a:{SceneKeyMap::Previous,SceneKeyMap::Next})
        {
            auto& b=a==SceneKeyMap::Previous?previous:next;
            b.setLabels(actionName(a),jp("切替"),bindingText(a));
            b.setTooltip(actionName(a)+jp("：")+bindingText(a)+jp(" ／ 演奏時は空枠を飛ばす"));
            b.setEnabled(!now||ready>1);b.setSceneState(false,true,captureTarget==a);
        }
    }
    void timerCallback()override
    {
        plugin.serviceLiveSpillover();
        if(lastKey&&!juce::KeyPress::isKeyCurrentlyDown(lastKey->code))lastKey.reset();
        refresh();
    }
    void rememberPresetBaseline()
    {
        auto& pm=plugin.getPresetManager();auto* current=pm.getCurrentPreset();
        if(current==nullptr||current->getState()==nullptr)return;
        resetState=std::make_unique<juce::XmlElement>(*current->getState());
        ToneLabScenes::captureGlobals(plugin.getVTS(),resetGlobals);
        loadedEditScene={};loadedFromPreset=current;
    }
    void selectedPresetChanged() override {rememberPresetBaseline();}
    void chooseBank(bool saving)
    {
        if(plugin.isLivePerformance()||!storageOK||(!saving&&plugin.isMonitorArmed()))return;
        auto folder=file.getSiblingFile("Banks");if(!folder.createDirectory().wasOk()){notify(jp("保存場所を作れません"));return;}
        bankChooser=std::make_unique<juce::FileChooser>(saving?jp("7枠一式に名前を付けて保存"):jp("7枠一式を読み込み"),folder,"*.tonelab-bank.xml",true,false,this);
        auto safe=juce::Component::SafePointer<LiveScenePanel>(this);
        bankChooser->launchAsync(saving?(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting):(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles),
            [safe,saving](const juce::FileChooser& fc){if(safe==nullptr||fc.getResults().isEmpty())return;auto chosen=fc.getResult();
                if(saving){if(!chosen.getFileName().endsWithIgnoreCase(".tonelab-bank.xml"))chosen=chosen.getSiblingFile(chosen.getFileName()+".tonelab-bank.xml");
                    if(chosen.existsAsFile()) {auto s=safe;juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(jp("同名ファイルの上書き")).withMessage(jp("この7枠ファイルを上書きしますか？")).withButton(jp("保存")).withButton(jp("キャンセル")).withAssociatedComponent(s.getComponent()),[s,chosen](int r){if(r==1&&s!=nullptr)s->notify(s->exportBank(chosen)?jp("7枠一式を保存しました"):jp("保存できませんでした"));});}
                    else safe->notify(safe->exportBank(chosen)?jp("7枠一式を保存しました"):jp("保存できませんでした"));return;}
                juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(jp("7枠まとめて読込")).withMessage(jp("現在の7枠を読み込んだ一式に置き換えます。先に必要な一式を保存してください。" )).withButton(jp("読込")).withButton(jp("キャンセル")).withAssociatedComponent(safe.getComponent()),[safe,chosen](int r){if(r==1&&safe!=nullptr&&!safe->importBank(chosen))safe->notify(jp("読み込めませんでした。現在の7枠は保持しています"));});});
    }
    juce::TextButton spill,bankSave,bankLoad;
    std::unique_ptr<juce::FileChooser> bankChooser;
    std::unique_ptr<juce::XmlElement> resetState;
    ToneLabScenes::GlobalValues resetGlobals{};
    BYOD& plugin;juce::File file;ToneLabScenes::SlotStore store;
    std::array<SlotButton,7> slots;SlotButton previous,next;juce::TextButton save,load,live,bind,clearBinding;juce::Label status,hint;
    juce::Label libraryLabel,slotLabel,bankLabel,footLabel,prepLabel;
    std::array<juce::Rectangle<int>,3> dividers{};
    int selected=0,lastActive=-1;bool storageOK=true,lastMode=false,assigning=false;std::optional<Action> captureTarget;std::optional<Key> lastKey;
    juce::TextButton midiButton;
    juce::Rectangle<int> toneDisplayBounds,presetSelectorBounds;
    juce::String loadedEditScene;
    const chowdsp::Preset* loadedFromPreset=nullptr;
    std::unique_ptr<ToneLabMidiFoot::Controller> midiFoot;
};
