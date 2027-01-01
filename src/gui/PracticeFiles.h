#pragma once
#include <pch.h>
#include <stop_token>
#include "live/PracticeEngine.h"

namespace ToneLabPractice {
inline bool readWav(const juce::File& file,Clip& c,size_t limit,std::stop_token stop={}) {
    if(!file.existsAsFile()||file.hasFileExtension("wav")==false)return false;
    juce::AudioFormatManager fm;fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd(fm.createReaderFor(file));
    if(!rd||rd->numChannels<1||rd->numChannels>2||rd->sampleRate<8000||rd->sampleRate>192000||rd->lengthInSamples<1||uint64_t(rd->lengthInSamples)>limit)return false;
    try{c.left.resize(size_t(rd->lengthInSamples));c.right.resize(c.left.size());}catch(...){return false;}
    for(size_t pos=0;pos<c.size();pos+=16384){
        if(stop.stop_requested())return false;
        float* dest[]{c.left.data()+pos,c.right.data()+pos};
        if(!rd->read(dest,2,int64_t(pos),int(std::min<size_t>(16384,c.size()-pos))))return false;
    }
    if(rd->numChannels==1)std::copy(c.left.begin(),c.left.end(),c.right.begin());
    for(auto* samples:{&c.left,&c.right})for(auto& v:*samples)if(!finite(v))v=0;
    c.rate=rd->sampleRate;c.name=file.getFileNameWithoutExtension().toStdString();return true;
}
inline std::unique_ptr<juce::AudioFormatWriter> waveWriter(juce::File file,double rate,int bits){
    if(file.exists())return {};
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
    if(!stream||stream->failedToOpen())return {};
    juce::WavAudioFormat wav;
    auto writer=std::unique_ptr<juce::AudioFormatWriter>(wav.createWriterFor(stream.get(),rate,2,bits,{},0));
    if(writer)stream.release();
    return writer;
}
inline bool writeClip(const juce::File& file,const Clip& c,std::stop_token stop={}) {
    if(file.exists())return false;juce::TemporaryFile tmp(file);
    auto writer=waveWriter(tmp.getFile(),c.rate,32);if(!writer)return false;
    for(size_t pos=0;pos<c.size();pos+=16384){
        if(stop.stop_requested())return false;
        const float* src[]{c.left.data()+pos,c.right.data()+pos};
        if(!writer->writeFromFloatArrays(src,2,int(std::min<size_t>(16384,c.size()-pos))))return false;
    }
    writer.reset();return !stop.stop_requested()&&!file.exists()&&tmp.overwriteTargetFileWithTemporary();
}
inline double mixEnd(const std::vector<Clip>& clips,bool backing) {
    double t=0;for(const auto& c:clips)if(c.adopted&&!c.mute&&(backing||!c.backing))t=std::max(t,c.end());
    return t;
}
inline bool exportMix(const juce::File& file,const std::vector<Clip>& clips,bool backing,double rate,bool& levelAdjusted,std::stop_token stop={}){
    const auto frames=int64_t(std::ceil(mixEnd(clips,backing)*rate));
    // WAV 24 bit stereo, RIFF <4 GiB and no accidental hour-long allocation.
    if(rate<8000||rate>192000||frames<1||frames>600000000)return false;
    const bool solo=std::any_of(clips.begin(),clips.end(),[backing](const Clip& c){return c.solo&&c.adopted&&!c.mute&&(backing||!c.backing);});
    float peak=0;
    for(int64_t i=0;i<frames;++i){if((i&4095)==0&&stop.stop_requested())return false;float l=0,r=0;Engine::render(clips,i/rate,backing,solo,l,r);peak=std::max({peak,std::abs(l),std::abs(r)});}
    const float scale=peak>.98f?.98f/peak:1.f;levelAdjusted=scale<1;
    if(file.exists())return false;juce::TemporaryFile tmp(file);
    auto writer=waveWriter(tmp.getFile(),rate,24);if(!writer)return false;
    std::array<float,2048> left{},right{};
    const float* src[]{left.data(),right.data()};
    for(int64_t pos=0;pos<frames;pos+=int64_t(left.size())){
        if(stop.stop_requested())return false;
        int count=int(std::min<int64_t>(int64_t(left.size()),frames-pos));
        for(int j=0;j<count;++j){float l=0,r=0;Engine::render(clips,(pos+j)/rate,backing,solo,l,r);left[size_t(j)]=l*scale;right[size_t(j)]=r*scale;}
        if(!writer->writeFromFloatArrays(src,2,count))return false;
    }
    writer.reset();return !stop.stop_requested()&&!file.exists()&&tmp.overwriteTargetFileWithTemporary();
}
inline bool saveSession(const juce::File& folder,const std::vector<Clip>& clips,ClickSettings settings,std::stop_token stop={}) {
    if(clips.empty()||folder.exists()||folder.createDirectory().failed())return false;
    juce::XmlElement root("ToneLabPractice");
    root.setAttribute("version",2);root.setAttribute("bpm",settings.bpm);root.setAttribute("beats",settings.beats);
    root.setAttribute("style",settings.style);root.setAttribute("countIn",settings.countIn);
    int index=0;
    for(const auto& c:clips){
        const auto name="track-"+juce::String(++index)+".wav";
        if(stop.stop_requested()||!writeClip(folder.getChildFile(name),c,stop))return false;
        auto* item=root.createNewChildElement("Track");
        item->setAttribute("file",name);item->setAttribute("name",juce::String::fromUTF8(c.name.c_str()));
        item->setAttribute("start",c.startSeconds);item->setAttribute("gain",double(c.gain));item->setAttribute("pan",double(c.pan));
        item->setAttribute("mute",c.mute);item->setAttribute("solo",c.solo);item->setAttribute("backing",c.backing);
        item->setAttribute("complete",c.complete);item->setAttribute("group",c.group);item->setAttribute("adopted",c.adopted);
    }
    // Manifest written only after all source clips; partial output stays clearly incomplete.
    juce::TemporaryFile temp(folder.getChildFile("session.xml"));
    if(stop.stop_requested()||!root.writeTo(temp.getFile()))return false;
    return temp.overwriteTargetFileWithTemporary();
}
inline bool readSession(const juce::File& manifest,std::vector<Clip>& clips,ClickSettings& settings,std::stop_token stop={}) {
    if(!manifest.existsAsFile()||manifest.getSize()>1024*1024)return false;
    auto xml=juce::XmlDocument::parse(manifest);
    if(!xml||!xml->hasTagName("ToneLabPractice")||(xml->getIntAttribute("version")!=1&&xml->getIntAttribute("version")!=2))return false;
    settings={xml->getIntAttribute("bpm"),xml->getIntAttribute("beats"),xml->getIntAttribute("style"),xml->getIntAttribute("countIn")};
    const bool legacy=xml->getIntAttribute("version")==1;
    if(settings.bpm<30||settings.bpm>300||settings.beats<2||settings.beats>12||settings.style<0||settings.style>4||settings.countIn<0||settings.countIn>(legacy?2:24))return false;
    if(legacy)settings.countIn*=settings.beats;
    size_t left=Engine::maxBytes/(2*sizeof(float));
    auto folder=manifest.getParentDirectory();int expectedIndex=0;std::vector<Clip> next;
    for(auto* e:xml->getChildIterator()){
        if(!e->hasTagName("Track")||next.size()>=Engine::maxClips)return false;
        const auto name="track-"+juce::String(++expectedIndex)+".wav";
        if(e->getStringAttribute("file")!=name)return false;
        const auto file=folder.getChildFile(name);
        if(file.isSymbolicLink())return false;
        Clip c;if(stop.stop_requested()||!readWav(file,c,left,stop))return false;left-=c.size();
        c.name=e->getStringAttribute("name").substring(0,256).toStdString();
        c.startSeconds=e->getDoubleAttribute("start");c.gain=float(e->getDoubleAttribute("gain"));c.pan=float(e->getDoubleAttribute("pan"));
        c.mute=e->getBoolAttribute("mute");c.solo=e->getBoolAttribute("solo");c.backing=e->getBoolAttribute("backing");
        c.complete=e->getBoolAttribute("complete");c.group=e->getIntAttribute("group");c.adopted=e->getBoolAttribute("adopted");
        if(c.group<0||c.group>1000000||!std::isfinite(c.startSeconds)||std::abs(c.startSeconds)>36000||!std::isfinite(c.gain)||!std::isfinite(c.pan))return false;
        if(c.group>0&&c.adopted)for(const auto& prev:next)if(prev.group==c.group&&prev.adopted)return false;
        if(!c.complete&&c.adopted)return false;
        next.push_back(std::move(c));
    }
    if(next.empty())return false;
    clips=std::move(next);return true;
}
}
