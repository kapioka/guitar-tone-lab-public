#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cstddef>
#include <cstring>
// Single audio producer, single GUI consumer. No allocation, wait, file IO, FFT, or audio writes.
class RealtimeAnalyzerTap
{
public:
    enum Source : unsigned { Off=0, Input=1, Output=2 };
    static constexpr int order=11, frameSize=1<<order;
    struct Frame { std::array<float,frameSize> samples{}; double sampleRate=48000.; Source source=Off; unsigned generation=0; };
    void setSource(Source s) noexcept { selected.store(((selected.load(std::memory_order_relaxed)+4u)&~3u)|unsigned(s),std::memory_order_release); }
    Source source() const noexcept { return Source(selected.load(std::memory_order_acquire)&3u); }
    void prepare(double rate) noexcept { sampleRate=rate;offset=0;skip=0;producerGeneration=0; }
    void capture(Source s,const float* samples,int count,bool silence=false) noexcept
    {
        const auto token=selected.load(std::memory_order_acquire);
        if(Source(token&3u)!=s||s==Off||samples==nullptr||count<=0)return;
        if(producerGeneration!=token){producerGeneration=token;offset=0;skip=0;}
        // Capture a contiguous window, then skip until at most 20 windows per second.
        if(skip>0){const auto n=std::min(skip,count);skip-=n;samples+=n;count-=n;if(count<=0)return;}
        const auto w=writeIndex.load(std::memory_order_relaxed);
        const auto next=(w+1u)%slots.size();
        if(next==readIndex.load(std::memory_order_acquire)){offset=0;return;}
        auto& f=slots[w];
        const int copied=std::min(frameSize-offset,count);
        if(silence)std::fill_n(f.samples.data()+offset,copied,0.f);
        else std::memcpy(f.samples.data()+offset,samples,std::size_t(copied)*sizeof(float));
        offset+=copied;
        if(offset==frameSize)
        {
            f.sampleRate=sampleRate;f.source=s;f.generation=token;
            writeIndex.store(unsigned(next),std::memory_order_release);
            offset=0;skip=std::max(0,int(sampleRate/20.)-frameSize);
        }
    }
    bool takeLatest(Frame& f) noexcept
    {
        bool found=false;const auto token=selected.load(std::memory_order_acquire);const auto wanted=Source(token&3u);
        for(unsigned i=0;i<slots.size();++i)
        {
            const auto r=readIndex.load(std::memory_order_relaxed);
            if(r==writeIndex.load(std::memory_order_acquire))break;
            if(wanted!=Off&&slots[r].generation==token){f=slots[r];found=true;}
            readIndex.store(unsigned((r+1u)%slots.size()),std::memory_order_release);
        }
        return found;
    }
private:
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> selected{Off},writeIndex{0},readIndex{0};
    std::array<Frame,3> slots{};
    unsigned producerGeneration=0;double sampleRate=48000.;int offset=0,skip=0;
};
