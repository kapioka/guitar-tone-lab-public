// Right-hand quick inspector for the ordinary editable graph.
// A safe component pointer, not an APVTS reference, survives selection and graph changes.
#pragma once
#include "gui/LiveQuickControlPanel.h"
#include "gui/pedalboard/editors/ProcessorEditor.h"
#include "processors/chain/ProcessorChainActionHelper.h"

class EditQuickInspector final : public juce::Component,private juce::Timer
{
    using Control=LiveQuickControlPanel::Control;
public:
    explicit EditQuickInspector(BYOD& p):plugin(p)
    {
        setLookAndFeel(&look);
        title.setFont(ToneLabUi::font(15.f,true));title.setColour(juce::Label::textColourId,ToneLabHardware::ivory());
        title.setText(juce::String::fromUTF8("選択中のエフェクト"),juce::dontSendNotification);addAndMakeVisible(title);
        name.setFont(ToneLabUi::font(19.f,true));name.setColour(juce::Label::textColourId,ToneLabHardware::ivory());addAndMakeVisible(name);
        name.setText(juce::String::fromUTF8("ペダルを選択"),juce::dontSendNotification);power.setEnabled(false);
        addAndMakeVisible(power);power.setMouseClickGrabsKeyboardFocus(false);
        ToneLabSkin::markRaisedControl(power);
        power.onClick=[this]
        {
            auto* proc=getSelected();if(proc==nullptr)return;
            if(auto* p=proc->getVTS().getParameter("on_off"))
            {
                p->setValueNotifyingHost(p->getValue()>0.5f?0.f:1.f);
                plugin.getPresetManager().setIsDirty(true);
            }
        };
        routeToggle.setComponentID("internal-loop-section");
        routeToggle.setButtonText(juce::String::fromUTF8("SEND / RETURN 配線・端子"));
        routeToggle.onClick=[this]{routingOpen=!routingOpen;layout();scroll.setViewPosition(0,0);};
        addAndMakeVisible(routeToggle);
        loopExpand.setButtonText(juce::String::fromUTF8("内部配線を表示"));
        loopExpand.setComponentID("internal-loop-expand");
        body.addAndMakeVisible(loopExpand);
        addPorts.setButtonText(juce::String::fromUTF8("旧式の分岐を修復"));
        addPorts.setComponentID("internal-loop-add-ports");
        body.addAndMakeVisible(addPorts);
        addPorts.onClick=[this]
        {
            if(plugin.isMonitorArmed()||plugin.isLivePerformance())return;
            auto* source=getSelected();if(source==nullptr)return;
            auto& c=plugin.getProcChain();
            auto* wet=legacyDanglingEffect();
            auto result=wet!=nullptr?c.getActionHelper().createParallelLoop(wet,true):std::optional<ProcessorChainActionHelper::ParallelLoopResult>{};
            if(!result){lastLoopMessage=juce::String::fromUTF8("接続先を1本にするか、対象エフェクトを選択してください");refresh();return;}
            plugin.getPresetManager().setIsDirty(true);
            if(onLoopCreated)onLoopCreated(source,result->send,result->mixer);
            lastLoopMessage=juce::String::fromUTF8("端子追加完了。SEND→エフェクト→RETURNの順に配線。");
            refresh();
        };
        loopExpand.onClick=[this]
        {
            internalExpanded=!internalExpanded;
            loopExpand.setButtonText(juce::String::fromUTF8(internalExpanded?"端子をペダルにまとめる":"内部配線を表示"));
            if(onExpandLoop)onExpandLoop(internalExpanded);
        };
        levels.setButtonText(juce::String::fromUTF8("SEND / DRY / WET 調整"));
        levels.setComponentID("internal-loop-levels");body.addAndMakeVisible(levels);
        levels.onClick=[this]
        {
            const auto group=selectedGroup();if(!group)return;
            juce::PopupMenu menu;
            menu.addItem(1,juce::String::fromUTF8("SEND（送りレベル）"));
            menu.addItem(2,juce::String::fromUTF8("DRY（原音）/ WET（戻り）"));
            menu.addItem(3,juce::String::fromUTF8("元のペダルの調整"));
            menu.setLookAndFeel(&look);
            auto safe=juce::Component::SafePointer<EditQuickInspector>(this);
            auto source=group->source->getEditor(),send=group->send->getEditor(),mix=group->mixer->getEditor();
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&levels),[safe,source,send,mix](int result)
            {
                if(safe==nullptr||result<1||result>3)return;
                auto* editor=(result==1?send:result==2?mix:source).getComponent();
                if(editor!=nullptr){safe->routingOpen=false;safe->select(editor);safe->layout();safe->scroll.setViewPosition(0,0);}
            });
        };
        loopHint.setComponentID("internal-loop-hint");
        loopHint.setFont(ToneLabUi::font(12.f));loopHint.setColour(juce::Label::textColourId,juce::Colour(0xFFF2E6D2));
        loopHint.setJustificationType(juce::Justification::topLeft);
        loopHint.setMinimumHorizontalScale(1.f);
        body.addAndMakeVisible(loopHint);
        addAndMakeVisible(scroll);scroll.setViewedComponent(&body,false);scroll.setScrollBarsShown(true,false);
        setComponentID("edit-quick-inspector");
    }
    ~EditQuickInspector()override{stopTimer();scroll.setViewedComponent(nullptr);setLookAndFeel(nullptr);}
    std::function<void(BaseProcessor*,BaseProcessor*,BaseProcessor*)> onLoopCreated;
    std::function<void(bool)> onExpandLoop;
    void showRoutingNotice(const juce::String& message)
    {
        routingOpen=true;
        // A safety guard is live state, never a stale persisted notice after OFF.
        lastLoopMessage=plugin.isMonitorArmed()||plugin.isLivePerformance()?juce::String{}:message;
        layout();scroll.setViewPosition(0,0);refresh();
    }
    void setEditingVisible(bool enabled)
    {
        stopTimer();setVisible(enabled);
        if(enabled){refresh();startTimerHz(12);}
    }
    void select(ProcessorEditor* editor)
    {
        if(editor==selected.getComponent())return;
        selected=editor;lastLoopMessage={};rebuild();
    }
    void paint(juce::Graphics& g)override
    {
        auto a=getLocalBounds().toFloat().reduced(2.f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF28251F),a.getX(),a.getY(),juce::Colour(0xFF151410),a.getRight(),a.getBottom(),false));
        g.fillRoundedRectangle(a,8.f);g.setColour(juce::Colour(0xFF7A6A4D));g.drawRoundedRectangle(a,8.f,1.f);
    }
    void resized()override
    {
        auto a=getLocalBounds().reduced(9);title.setBounds(a.removeFromTop(23));name.setBounds(a.removeFromTop(31));
        power.setBounds(a.removeFromTop(28).reduced(1));
        routeToggle.setBounds(a.removeFromTop(32).reduced(1));
        scroll.setBounds(a);layout();
    }
