// GPL-3.0-or-later. Bounded two-graph spillover policy; no DSP or allocations here.
#pragma once
#include <atomic>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>

class SceneSpillover
{
public:
    static constexpr int slots=7;
    static constexpr float crossfadeMs=15.0f;
    static constexpr double maxTailSeconds=8.0;
    enum class Slot : uint8_t { absent, ready, retired, rebuilding, failed };
    enum class Stage : uint8_t { steady, outputCrossfade, inputHandoff, tail, tailFade };
    struct Plan
    {
        int primary=-1, secondary=-1, position=0, length=1;
        Stage stage=Stage::steady;
        float progress(int n) const noexcept {return std::clamp(float(position+n)/float(length),0.0f,1.0f);}
        float primaryInput(int n) const noexcept {return stage==Stage::inputHandoff?1.0f-progress(n):1.0f;}
        float secondaryInput(int n) const noexcept
        {
            if(stage==Stage::inputHandoff)return progress(n);
            return stage==Stage::outputCrossfade?1.0f:0.0f;
        }
        float primaryOutput(int n) const noexcept {return stage==Stage::outputCrossfade?1.0f-progress(n):1.0f;}
        float secondaryOutput(int n) const noexcept
        {
            if(stage==Stage::outputCrossfade)return progress(n);
            if(stage==Stage::tailFade)return 1.0f-progress(n);
            return secondary>=0?1.0f:0.0f;
        }
    };
    // Only while audio is stopped.
    void prepare(double sampleRate,int initial,uint32_t mask) noexcept
    {
        fade=std::max(1,int(std::lround(sampleRate*crossfadeMs*.001)));
        tailLimit=std::max(1,int(std::lround(sampleRate*maxTailSeconds)));
        for(int i=0;i<slots;++i)states[std::size_t(i)].store((mask&(1u<<i))?Slot::ready:Slot::absent);
        active=initial; secondary=-1; position=tailAge=0; stage=Stage::steady; oldHasTail=false;
        reported.store(active); requested.store(active);
    }
    bool request(int i) noexcept
    {
        if(i<0||i>=slots)return false;
        auto s=state(i);
        if(s==Slot::absent||s==Slot::failed)return false;
        requested.store(i,std::memory_order_release);return true;
    }
    int activeSlot() const noexcept {return reported.load(std::memory_order_acquire);}
    bool pending() const noexcept {return requested.load(std::memory_order_acquire)!=activeSlot();}
    bool hasFailure()const noexcept
    {
        for(int i=0;i<slots;++i)if(state(i)==Slot::failed)return true;
        return false;
    }
    Slot state(int i) const noexcept {return states[std::size_t(i)].load(std::memory_order_acquire);}
    bool beginRebuild(int i) noexcept
    {
        auto expected=Slot::retired;
        return states[std::size_t(i)].compare_exchange_strong(expected,Slot::rebuilding,std::memory_order_acq_rel);
    }
    void finishRebuild(int i,bool ok) noexcept
    {
        states[std::size_t(i)].store(ok?Slot::ready:Slot::failed,std::memory_order_release);
    }
    // Audio only. Caller supplies whether the active graph has a currently active known tail effect.
    Plan beginBlock(bool activeHasTail) noexcept
    {
        auto next=requested.load(std::memory_order_acquire);
        if(next>=0&&state(next)==Slot::failed)
        {
            // Drop only the failing request, preserving a more recent user request.
            requested.compare_exchange_strong(next,active,std::memory_order_acq_rel);
            next=requested.load(std::memory_order_acquire);
        }
        const bool nextReady=next>=0&&state(next)==Slot::ready;
        if(stage==Stage::steady && nextReady&&next!=active)
        {
            secondary=next;position=0;oldHasTail=activeHasTail;
            stage=oldHasTail?Stage::inputHandoff:Stage::outputCrossfade;
        }
        else if(stage==Stage::tail)
        {
            if(nextReady&&next!=active)
            {
                position=0;
                if(next==secondary)
                {
                    // Existing audible tail becomes new active input. Never process that graph twice.
                    oldHasTail=activeHasTail;stage=Stage::inputHandoff;
                }
                else stage=Stage::tailFade; // make room for the requested third graph
            }
            else if(tailAge>=tailLimit-fade)
            {
                stage=Stage::tailFade;position=0;
            }
        }
        return {active,secondary,position,fade,stage};
    }
    void endBlock(int n) noexcept
    {
        if(n<=0)return;
        if(stage==Stage::tail){tailAge=std::min(tailLimit,tailAge+std::min(n,tailLimit));return;}
        if(stage==Stage::steady)return;
        position=std::min(fade,position+std::min(n,fade));
        if(position<fade)return;
        position=0;
        if(stage==Stage::tailFade)
        {
            retire(secondary);secondary=-1;stage=Stage::steady;return;
        }
        const auto old=active;
        active=secondary;reported.store(active,std::memory_order_release);
        if(oldHasTail)
        {
            secondary=old;tailAge=0;stage=Stage::tail;
        }
        else
        {
            secondary=-1;stage=Stage::steady;retire(old);
        }
    }
private:
    void retire(int i) noexcept
    {
        if(i>=0)states[std::size_t(i)].store(Slot::retired,std::memory_order_release);
    }
    std::array<std::atomic<Slot>,slots> states{};
    std::atomic<int> requested{-1},reported{-1};
    int active=-1,secondary=-1,position=0,fade=1,tailAge=0,tailLimit=1;
    Stage stage=Stage::steady;
    bool oldHasTail=false;
};
