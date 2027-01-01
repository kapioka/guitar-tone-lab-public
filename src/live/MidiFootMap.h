#pragma once
// Hardware-independent mapping and edge detection. No OS hooks, audio I/O or allocations.
#include <array>
#include <cstdint>
#include <optional>
#include <cstddef>

namespace ToneLabMidiFoot
{
constexpr int actionCount=9;
enum class Kind:uint8_t { note=0, cc=1, program=2 };
struct Binding
{
    Kind kind=Kind::note;
    int channel=0,number=0; // 0 channel means unassigned
    bool toggle=false;
    bool assigned()const noexcept {return channel!=0;}
    bool valid()const noexcept {return int(kind)<=2&&channel>=1&&channel<=16&&number>=0&&number<=127&&(!toggle||kind==Kind::cc);}
    bool sameInput(const Binding& other)const noexcept
    {return assigned()&&other.assigned()&&kind==other.kind&&channel==other.channel&&number==other.number;}
    friend bool operator==(const Binding&,const Binding&)=default;
};
struct Event
{
    Kind kind=Kind::note;
    int channel=0,number=0,value=0;
    uint32_t milliseconds=0,epoch=0;
    bool valid()const noexcept{return Binding{kind,channel,number,false}.valid()&&value>=0&&value<=127;}
};
struct Edges {bool pressed=false,toggled=false;};
class Map
{
public:
    bool set(int action,Binding b)noexcept
    {
        if(action<0||action>=actionCount||(!b.valid()&&b.assigned()))return false;
        if(!b.assigned())b={};
        for(int i=0;i<actionCount;++i)if(i!=action&&b.sameInput(mappings[size_t(i)]))return false;
        mappings[size_t(action)]=b;return true;
    }
    Binding get(int action)const noexcept{return action>=0&&action<actionCount?mappings[size_t(action)]:Binding{};}
    int action(const Event& e,Edges edges)const noexcept
    {
        if(!e.valid())return -1;
        const Binding key{e.kind,e.channel,e.number,false};
        for(int i=0;i<actionCount;++i){const auto b=get(i);if(b.sameInput(key)&&(b.toggle?edges.toggled:edges.pressed))return i;}
        return -1;
    }
private:
    std::array<Binding,actionCount> mappings{};
};
class Tracker
{
public:
    Edges accept(const Event& e) noexcept
    {
        if(!e.valid())return {};
        const auto i=size_t((e.channel-1)*128+e.number);
        if(e.kind==Kind::note)
        {
            bool active=e.value>0,previous=noteDown[i];noteDown[i]=active;
            return {active&&!previous,false};
        }
        if(e.kind==Kind::cc)
        {
            bool active=e.value>=64,previous=ccHigh[i];const bool seen=ccSeen[i];ccSeen[i]=true;ccHigh[i]=active;
            return {active&&!previous,!seen||active!=previous};
        }
        // Program-change has no release message. Drop immediate duplicate packets,
        // but allow another intentional press of the same PC after 45 ms.
        const bool fresh=!pcSeen[i]||uint32_t(e.milliseconds-pcLast[i])>=45u;
        pcSeen[i]=true; pcLast[i]=e.milliseconds;
        return {fresh,false};
    }
private:
    std::array<bool,16*128> noteDown{},ccHigh{},ccSeen{},pcSeen{};
    std::array<uint32_t,16*128> pcLast{};
};
inline std::optional<Binding> learn(const Event& e,Edges edges,bool toggleCC) noexcept
{
    if(!e.valid())return {};
    const bool toggle=e.kind==Kind::cc&&toggleCC;
    if(!(toggle?edges.toggled:edges.pressed))return {};
    return Binding{e.kind,e.channel,e.number,toggle};
}
}