private:
    BaseProcessor* getSelected()
    {
        auto* editor=selected.getComponent();
        if(editor==nullptr)return nullptr;
        auto* proc=editor->getProcPtr();
        return plugin.getProcChain().getProcessors().contains(proc)?proc:nullptr;
    }
    BaseProcessor* legacyDanglingEffect()
    {
        auto* chosen=getSelected();if(chosen==nullptr)return nullptr;
        auto& c=plugin.getProcChain();
        BaseProcessor* result=nullptr;int count=0;
        auto check=[&](BaseProcessor* p)
        {
            ConnectionInfo incoming{};bool open=false;
            if(ToneLabRouting::eligible(c,p,&incoming,nullptr,&open)&&open&&(incoming.startProc==chosen||p==chosen))
                {result=p;++count;}
        };
        check(chosen);
        if(chosen->getNumOutputs()>0)
            for(int n=0;n<chosen->getNumOutputConnections(0);++n)
                check(chosen->getOutputConnection(0,n).endProc);
        return count==1?result:nullptr;
    }
    std::optional<ToneLabRouting::PortGroup> selectedGroup()
    {
        auto* p=getSelected();
        for(const auto& group:ToneLabRouting::portGroups(plugin.getProcChain()))
            if(p==group.source||p==group.send||p==group.mixer)return group;
        return std::nullopt;
    }
    void timerCallback()override{refresh();}
    void refresh()
    {
        auto* proc=getSelected();
        const bool editable=!plugin.isMonitorArmed()&&!plugin.isLivePerformance();
        loopExpand.setEnabled(!ToneLabRouting::portGroups(plugin.getProcChain()).empty());
        const bool canRepair=legacyDanglingEffect()!=nullptr;
        addPorts.setEnabled(editable&&canRepair);const bool grouped=selectedGroup().has_value();levels.setEnabled(grouped);
        if(showLegacyRepair!=canRepair||showGroupControls!=grouped){showLegacyRepair=canRepair;showGroupControls=grouped;layout();}
        juce::String hint;
        if(!editable)hint=juce::String::fromUTF8("出力をOFFにすると配線を変更できます");
        else if(lastLoopMessage.isNotEmpty())hint=lastLoopMessage;
        else if(selectedGroup())hint=juce::String::fromUTF8("SEND → 分岐エフェクト → RETURN。OUTは原音と戻りの合流。");
        else if(ToneLabRouting::canCreateSourcePorts(plugin.getProcChain(),proc))hint=juce::String::fromUTF8("SENDから空き入力へドラッグ。分岐出力はRETURNへ。未使用端子は無効。");
        else if(canRepair)hint=juce::String::fromUTF8("分岐出力をRETURNへ接続。旧式の分岐を自動修復できます。");
        else hint=juce::String::fromUTF8("複数の出力・非音声端子・複数分岐は個別配線が必要です。");
        if(selectedGroup().has_value())hint+=juce::String::fromUTF8("\nWETのみなら分岐側のMIXを100%へ（任意）。");
        loopHint.setText(hint,juce::dontSendNotification);
        if(proc==nullptr)
        {
            // Processor removal destroys its editor and invalidates this safe pointer.
            if(!controls.isEmpty())rebuild();
            for(auto* p:plugin.getProcChain().getProcessors())if(p->getEditor()!=nullptr){select(p->getEditor().getComponent());break;}
            return;
        }
        if(auto* p=proc->getVTS().getParameter("on_off"))
        {
            const bool on=p->getValue()>0.5f;
            power.setButtonText(on?"ON":"OFF");
            power.setToggleState(on,juce::dontSendNotification);
            power.setColour(juce::TextButton::buttonColourId,juce::Colour(0xFF333336));
            power.setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xFFE9B34C));
            power.setColour(juce::TextButton::textColourOffId,juce::Colour(0xFFD1CAC2));
            power.setColour(juce::TextButton::textColourOnId,juce::Colour(0xFFFFE1A2));
        }
        for(auto* control:controls)
            if(auto* p=proc->getVTS().getParameter(control->id))
            {
                if(!control->slider.isMouseButtonDown())control->slider.setValue(p->convertFrom0to1(p->getValue()),juce::dontSendNotification);
                control->caption.setTooltip(p->getText(p->getValue(),64));
            }
    }
    void rebuild()
    {
        controls.clear();
        auto* proc=getSelected();
        if(proc==nullptr)
        {
            name.setText(juce::String::fromUTF8("ペダルを選択"),juce::dontSendNotification);power.setEnabled(false);layout();return;
        }
        name.setText(ToneLabUi::processor(proc->getName()),juce::dontSendNotification);power.setEnabled(true);
        const auto index=plugin.getProcChain().getProcessors().indexOf(proc);
        auto current=ToneLabLiveControls::snapshot(plugin.getProcChain(),0,-1);
        const auto portGroup=selectedGroup();
        if(portGroup&&proc==portGroup->mixer)name.setText(juce::String::fromUTF8("DRY / WET ミキサー"),juce::dontSendNotification);
        if(portGroup&&proc==portGroup->send)name.setText(juce::String::fromUTF8("SEND レベル"),juce::dontSendNotification);
        for(const auto& l:current.routing.loops)
        {
            if(index==l.mixer)name.setText(juce::String::fromUTF8("DRY / WET ミキサー"),juce::dontSendNotification);
            if(index==l.send&&proc->getName()=="Clean Gain")name.setText(juce::String::fromUTF8("SEND レベル"),juce::dontSendNotification);
        }
        for(const auto& pedal:current.pedals)if(pedal.index==index)
            for(const auto& param:pedal.parameters)if(!param.power)
            {
                auto* control=controls.add(new Control(param,true));body.addAndMakeVisible(control);
                for(const auto& l:current.routing.loops)
                {
                    juce::String title;
                    if(index==l.mixer&&param.id=="gain0")title=juce::String::fromUTF8("DRY 原音");
                    if(index==l.mixer&&param.id=="gain1")title=juce::String::fromUTF8("WET / RETURN 戻り");
                    if(index==l.send&&proc->getName()=="Clean Gain"&&param.id=="gain")title=juce::String::fromUTF8("SEND レベル");
                    if(title.isNotEmpty()){control->caption.setText(title,juce::dontSendNotification);control->slider.setName(title);}
                }
                if(portGroup)
                {
                    juce::String label;
                    if(proc==portGroup->mixer&&param.id=="gain0")label=juce::String::fromUTF8("DRY 原音");
                    if(proc==portGroup->mixer&&param.id=="gain1")label=juce::String::fromUTF8("WET / RETURN 戻り");
                    if(proc==portGroup->send&&param.id=="gain")label=juce::String::fromUTF8("SEND レベル");
                    if(label.isNotEmpty()){control->caption.setText(label,juce::dontSendNotification);control->slider.setName(label);}
                }
                const auto safe=selected;const auto id=param.id;
                control->slider.setTextValueSuffix({});
                control->slider.textFromValueFunction=[safe,id](double value)
                {
                    if(auto* editor=safe.getComponent())if(auto* p=editor->getProcPtr()->getVTS().getParameter(id))
                        return ToneLabLiveControls::textForPhysical(*p,float(value));
                    return juce::String(value,2);
                };
                control->slider.valueFromTextFunction=[safe,id,control](const juce::String& text)
                {
                    if(auto* editor=safe.getComponent())if(auto* p=editor->getProcPtr()->getVTS().getParameter(id))
                        return double(ToneLabLiveControls::physicalForText(*p,text).value_or(float(control->slider.getValue())));
                    return control->slider.getValue();
                };
                control->slider.updateText();
                control->slider.onValueChange=[this,safe,id,control]
                {
                    auto* editor=safe.getComponent();if(editor==nullptr||editor!=selected.getComponent())return;
                    auto* p=editor->getProcPtr();auto& chain=plugin.getProcChain();
                    const auto idx=chain.getProcessors().indexOf(p);if(idx<0)return;
                    if(ToneLabLiveControls::setPhysical(chain,idx,p->getName(),id,float(control->slider.getValue())))
                        plugin.getPresetManager().setIsDirty(true);
                };
            }
        layout();refresh();
    }
    void layout()
    {
        const int w=juce::jmax(1,scroll.getWidth()-17);
        int y=0;
        routeToggle.setButtonText(juce::String::fromUTF8(routingOpen?"配線・端子を閉じる":"SEND / RETURN 配線・端子"));
        auto row=[&](juce::Component& component,int height)
        {component.setVisible(routingOpen);if(routingOpen){component.setBounds(1,y,w-2,height-2);y+=height;}};
        // The route tools and parameter sliders share one scroll area; no controls
        // disappear when the enlarged footer reduces the edit viewport.
        // The jacks are the primary operation. No default create button.
        if(showLegacyRepair)row(addPorts,35);else addPorts.setVisible(false);
        row(loopHint,70);
        if(selectedGroup()){row(levels,34);row(loopExpand,31);}
        else {levels.setVisible(false);loopExpand.setVisible(false);}
        body.setSize(w,juce::jmax(scroll.getHeight(),y+controls.size()*62));
        for(int i=0;i<controls.size();++i)controls[i]->setBounds(0,y+i*62,w,62);
    }
    BYOD& plugin;
    ToneLabHardware::Look look;
    juce::Component::SafePointer<ProcessorEditor> selected;
    juce::Label title,name,loopHint;juce::TextButton power,loopExpand,addPorts,routeToggle,levels;
    bool routingOpen=false,showLegacyRepair=false,showGroupControls=false;
    bool internalExpanded=false;
    juce::String lastLoopMessage;
    juce::Viewport scroll;juce::Component body;
    juce::OwnedArray<Control> controls;
};
