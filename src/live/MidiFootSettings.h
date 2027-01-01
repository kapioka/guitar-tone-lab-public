#pragma once
#include <pch.h>
#include "MidiFootMap.h"
#include <vector>
#include <charconv>

namespace ToneLabMidiFoot
{
// Separate persistent file: never changes user's keyboard bindings or scene presets.
class Settings
{
public:
    struct Profile { juce::String identifier,name; Map map; };
    juce::String selected;
    std::vector<Profile> profiles;
    const Profile* current() const noexcept {return find(selected);}
    Profile* current() noexcept {for(auto& p:profiles)if(p.identifier==selected)return &p;return nullptr;}
    const Profile* find(const juce::String& id)const noexcept {for(const auto& p:profiles)if(p.identifier==id)return &p;return nullptr;}
    bool select(const juce::String& id,const juce::String& name)
    {
        if(!validString(id,1024)||!validString(name,256))return false;
        if(const auto* p=find(id);p!=nullptr){if(p->name!=name)return false;}
        else {if(profiles.size()>=maxProfiles)return false;profiles.push_back({id,name,{}});}
        selected=id;return true;
    }
    bool load(const juce::File& file)
    {
        if(!file.existsAsFile())return !file.exists();
        if(file.getSize()<=0||file.getSize()>maxBytes)return false;
        auto raw=file.loadFileAsString();if(raw.containsIgnoreCase("<!DOCTYPE")||raw.containsIgnoreCase("<!ENTITY"))return false;
        auto doc=juce::XmlDocument::parse(raw);if(!doc)return false;
        Settings next;
        if(!next.fromXml(*doc))return false;
        *this=std::move(next);return true;
    }
    bool save(const juce::File& file)const
    {
        auto xml=toXml();Settings checked;if(!checked.fromXml(*xml))return false;
        if(!file.getParentDirectory().createDirectory().wasOk())return false;
        juce::TemporaryFile tmp(file);
        if(!xml->writeTo(tmp.getFile())||tmp.getFile().getSize()>maxBytes)return false;
        return tmp.overwriteTargetFileWithTemporary();
    }
    std::unique_ptr<juce::XmlElement> toXml()const
    {
        auto x=std::make_unique<juce::XmlElement>("tone_lab_midi_foot");x->setAttribute("version",1);x->setAttribute("selected",selected);
        for(const auto& profile:profiles)
        {
            auto* p=x->createNewChildElement("device");p->setAttribute("id",profile.identifier);p->setAttribute("name",profile.name);
            for(int i=0;i<actionCount;++i)
            {
                auto b=profile.map.get(i);if(!b.assigned())continue;
                auto* m=p->createNewChildElement("binding");m->setAttribute("action",i);m->setAttribute("kind",int(b.kind));m->setAttribute("channel",b.channel);m->setAttribute("number",b.number);m->setAttribute("toggle",int(b.toggle));
            }
        }
        return x;
    }
    bool fromXml(const juce::XmlElement& x)
    {
        if(!x.hasTagName("tone_lab_midi_foot")||integer(x,"version")!=1||!x.hasAttribute("selected"))return false;
        Settings next;
        for(auto* el:x.getChildIterator())
        {
            if(!el->hasTagName("device"))return false;
            const auto id=el->getStringAttribute("id"),name=el->getStringAttribute("name");
            if(next.find(id)||!next.select(id,name))return false;
            auto* profile=next.current();if(!profile)return false;
            uint32_t seen=0;
            for(auto* b:el->getChildIterator())
            {
                if(!b->hasTagName("binding")||b->getNumChildElements()!=0)return false;
                const auto action=integer(*b,"action"),kind=integer(*b,"kind"),channel=integer(*b,"channel"),number=integer(*b,"number"),toggle=integer(*b,"toggle");
                if(!action||!kind||!channel||!number||!toggle||*action<0||*action>=actionCount||*kind<0||*kind>2||*channel<1||*channel>16||*number<0||*number>127||*toggle<0||*toggle>1||(seen&(1u<<*action)))return false;
                seen|=1u<<*action;
                if(!profile->map.set(*action,{Kind(*kind),*channel,*number,*toggle!=0}))return false;
            }
        }
        next.selected=x.getStringAttribute("selected");
        if(next.selected.isNotEmpty()&&!next.find(next.selected))return false;
        *this=std::move(next);return true;
    }
private:
    static constexpr size_t maxProfiles=32;
    static constexpr int64_t maxBytes=256*1024;
    static bool validString(const juce::String& s,int length){return s.isNotEmpty()&&s.length()<=length&&!s.containsAnyOf("\r\n\t");}
    static std::optional<int> integer(const juce::XmlElement& x,const juce::String& key)
    {
        if(!x.hasAttribute(key))return {};
        const auto raw=x.getStringAttribute(key).toStdString();int result=0;
        const auto parsed=std::from_chars(raw.data(),raw.data()+raw.size(),result);
        if(parsed.ec!=std::errc{}||parsed.ptr!=raw.data()+raw.size()||raw.empty())return {};
        return result;
    }
};
}
