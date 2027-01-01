#pragma once
// Named local effect settings; never stores a board, connection, device, or host slot.
#include <pch.h>
#include "processors/BaseProcessor.h"
#include "processors/chain/ProcessorChainActionHelper.h"
#include "processors/netlist_helpers/CircuitQuantity.h"
#include "state/ParamForwardManager.h"
#include "state/StateManager.h"
#include <charconv>
#include <bit>
#include <cstdint>
#include <cmath>
#include <vector>

namespace ToneLabEffects
{
inline bool finiteFloat(float x) noexcept {return (std::bit_cast<uint32_t>(x)&0x7f800000u)!=0x7f800000u;}
inline bool parseFloat(juce::String text,float& value)
{
    auto raw=text.toStdString();auto r=std::from_chars(raw.data(),raw.data()+raw.size(),value);
    return r.ec==std::errc{}&&r.ptr==raw.data()+raw.size()&&finiteFloat(value);
}
inline void stripPlacement(juce::XmlElement& x)
{
    x.removeAttribute("x_pos");x.removeAttribute("y_pos");
    x.removeAttribute(chowdsp::toString(ParamForwardManager::processorSlotIndexTag));
    // The IR bytes are embedded; an absolute source path is unnecessary and nonportable.
    x.removeAttribute("ir_custom_file");
}
inline juce::XmlElement* findParam(juce::XmlElement& x,const juce::String& id)
{
    for(auto* p:x.getChildIterator())if(p->hasTagName("PARAM")&&p->getStringAttribute("id")==id)return p;
    return nullptr;
}
inline const juce::XmlElement* findParam(const juce::XmlElement& x,const juce::String& id)
{
    for(auto* p:x.getChildIterator())if(p->hasTagName("PARAM")&&p->getStringAttribute("id")==id)return p;
    return nullptr;
}
inline bool validateSettings(BaseProcessor& target,const juce::XmlElement& x)
{
    if(!x.hasTagName(target.getVTS().state.getType().toString()))return false;
    juce::StringArray ids;
    for(auto* p:x.getChildIterator())
    {
        if(!p->hasTagName("PARAM"))continue;
        auto id=p->getStringAttribute("id");auto* param=target.getVTS().getParameter(id);float v=0.f;
        if(id.isEmpty()||param==nullptr||ids.contains(id)||!parseFloat(p->getStringAttribute("value"),v))return false;
        auto range=param->getNormalisableRange();auto eps=1.e-6f*std::max(1.f,std::abs(range.end-range.start));
        if(v<range.start-eps||v>range.end+eps)return false;
        ids.add(id);
    }
    auto reference=target.toXML();
    for(auto* p:reference->getChildIterator())if(p->hasTagName("PARAM")&&!ids.contains(p->getStringAttribute("id")))return false;
    auto* q=target.getNetlistCircuitQuantities();auto* circuit=x.getChildByName("circuit_elements");
    if(circuit!=nullptr)
    {
        if(q==nullptr||int(q->size())!=circuit->getNumAttributes())return false;
        for(const auto& element:*q)
        {
            float v=0;auto name=juce::String(element.name);if(!parseFloat(circuit->getStringAttribute(name),v)||v<element.minValue||v>element.maxValue)return false;
        }
    }
    else if(q!=nullptr&&q->size()>0)return false;
    return true;
}
inline bool sameSettings(juce::XmlElement& expected,juce::XmlElement& actual)
{
    stripPlacement(expected);stripPlacement(actual);
    for(auto* p:expected.getChildIterator())if(p->hasTagName("PARAM"))
    {
        auto* a=findParam(actual,p->getStringAttribute("id"));float x=0,y=0;
        if(a==nullptr||!parseFloat(p->getStringAttribute("value"),x)||!parseFloat(a->getStringAttribute("value"),y))return false;
        if(std::abs(x-y)>1.e-6f*std::max(1.f,std::abs(x)))return false;
        a->setAttribute("value",p->getStringAttribute("value"));
    }
    // Additional model/IR/circuit data must survive the real processor roundtrip.
    return expected.isEquivalentTo(&actual,true);
}

class Store
{
public:
    struct Entry {juce::String type,name,version;std::unique_ptr<juce::XmlElement> state;};
    static juce::File defaultFile(){return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Kapioka/GuitarToneLab/effect-presets-v1.xml");}
    const std::vector<Entry>& entries()const noexcept{return values;}
    const Entry* find(const juce::String& type,const juce::String& name)const noexcept
    {for(const auto& e:values)if(e.type==type&&e.name.equalsIgnoreCase(name.trim()))return &e;return nullptr;}
    static bool validName(const juce::String& n){return n.trim().isNotEmpty()&&n.length()<=40&&!n.containsAnyOf("\r\n\t");}
    bool load(const juce::File& file)
    {
        if(!file.existsAsFile())return !file.exists();
        if(file.getSize()<=0||file.getSize()>maxBytes)return false;
        auto raw=file.loadFileAsString();if(raw.containsIgnoreCase("<!DOCTYPE")||raw.containsIgnoreCase("<!ENTITY"))return false;
        auto root=juce::XmlDocument::parse(raw);if(root==nullptr||!root->hasTagName("tone_lab_effect_presets")||root->getIntAttribute("format",0)!=1)return false;
        std::vector<Entry> next;
        for(auto* child:root->getChildIterator())
        {
            auto type=child->getStringAttribute("type"),name=child->getStringAttribute("name"),version=child->getStringAttribute("plugin_version");
            if(!child->hasTagName("effect")||!validName(name)||type.isEmpty()||type.length()>80||version.isEmpty()||version.length()>20||child->getNumChildElements()!=1)return false;
            if(next.size()>=maxEntries)return false;
            for(const auto& e:next)if(e.type==type&&e.name.equalsIgnoreCase(name.trim()))return false;
            auto state=std::make_unique<juce::XmlElement>(*child->getChildElement(0));stripPlacement(*state);
            next.push_back({type,name.trim(),version,std::move(state)});
        }
        values=std::move(next);return true;
    }
    bool saveEffect(BaseProcessor& effect,const juce::String& name,const juce::File& file,bool overwrite=false)
    {
        if(!validName(name))return false;
        auto state=effect.toXML();if(state==nullptr||!validateSettings(effect,*state))return false;stripPlacement(*state);
        auto next=clone();auto* found=next.findMutable(effect.getName(),name);
        if(found!=nullptr&&!overwrite)return false;
        if(found!=nullptr){found->name=name.trim();found->version=JucePlugin_VersionString;found->state=std::move(state);}
        else {if(next.values.size()>=maxEntries)return false;next.values.push_back({effect.getName(),name.trim(),JucePlugin_VersionString,std::move(state)});}
        if(!next.save(file))return false;
        values=std::move(next.values);return true;
    }
    static bool applyToChain(ProcessorChain& chain,BaseProcessor& old,const Entry& e)
    {
        if(e.type!=old.getName()||e.state==nullptr||!chain.getProcessors().contains(&old))return false;
        if(!chain.getProcStore().isModuleAvailable(e.type))return false;
        auto next=chain.getProcStore().createProcByName(e.type);
        if(next==nullptr||!validateSettings(*next,*e.state))return false;
        auto state=std::make_unique<juce::XmlElement>(*e.state);stripPlacement(*state);
        // Loading settings never unexpectedly enables or bypasses the effect.
        auto existing=old.toXML();if(auto* power=findParam(*state,"on_off"))if(auto* oldPower=findParam(*existing,"on_off"))power->setAttribute("value",oldPower->getStringAttribute("value"));
        try
        {
            next->fromXML(state.get(),chowdsp::Version{e.version},false);
            auto restored=next->toXML();if(restored==nullptr||!sameSettings(*state,*restored))return false;
        }
        catch(...){return false;}
        // Official chain replacement preserves position/connections and is an undoable transaction.
        chain.getActionHelper().replaceProcessor(std::move(next),&old);
        return true;
    }
private:
    static constexpr int64_t maxBytes=64*1024*1024;
    static constexpr size_t maxEntries=2000;
    std::vector<Entry> values;
    Entry* findMutable(const juce::String& type,const juce::String& name)noexcept
    {for(auto& e:values)if(e.type==type&&e.name.equalsIgnoreCase(name.trim()))return &e;return nullptr;}
    Store clone()const
    {Store s;for(const auto& e:values)s.values.push_back({e.type,e.name,e.version,std::make_unique<juce::XmlElement>(*e.state)});return s;}
    bool save(const juce::File& file)const
    {
        juce::XmlElement root("tone_lab_effect_presets");root.setAttribute("format",1);
        for(const auto& e:values){auto* x=root.createNewChildElement("effect");x->setAttribute("type",e.type);x->setAttribute("name",e.name);x->setAttribute("plugin_version",e.version);x->addChildElement(new juce::XmlElement(*e.state));}
        if(!file.getParentDirectory().createDirectory().wasOk())return false;
        juce::TemporaryFile temp(file);if(!root.writeTo(temp.getFile())||temp.getFile().getSize()>maxBytes)return false;
        return temp.overwriteTargetFileWithTemporary();
    }
};
}
