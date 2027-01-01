#pragma once
// Local seven-slot performance settings. No audio device access or automatic preset overwrite.
#include <pch.h>
#include "SceneKeyMap.h"
#include <array>
#include <cmath>
#include <bit>
#include <cstdint>
#include <charconv>

namespace ToneLabScenes
{
inline constexpr std::array<const char*,6> globalIDs {"mono_mode","in_gain","out_gain","dry_wet","os_factor","os_mode"};
using GlobalValues=std::array<float,globalIDs.size()>;
inline bool finiteNormalised(float x) noexcept
{
    return (std::bit_cast<uint32_t>(x)&0x7f800000u)!=0x7f800000u && x>=0.0f && x<=1.0f;
}
inline bool captureGlobals(juce::AudioProcessorValueTreeState& vts,GlobalValues& values)
{
    for(size_t i=0;i<globalIDs.size();++i)
    {
        auto* p=vts.getParameter(globalIDs[i]);if(p==nullptr)return false;
        values[i]=p->getValue();if(!finiteNormalised(values[i]))return false;
    }
    return true;
}
inline bool applyGlobals(juce::AudioProcessorValueTreeState& vts,const GlobalValues& values)
{
    for(size_t i=0;i<globalIDs.size();++i)if(!finiteNormalised(values[i])||vts.getParameter(globalIDs[i])==nullptr)return false;
    for(size_t i=0;i<globalIDs.size();++i)vts.getParameter(globalIDs[i])->setValueNotifyingHost(values[i]);
    return true;
}

class SlotStore
{
public:
    static constexpr int count=7;
    struct Slot { juce::String name; std::unique_ptr<juce::XmlElement> state; GlobalValues globals{}; };
    SlotStore()=default;
    const Slot& slot(int i)const {return slots.at(size_t(i));}
    const SceneKeyMap& keys()const noexcept{return keyMap;}
    uint32_t readyMask()const noexcept { uint32_t r=0;for(int i=0;i<count;++i)if(slots[size_t(i)].state)r|=1u<<i;return r; }
    static juce::File defaultFile()
    {return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Kapioka/GuitarToneLab/live-scenes-v1.xml");}
    // Read-only on startup. A failed parse will never replace the existing data in memory.
    bool load(const juce::File& file)
    {
        if(!file.existsAsFile())return !file.exists();
        if(file.getSize()<=0||file.getSize()>maxFileBytes)return false;
        auto str=file.loadFileAsString();if(str.containsIgnoreCase("<!DOCTYPE")||str.containsIgnoreCase("<!ENTITY"))return false;
        auto root=juce::XmlDocument::parse(str);if(!root)return false;
        SlotStore next;
        if(!next.fromXml(*root))return false;
        *this=std::move(next);return true;
    }
    bool save(const juce::File& file)const
    {
        auto xml=toXml();if(!xml)return false;
        if(!file.getParentDirectory().createDirectory().wasOk())return false;
        juce::TemporaryFile temp(file);
        if(!xml->writeTo(temp.getFile())||temp.getFile().getSize()>maxFileBytes)return false;
        return temp.overwriteTargetFileWithTemporary();
    }
    bool storeSlot(int index,juce::String name,std::unique_ptr<juce::XmlElement> state,const GlobalValues& values,const juce::File& file)
    {
        if(index<0||index>=count||!validName(name)||!state||!state->hasTagName("proc_chain"))return false;
        for(float v:values)if(!finiteNormalised(v))return false;
        auto old=std::move(slots[size_t(index)]);
        slots[size_t(index)]={name.trim(),std::move(state),values};
        if(save(file))return true;
        slots[size_t(index)]=std::move(old);return false;
    }
    bool copyBindingsFrom(const SlotStore& other){keyMap=other.keyMap;return true;}
    bool setBinding(SceneKeyMap::Action action,SceneKeyMap::Key k,const juce::File& file)
    {
        auto old=keyMap;if(!keyMap.setBinding(action,k))return false;
        if(save(file))return true;
        keyMap=old;return false;
    }
    bool fromXml(const juce::XmlElement& root)
    {
        if(!root.hasTagName("tone_lab_scenes")||root.getIntAttribute("format",-1)!=1)return false;
        std::array<Slot,count> next;uint32_t seen=0,seenKeys=0;
        SceneKeyMap nextKeys;
        // Clear defaults first, so two bindings may legally swap keys in stored settings.
        for(int i=0;i<SceneKeyMap::Count;++i)nextKeys.setBinding(SceneKeyMap::Action(i),{});
        for(auto* child:root.getChildIterator())
        {
            if(child->hasTagName("slot"))
            {
                int i=child->getIntAttribute("id",-1);if(i<0||i>=count||(seen&(1u<<i)))return false;
                seen|=1u<<i;auto name=child->getStringAttribute("name");if(!validName(name))return false;
                auto* chain=child->getChildByName("proc_chain");auto* g=child->getChildByName("globals");
                if(chain==nullptr||g==nullptr||child->getNumChildElements()!=2)return false;
                GlobalValues v{};for(size_t n=0;n<globalIDs.size();++n){if(!g->hasAttribute(globalIDs[n]))return false;auto raw=g->getStringAttribute(globalIDs[n]).toStdString();auto parsed=std::from_chars(raw.data(),raw.data()+raw.size(),v[n]);if(parsed.ec!=std::errc{}||parsed.ptr!=raw.data()+raw.size()||!finiteNormalised(v[n]))return false;}
                next[size_t(i)]={name.trim(),std::make_unique<juce::XmlElement>(*chain),v};
            }
            else if(child->hasTagName("key"))
            {
                int i=child->getIntAttribute("action",-1),code=child->getIntAttribute("code",-1),mods=child->getIntAttribute("modifiers",-1);
                if(i<0||i>=SceneKeyMap::Count||(seenKeys&(1u<<i))||code<0||mods<0||mods>7)return false;
                if(!nextKeys.setBinding(SceneKeyMap::Action(i),{code,uint8_t(mods)}))return false;
                seenKeys|=1u<<i;
            }
            else return false;
        }
        if(seenKeys!=((1u<<SceneKeyMap::Count)-1u))return false;
        slots=std::move(next);keyMap=nextKeys;return true;
    }
    std::unique_ptr<juce::XmlElement> toXml()const
    {
        auto root=std::make_unique<juce::XmlElement>("tone_lab_scenes");root->setAttribute("format",1);
        for(int i=0;i<count;++i)if(const auto& s=slots[size_t(i)];s.state)
        {
            auto* x=root->createNewChildElement("slot");x->setAttribute("id",i);x->setAttribute("name",s.name);
            auto* p=x->createNewChildElement("globals");for(size_t n=0;n<globalIDs.size();++n)p->setAttribute(globalIDs[n],double(s.globals[n]));
            x->addChildElement(new juce::XmlElement(*s.state));
        }
        for(int i=0;i<SceneKeyMap::Count;++i)
        {
            auto k=keyMap.getBinding(SceneKeyMap::Action(i));auto* x=root->createNewChildElement("key");x->setAttribute("action",i);x->setAttribute("code",k.code);x->setAttribute("modifiers",int(k.modifiers));
        }
        return root;
    }
private:
    static constexpr int64_t maxFileBytes=64*1024*1024;
    static bool validName(const juce::String& name){return name.trim().isNotEmpty()&&name.length()<=40&&!name.containsAnyOf("\r\n\t");}
    std::array<Slot,count> slots{};SceneKeyMap keyMap;
};
}
