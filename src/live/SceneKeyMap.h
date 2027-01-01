// Focus-scoped, remappable performance commands. Does not install any OS key hooks.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <cstddef>
class SceneKeyMap
{
public:
    enum Modifier : uint8_t { Shift=1, Control=2, Alt=4 };
    enum Action : int { Set1,Set2,Set3,Set4,Set5,Set6,Set7,Next,Previous,Count };
    struct Key { int code=0; uint8_t modifiers=0; friend bool operator==(const Key&,const Key&)=default; };
    SceneKeyMap() noexcept
    {
        for(int i=0;i<7;++i) mappings[(size_t)i]={int('1')+i,0};
        mappings[Next]={int(' '),0};mappings[Previous]={int(' '),Shift};
    }
    bool setBinding(Action action,Key key) noexcept
    {
        if(int(action)<0||action>=Count||key.code<0||(key.modifiers&~uint8_t(Shift|Control|Alt))!=0) return false;
        if(key.code==0) key.modifiers=0;
        for(int i=0;i<Count;++i) if(i!=action&&key.code!=0&&mappings[(size_t)i]==key) return false;
        mappings[(size_t)action]=key;return true;
    }
    Key getBinding(Action action)const noexcept {return int(action)>=0&&action<Count?mappings[(size_t)action]:Key{};}
    void setWrap(bool enabled)noexcept {wrap=enabled;}
    std::optional<int> resolve(Key key,int active,uint32_t ready,bool performanceMode,bool editingText,bool autoRepeat)const noexcept
    {
        if(!performanceMode||editingText||autoRepeat||key.code==0)return {};
        for(int a=0;a<Count;++a)
        {
            if(!(mappings[(size_t)a]==key))continue;
            return resolveAction(Action(a),active,ready);
        }
        return {};
    }
    std::optional<int> resolveAction(Action action,int active,uint32_t ready)const noexcept
    {
        const int a=int(action);
        if(a<0||a>=Count)return {};
        if(a<7)return available(a,ready)?std::optional<int>(a):std::nullopt;
        const int step=a==Next?1:-1;
        int slot=active>=0&&active<7?active:(step>0?-1:7);
        for(int tries=0;tries<7;++tries)
        {
            slot+=step;
            if(slot<0||slot>=7){if(!wrap)return {};slot=slot<0?6:0;}
            if(slot==active)return {};
            if(available(slot,ready))return slot;
        }
        return {};
    }
private:
    static bool available(int slot,uint32_t ready)noexcept {return slot>=0&&slot<7&&(ready&(1u<<slot));}
    std::array<Key,Count> mappings{};
    bool wrap=true;
};
