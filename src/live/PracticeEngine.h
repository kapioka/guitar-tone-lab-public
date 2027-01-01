#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <string>
#include <vector>

// Standalone-only practice engine. Audio callback has no file operations,
// allocations, or waiting. The non-blocking lock coordinates buffer ownership
// with stopped-session edits; audio never blocks behind the message thread.
namespace ToneLabPractice {
inline bool finite(float x) noexcept { return (std::bit_cast<uint32_t>(x)&0x7f800000u)!=0x7f800000u; }
inline constexpr double pi=3.14159265358979323846;
struct ClickSettings { int bpm=120, beats=4, style=0, countIn=0; };
// Same beat unit as ClickBank (eighth notes for 6/8). Clip timestamps
// remain in seconds; changing the grid never stretches recorded audio.
inline double barSeconds(ClickSettings s) noexcept {
    return 60.*std::clamp(s.beats,2,12)/std::clamp(s.bpm,30,300);
}
inline double barStartSeconds(int oneBased,ClickSettings s) noexcept {
    return double(std::max(1,oneBased)-1)*barSeconds(s);
}
inline int barAtSeconds(double seconds,ClickSettings s) noexcept {
    if(!std::isfinite(seconds)||seconds<=0)return 1;
    return 1+int(std::floor(std::min(seconds,36000.)/barSeconds(s)+.001));
}
struct Clip {
    std::string name;
    std::vector<float> left,right;
    double rate=48000, startSeconds=0;
    float gain=1, pan=0;
    bool mute=false,solo=false,backing=false,complete=true;
    int group=0; bool adopted=true;
    size_t size()const noexcept{return std::min(left.size(),right.size());}
    double end()const noexcept{return startSeconds+size()/rate;}
};
class ClickBank {
public:
    void prepare(double rate) {
        sampleRate=rate;
        for(int s=0;s<5;++s)for(int v=0;v<3;++v){
            auto& a=voices[size_t(s)][size_t(v)];
            const auto duration=s==4?.11:(s==3?.045:.075);
            a.resize(size_t(std::ceil(rate*duration)));
            uint32_t seed=uint32_t(37231+s*817+v*971);
            float high=0,prev=0, peak=0;
            for(size_t i=0;i<a.size();++i){
                const double t=i/rate;
                seed=1664525u*seed+1013904223u;
                const float noise=float((seed>>8)&0xffffff)/8388608.0f-1;
                high=.84f*high+noise-prev;prev=noise;
                const double attack=std::min(1.0,t*2000.0);
                const double tail=std::max(0.0,1.0-t/duration);
                const double f=v==0?1500:(v==1?930:1130);
                double x=0;
                switch(s){
                case 0: x=std::sin(2*pi*f*t)*std::exp(-t*65);break;
                case 1: x=(std::sin(2*pi*(f*.82)*t)+.5*std::sin(2*pi*f*1.83*t))*std::exp(-t*110);break;
                case 2: x=(.65*std::sin(2*pi*f*.6*t)+.35*std::sin(2*pi*f*.91*t))*std::exp(-t*65);break;
                case 3: x=(high*(v==0?0.75:1.0)+(v==0?.55*std::sin(2*pi*1740*t):0))*std::exp(-t*130);break;
                case 4: if(v==1) x=.75*high*std::exp(-t*55)+.25*std::sin(2*pi*170*t)*std::exp(-t*75);
                        else x=std::sin(2*pi*(52*t+85*(1-std::exp(-t*70))/70))*std::exp(-t*48)+(v==0?.45*std::sin(2*pi*1250*t)*std::exp(-t*85):0);
                        break;
                }
                a[i]=float(x*attack*tail);peak=std::max(peak,std::abs(a[i]));
            }
            // Peak matched, slight accent for first beat, different carrier/timbre.
            if(peak>0)for(auto& x:a)x*=((v==0?.85f:.68f)/peak);
        }
    }
    static int64_t beatStart(int64_t beat,double stride) noexcept {
        return int64_t(std::llround(beat*stride));
    }
    float sample(int64_t frame,ClickSettings s)const noexcept {
        if(frame<0 || sampleRate<=0 || s.bpm<30 || s.bpm>300 || s.beats<2 || s.beats>12)return 0;
        const double stride=sampleRate*60.0/s.bpm;
        auto beat=int64_t(std::floor(frame/stride));
        while(beatStart(beat+1,stride)<=frame)++beat;
        const auto offset=frame-beatStart(beat,stride);
        const auto barBeat=int(beat%s.beats);
        int variant=barBeat==0?0:1;
        if(s.style==4 && barBeat>0 && barBeat%2==0)variant=2;
        else if(s.beats==6&&barBeat==3&&s.style!=4)variant=2;
        const auto& a=voices[size_t(std::clamp(s.style,0,4))][size_t(variant)];
        return offset>=0 && size_t(offset)<a.size()?a[size_t(offset)]:0;
    }
private:
    double sampleRate=0;
    std::array<std::array<std::vector<float>,3>,5> voices;
};

class Engine {
public:
    static constexpr size_t maxBytes=384ull*1024*1024, maxClips=48;
    Engine(){clips.reserve(maxClips);}
    void prepare(double newRate) {
        std::lock_guard<std::mutex> lk(lock);
        running=false;
        if(recording.load()){interrupted=true;bad=true;}
        if(!std::isfinite(newRate)||newRate<8000||newRate>192000){rate=0;return;}
        rate.store(newRate);
        clock=idleClock=0;position=0;
        bank.prepare(newRate);
        if(!recording.load())bad.store(false);
    }
    // Called before IO disappears. Does not destroy recording. User can stop
    // and review partial takes even after device disconnect.
    void release() noexcept { running.store(false); if(recording.load()){interrupted.store(true);bad.store(true);} }
    double sampleRate()const noexcept{return rate.load();}
    bool isRunning()const noexcept{return running.load();}
    bool isRecording()const noexcept{return recording.load();}
    bool hasFault()const noexcept{return bad.load();}
    bool clickEnabled()const noexcept{return click.load();}
    void setClick(bool b)noexcept{click.store(b);}
    void setClickGain(float g)noexcept{clickGain.store(std::clamp(g,0.f,.45f));}
    float getClickGain()const noexcept{return clickGain.load();}
    double seconds()const noexcept{return rate.load()>0?double(position.load())/rate.load():0;}
    bool isFileBusy()const noexcept{return fileBusy.load();}
    bool beginFileWork() noexcept {bool no=false;return !isRunning()&&!isRecording()&&fileBusy.compare_exchange_strong(no,true);}
    void endFileWork()noexcept{fileBusy=false;}
    bool isCountIn()const noexcept{return countRemaining.load()>0;}
    // UI reads only small atomic peak bins; never locks or copies the audio buffer.
    static constexpr size_t waveBins=6000;
    int countInBeatsRemaining() const noexcept {
        auto remaining=countRemaining.load();
        auto sr=rate.load();
        if(remaining<=0||sr<=0)return 0;
        return std::clamp(int(std::ceil((remaining-.5)*getSettings().bpm/(sr*60.))),1,24);
    }
    double recordedSeconds()const noexcept {
        const auto sr=rate.load();return sr>0?double(waveFrames.load(std::memory_order_acquire))/sr:0;
    }
    struct LoopProgress {bool active=false,preparing=false;double preparation=0,duration=0,elapsed=0;int pass=1;};
    LoopProgress loopProgress() const noexcept{
        const auto length=uiLoopLength.load(),lead=uiLoopLead.load(),total=uiLoopTimeline.load(std::memory_order_acquire);
        const auto sr=rate.load();
        if(!isRecording()||length<=0||sr<=0)return {};
        const auto cycle=lead+length,phase=total%cycle;
        return {true,phase<lead,double(lead)/sr,double(length)/sr,double(phase)/sr,int(total/cycle+1)};
    }
    struct PreparationProgress {bool active=false;double elapsed=0,duration=0;};
    PreparationProgress preparationProgress() const noexcept{
        const auto lead=uiLoopLead.load(),total=uiLoopTimeline.load(std::memory_order_acquire),length=uiLoopLength.load();
        const auto sr=rate.load();
        if(!isRecording()||lead<=0||sr<=0)return {};
        const auto phase=length>0?total%(lead+length):total;
        return {phase<lead,double(std::min(phase,lead))/sr,double(lead)/sr};
    }
    float recordingPeak(size_t i)const noexcept {
        return i<waveBins?wavePeaks[i].load(std::memory_order_relaxed):0.f;
    }
    bool setSettings(ClickSettings s) {
        if(isFileBusy()||isRunning()||isRecording()||s.bpm<30||s.bpm>300||s.beats<2||s.beats>12||s.style<0||s.style>4||s.countIn<0||s.countIn>24)return false;
        std::lock_guard<std::mutex> lk(lock); settings=s;settingsWord.store(s.bpm|(s.beats<<10)|(s.style<<14)|(s.countIn<<18));idleClock=0;return true;
    }
    ClickSettings getSettings() const noexcept {const auto v=settingsWord.load();return {v&1023,(v>>10)&15,(v>>14)&15,(v>>18)&31};}
    bool seek(double sec) {
        if(isFileBusy()||isRunning()||isRecording()||!std::isfinite(sec)||sec<0||sec>36000||rate.load()<=0)return false;
        std::lock_guard<std::mutex> lk(lock); clock=int64_t(std::llround(sec*rate.load()));position.store(clock);return true;
    }
    bool play() {
        if(isFileBusy()||isRecording()||isRunning()||rate.load()<=0)return false;
        std::lock_guard<std::mutex> lk(lock); interrupted=false;bad=false;preview=-1;running=true;return true;
    }
    // Allocate recording storage only on the control thread. A ten-minute cap
    // and a total RAM ceiling protect the standalone app from unbounded storage.
    // Loop record stores each whole pass separately when stop() is called.
    bool record(int latencySamples=0,double loopLengthSeconds=0,double loopLeadSeconds=0) {
        if(isFileBusy()||isRunning()||isRecording()||rate.load()<8000||rate.load()>192000)return false;
        if(!std::isfinite(loopLengthSeconds)||loopLengthSeconds<0||loopLengthSeconds>600||latencySamples<0
            ||!std::isfinite(loopLeadSeconds)||loopLeadSeconds<0||loopLeadSeconds>600)return false;
        std::lock_guard<std::mutex> lk(lock);
        if(clips.size()>=maxClips)return false;
        const auto available=(maxBytes-usedBytesLocked())/(2*sizeof(float)*(loopLengthSeconds>0?2:1));
        const auto maxFrames=std::min<size_t>(size_t(rate.load()*600),available);
        if(maxFrames<size_t(rate.load()))return false;
        const auto loopFrames=int64_t(std::llround(loopLengthSeconds*rate.load()));
        if(loopLengthSeconds>0&&(loopFrames<1||size_t(loopFrames)>maxFrames))return false;
        Clip fresh;
        try {fresh.left.resize(maxFrames);fresh.right.resize(maxFrames);}
        catch(...){return false;}
        fresh.rate=rate.load();fresh.startSeconds=double(clock)/fresh.rate;
        fresh.name="Take "+std::to_string(nextTake++);
        recordBuffer=std::move(fresh);
        takeLatency=latencySamples;latencyRemaining=latencySamples;written=0;preview=-1;
        waveFrames.store(0);waveBin=0;wavePeak=0;
        for(auto& peak:wavePeaks)peak.store(0,std::memory_order_relaxed);
        loopLength=loopFrames;loopStart=clock;
        loopLead=std::min(clock,int64_t(std::llround(loopLeadSeconds*rate.load())));
        if(loopLength==0)latencyRemaining=int64_t(latencySamples)+loopLead;
        loopCycleLength=loopLead+loopLength;loopCapturePhase=0;loopTimeline=0;
        uiLoopLead.store(loopLead);uiLoopLength.store(loopLength);uiLoopTimeline.store(0);
        if(loopLead>0){clock=loopStart-loopLead;position.store(clock);}
        countLength=int64_t(std::llround(settings.countIn*rate.load()*60.0/settings.bpm));
        countRemaining.store(countLength);
        interrupted=false;bad=false;recording=true;running=true;return true;
    }
    void stop() {
        // Stop flag first; audio try-lock may skip before UI acquires lock.
        running=false;
        std::lock_guard<std::mutex> lk(lock);stopLocked(!bad.load()&&!interrupted.load());
    }
    void process(float* const* data,int channels,int frames,bool armed,int latencySamples)noexcept {
        if(channels<=0||frames<=0)return;
        if(!armed){if(running.exchange(false)&&recording.load()){interrupted=true;bad=true;}return;}
        if(!running.load()&&!click.load())return;
        if(!lock.try_lock()){
            if(running.exchange(false)&&recording.load()){bad=true;interrupted=true;}
            return;
        }
        std::lock_guard<std::mutex> lk(lock,std::adopt_lock);
        if(recording.load()&&running.load()&&latencySamples!=takeLatency){
            running=false;bad=true;interrupted=true;return;
        }
        const bool anySolo=std::any_of(clips.begin(),clips.end(),[](const Clip& c){return c.solo&&c.adopted&&!c.mute;});
        const auto previewEnd=preview>=0?int64_t(std::ceil(clips[size_t(preview)].end()*rate.load())):int64_t(-1);
        const auto endFrame=endFrameLocked(rate.load());
        const bool clickOn=click.load();const float vol=clickGain.load();
        const double sr=rate.load();if(sr<=0)return;
        for(int i=0;i<frames;++i){
            float l=data[0][i],r=channels>1?data[1][i]:l;
            if(!finite(l))l=0;
            if(!finite(r))r=0;
            const bool transport=running.load(std::memory_order_relaxed);
            if(transport){
                if(countRemaining.load(std::memory_order_relaxed)>0){
                    // Count-in click is audible even if normal click is disabled.
                    const auto frame=countLength-countRemaining.load(std::memory_order_relaxed);
                    const float tick=vol*bank.sample(frame,settings);l+=tick;r+=tick;
                    countRemaining.fetch_sub(1,std::memory_order_relaxed);
                }else{
                    // Capture raw post-DSP guitar BEFORE any monitoring mix.
                    if(recording.load(std::memory_order_relaxed)){
                        // The capture phase is delayed by actual DSP latency while
                        // musical playback and the visual phase stay on the grid.
                        bool shouldCapture=false;
                        if(latencyRemaining>0){--latencyRemaining;}
                        else if(loopLength>0){
                            shouldCapture=loopCapturePhase>=loopLead;
                            if(++loopCapturePhase>=loopCycleLength)loopCapturePhase=0;
                        }else shouldCapture=true;
                        if(shouldCapture&&written<recordBuffer.size()){
                            recordBuffer.left[written]=l;recordBuffer.right[written]=r;
                            const auto bin=std::min(waveBins-1,size_t(double(written)*10./sr));
                            if(bin!=waveBin){
                                wavePeaks[waveBin].store(wavePeak,std::memory_order_relaxed);
                                waveBin=bin;wavePeak=0;
                            }
                            wavePeak=std::max({wavePeak,std::abs(l),std::abs(r)});++written;
                            if(loopLength>0&&written==size_t(loopLength)*(maxClips-clips.size()))running=false;
                        }else if(shouldCapture){running=false;bad=true;interrupted=true;}
                    }
                    float a=0,b=0;render(clips,clock/sr,true,anySolo,a,b,preview);l+=a;r+=b;
                    if(clickOn){const auto tick=vol*bank.sample(clock,settings);l+=tick;r+=tick;}
                    ++clock;
                    if(recording.load(std::memory_order_relaxed)){
                        ++loopTimeline;
                        if(loopLength>0&&clock==loopStart+loopLength)clock=loopStart-loopLead;
                    }
                    if(!recording.load()&&(previewEnd>=0?clock>=previewEnd:(endFrame>0&&clock>=endFrame))){running=false;}
                }
            }else if(clickOn){
                const float tick=vol*bank.sample(idleClock++,settings);l+=tick;r+=tick;
            }
            data[0][i]=l;if(channels>1)data[1][i]=r;
        }
        if(recording.load(std::memory_order_relaxed)){
            wavePeaks[waveBin].store(wavePeak,std::memory_order_relaxed);
            waveFrames.store(written,std::memory_order_release);
            uiLoopTimeline.store(loopTimeline,std::memory_order_release);
        }
        position.store(clock);
    }
    // All clips are control-thread accessible only after stop/finish.
    size_t clipCount()const noexcept{return clipCountAtomic.load();}
    const std::vector<Clip>& getClips()const noexcept{return clips;} // caller must ensure stopped
    bool addClip(Clip c) {
        if(isFileBusy()||isRunning()||isRecording()||c.size()==0||c.left.size()!=c.right.size()||!std::isfinite(c.rate)||c.rate<8000||c.rate>192000 || !std::isfinite(c.startSeconds) || std::abs(c.startSeconds)>36000 || !std::isfinite(c.gain)||!std::isfinite(c.pan))return false;
        std::lock_guard<std::mutex> lk(lock);
        if(clips.size()>=maxClips||c.size()>(maxBytes-usedBytesLocked())/(2*sizeof(float)))return false;
        c.gain=std::clamp(c.gain,0.f,2.f);c.pan=std::clamp(c.pan,-1.f,1.f);
        if(c.group<0)return false;
        if(c.group>0){nextGroup=std::max(nextGroup,c.group+1);if(c.adopted)for(auto& other:clips)if(other.group==c.group)other.adopted=false;}
        clips.push_back(std::move(c));clipCountAtomic.store(clips.size());return true;
    }
    bool removeClip(size_t i){
        if(isFileBusy()||isRunning()||isRecording())return false;
        std::lock_guard<std::mutex> lk(lock);
        if(i>=clips.size())return false;
        clips.erase(clips.begin()+i);preview=-1;
        clipCountAtomic.store(clips.size());return true;
    }
    bool clearSession(){
        if(isFileBusy()||isRunning()||isRecording())return false;
        std::lock_guard<std::mutex> lk(lock);clips.clear();clipCountAtomic=0;clock=0;position=0;nextTake=nextGroup=1;return true;
    }
    bool setMix(size_t i,float gain,float pan,bool mute,bool solo) {
        if(isFileBusy()||isRunning()||isRecording()||!std::isfinite(gain)||!std::isfinite(pan))return false;
        std::lock_guard<std::mutex> lk(lock);if(i>=clips.size())return false;
        auto& c=clips[i];c.gain=std::clamp(gain,0.f,2.f);c.pan=std::clamp(pan,-1.f,1.f);c.mute=mute;c.solo=solo;return true;
    }
    bool adopt(size_t i){
        if(isFileBusy()||isRunning()||isRecording())return false;
        std::lock_guard<std::mutex> lk(lock);if(i>=clips.size()||clips[i].group<=0||!clips[i].complete)return false;
        for(size_t j=0;j<clips.size();++j)if(clips[j].group==clips[i].group)clips[j].adopted=(i==j);
        return true;
    }
    bool previewTake(size_t i){
        if(isFileBusy()||isRunning()||isRecording()||rate.load()<=0)return false;
        std::lock_guard<std::mutex> lk(lock);if(i>=clips.size()||clips[i].size()==0)return false;
        preview=int(i);clock=int64_t(std::llround(std::max(0.0,clips[i].startSeconds)*rate.load()));position=clock;interrupted=false;bad=false;running=true;return true;
    }
    // Separate whole-session mix shares monitoring playback's renderer, but
    // excludes both click and live input unconditionally.
    static void render(const std::vector<Clip>& c,double t,bool backing,bool solo,float& l,float& r,int preview=-1) noexcept {
        const auto group=preview>=0&&size_t(preview)<c.size()?c[size_t(preview)].group:0;
        for(size_t n=0;n<c.size();++n){
            const auto& clip=c[n];
            const bool chosen=preview>=0&&size_t(preview)==n;
            if(!chosen&&(!clip.adopted||(group>0&&clip.group==group)||clip.mute||(solo&&!clip.solo)))continue;
            if(!backing&&clip.backing)continue;
            const auto index=(t-clip.startSeconds)*clip.rate;
            if(index<0||index>=double(clip.size()))continue;
            const auto i=size_t(index),j=std::min(i+1,clip.size()-1);
            const float frac=float(index-i);
            const float a=clip.left[i]+(clip.left[j]-clip.left[i])*frac,b=clip.right[i]+(clip.right[j]-clip.right[i])*frac;
            // A short symmetric edge fade prevents click at take boundaries.
            const float edge=float(std::max(0.0,std::min(1.0,std::min(index, double(clip.size()-1)-index)/std::max(1.0,clip.rate*.003))));
            const float g=std::clamp(clip.gain,0.f,2.f)*edge;
            if(finite(a))l+=a*g*(1-std::max(0.f,clip.pan));
            if(finite(b))r+=b*g*(1+std::min(0.f,clip.pan));
        }
    }
    bool importSession(std::vector<Clip> incoming){
        if(isFileBusy()||isRunning()||isRecording()||!clips.empty()||incoming.size()>maxClips)return false;
        std::lock_guard<std::mutex> lk(lock);size_t bytes=0;
        for(auto& c:incoming){if(c.size()==0||c.left.size()!=c.right.size()||!std::isfinite(c.rate)||c.rate<8000||c.rate>192000||!std::isfinite(c.startSeconds)||std::abs(c.startSeconds)>36000||!std::isfinite(c.gain)||!std::isfinite(c.pan)||c.group<0||c.group>1000000)return false;
            const size_t n=(c.left.capacity()+c.right.capacity())*sizeof(float);if(n>maxBytes-bytes)return false;bytes+=n;c.gain=std::clamp(c.gain,0.f,2.f);c.pan=std::clamp(c.pan,-1.f,1.f);}
        for(auto& c:incoming){nextGroup=std::max(nextGroup,c.group+1);clips.push_back(std::move(c));}
        nextTake=int(clips.size()+1);clipCountAtomic=clips.size();return true;
    }
    size_t availableFrames() {
        if(isFileBusy()||isRunning()||isRecording())return 0;
        std::lock_guard<std::mutex> lk(lock);return (maxBytes-usedBytesLocked())/(2*sizeof(float));
    }
private:
    size_t usedBytesLocked()const noexcept{
        size_t n=0;for(const auto& c:clips)n+=(c.left.capacity()+c.right.capacity())*sizeof(float);return std::min(n,maxBytes);
    }
    int64_t endFrameLocked(double sr)const noexcept{
        double end=0;for(const auto& c:clips)if(c.adopted)end=std::max(end,c.end());return int64_t(std::ceil(end*sr));
    }
    void stopLocked(bool complete) {
        if(recording.exchange(false)&&written>0){
            if(loopLength>0){
                const int group=nextGroup++;int part=0;
                for(size_t first=0;first<written&&clips.size()<maxClips;first+=size_t(loopLength)){
                    const auto length=std::min<size_t>(size_t(loopLength),written-first);
                    Clip c;c.rate=recordBuffer.rate;c.startSeconds=double(loopStart)/c.rate;c.group=group;
                    c.complete=length==size_t(loopLength); c.adopted=part==0&&c.complete;
                    c.name=recordBuffer.name+" / "+std::to_string(++part);
                    try {
                        c.left.assign(recordBuffer.left.begin()+first,recordBuffer.left.begin()+first+length);
                        c.right.assign(recordBuffer.right.begin()+first,recordBuffer.right.begin()+first+length);
                        clips.push_back(std::move(c));
                    }catch(...){bad=true;break;}
                }
            }else{
                recordBuffer.complete=complete;recordBuffer.adopted=complete;
                recordBuffer.left.resize(written);recordBuffer.right.resize(written);
                // Avoid retaining ten minutes of reserved memory for short takes.
                try{recordBuffer.left.shrink_to_fit();recordBuffer.right.shrink_to_fit();}catch(...){}
                clips.push_back(std::move(recordBuffer));
            }
        }
        recordBuffer=Clip{};written=0;loopLength=0;loopLead=0;loopCycleLength=0;loopCapturePhase=0;loopTimeline=0;uiLoopLength=0;uiLoopLead=0;uiLoopTimeline=0;countRemaining=0;interrupted=false;preview=-1;
        clipCountAtomic.store(clips.size());
    }
    std::mutex lock;
    std::atomic<double> rate{0};
    std::atomic<bool> running{false},recording{false},click{false},bad{false},interrupted{false};
    std::atomic<float> clickGain{.15f};
    std::atomic<bool> fileBusy{false};
    std::atomic<int> settingsWord{120|(4<<10)};
    std::atomic<int64_t> position{0},countRemaining{0};
    std::atomic<size_t> clipCountAtomic{0};
    ClickBank bank;ClickSettings settings;
    std::vector<Clip> clips;
    Clip recordBuffer;
    int64_t clock=0,idleClock=0,loopStart=0,loopLength=0,countLength=0;
    int64_t loopLead=0,loopCycleLength=0,loopCapturePhase=0,loopTimeline=0;
    std::atomic<int64_t> uiLoopLead{0},uiLoopLength{0},uiLoopTimeline{0};
    int takeLatency=0,nextTake=1,nextGroup=1,preview=-1;
    int64_t latencyRemaining=0;
    size_t written=0;
    std::array<std::atomic<float>,waveBins> wavePeaks{};
    std::atomic<size_t> waveFrames{0};
    size_t waveBin=0;
    float wavePeak=0;
};
}
