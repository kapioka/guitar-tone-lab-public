#pragma once
#include "BYOD.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/pedalboard/editors/ProcessorEditor.h"
#include "live/EffectPresetStore.h"

namespace ToneLabEffectMenu
{
inline juce::String jp(const char* s){return juce::String::fromUTF8(s);}
using Safe=juce::Component::SafePointer<ProcessorEditor>;
inline BYOD* owner(ProcessorEditor& editor)
{
    auto* parent=editor.findParentComponentOfClass<juce::AudioProcessorEditor>();
    auto* p=parent==nullptr?nullptr:dynamic_cast<BYOD*>(parent->getAudioProcessor());
    return p!=nullptr&&p->wrapperType==juce::AudioProcessor::wrapperType_Standalone?p:nullptr;
}
inline void error(ProcessorEditor& editor,const juce::String& text)
{
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon)
        .withTitle(jp("エフェクト設定")).withMessage(text).withButton("OK").withAssociatedComponent(&editor),nullptr);
}
inline void writeEffect(Safe safe,const juce::String& name,bool overwrite)
{
    if(safe==nullptr)return;
    auto* p=owner(*safe);if(p==nullptr||p->isLivePerformance())return;
    ToneLabEffects::Store store;auto f=ToneLabEffects::Store::defaultFile();
    if(!store.load(f)){error(*safe,jp("設定ファイルを読み込めません。元のファイルを保護しています。"));return;}
    if(!store.saveEffect(*safe->getProcPtr(),name,f,overwrite))error(*safe,jp("保存できませんでした。既存の設定は保持しています。"));
}
inline void askName(Safe safe)
{
    if(safe==nullptr)return;
    auto* p=owner(*safe);if(p==nullptr||p->isLivePerformance())return;
    auto w=std::make_shared<juce::AlertWindow>(jp("このエフェクトの設定を保存"),jp("同じ種類のエフェクトで再利用する名前を付けてください。"),juce::MessageBoxIconType::NoIcon,safe.getComponent());
    w->addTextEditor("effect_name",ToneLabUi::processor(safe->getProcPtr()->getName()),jp("保存名"));
    if(auto* t=w->getTextEditor("effect_name")){
        t->setInputRestrictions(40);t->setFont(ToneLabUi::font(16.f));
        t->setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff191815));
        t->setColour(juce::TextEditor::textColourId,juce::Colour(0xffefe8dc));
        t->setColour(juce::TextEditor::outlineColourId,juce::Colour(0xff625649));
        t->setColour(juce::TextEditor::focusedOutlineColourId,juce::Colour(0xffbba071));
    }
    w->addButton(jp("保存"),1,juce::KeyPress(juce::KeyPress::returnKey));w->addButton(jp("キャンセル"),0,juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(true,juce::ModalCallbackFunction::create([safe,w](int result)
    {
        if(result!=1||safe==nullptr)return;
        auto name=w->getTextEditorContents("effect_name").trim();
        if(!ToneLabEffects::Store::validName(name)){error(*safe,jp("1〜40文字の名前を入力してください。"));return;}
        ToneLabEffects::Store store;auto f=ToneLabEffects::Store::defaultFile();
        if(!store.load(f)){error(*safe,jp("設定ファイルを読み込めません。元のファイルを保護しています。"));return;}
        if(store.find(safe->getProcPtr()->getName(),name)!=nullptr)
        {
            juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
                .withTitle(jp("保存設定の上書き")).withMessage(jp("同じ名前の設定を上書きしますか？"))
                .withButton(jp("上書き")).withButton(jp("キャンセル")).withAssociatedComponent(safe.getComponent()),
                [safe,name](int choice){if(choice==1)writeEffect(safe,name,true);});
        }
        else writeEffect(safe,name,false);
    }),false);
}
inline void loadEffect(Safe safe,ProcessorChain* chain,const juce::String& name)
{
    if(safe==nullptr||chain==nullptr)return;
    auto* p=owner(*safe);if(p==nullptr||p->isLivePerformance())return;
    if(p->isMonitorArmed()){error(*safe,jp("急な音量変化を防ぐため、出力OFFにしてから読み込んでください。"));return;}
    ToneLabEffects::Store store;auto f=ToneLabEffects::Store::defaultFile();
    if(!store.load(f)){error(*safe,jp("設定ファイルを読み込めません。"));return;}
    auto* e=store.find(safe->getProcPtr()->getName(),name);
    if(e==nullptr||!ToneLabEffects::Store::applyToChain(*chain,*safe->getProcPtr(),*e))
        if(safe!=nullptr)error(*safe,jp("設定を復元できませんでした。今のエフェクトと配線は保持しています。"));
}
inline void append(juce::PopupMenu& menu,ProcessorEditor& editor,ProcessorChain& chain)
{
    auto* p=owner(editor);if(p==nullptr)return;Safe safe(&editor);
    ToneLabEffects::Store store;auto f=ToneLabEffects::Store::defaultFile();
    if(!store.load(f))
    {menu.addItem(jp("保存設定ファイルのエラー"),false,false,[]{});return;}
    menu.addItem(jp("このエフェクトの設定を保存"),!p->isLivePerformance(),false,[safe]{askName(safe);});
    juce::PopupMenu saved;juce::StringArray names;
    for(const auto& e:store.entries())if(e.type==editor.getProcPtr()->getName())names.add(e.name);
    names.sortNatural();
    for(const auto& n:names)saved.addItem(n,[safe,&chain,n]{loadEffect(safe,&chain,n);});
    if(names.isEmpty())saved.addItem(jp("まだ保存された設定がありません"),false,false,[]{});
    menu.addSubMenu(p->isMonitorArmed()?jp("保存設定を読み込む（出力OFFで有効）"):jp("保存設定を読み込む"),saved,!p->isMonitorArmed()&&!p->isLivePerformance());
    menu.addSeparator();
}
}
