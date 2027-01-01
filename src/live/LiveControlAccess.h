// Message-thread-only value snapshots for the actual preloaded performance graph.
// No UI-owned graph/parameter pointers, no structural edits, no audio callback work.
#pragma once
#include <pch.h>
#include "processors/chain/ProcessorChain.h"
#include "gui/InternalRoutingModel.h"
#include "live/SceneSlotStore.h"
#include <vector>

namespace ToneLabLiveControls
{
struct Parameter
{
    juce::String id, name, display;
    float normalised = 0.0f;
    bool power = false;
    float physical = 0.0f, minimum = 0.0f, maximum = 1.0f, interval = 0.0f, skew = 1.0f;
    juce::String unit;
};
struct Pedal
{
    int index = -1;
    juce::String name;
    std::vector<Parameter> parameters;
    int visualOrder = 0;
    bool audioPath = false;
};
struct Snapshot
{
    uint64_t generation = 0;
    int slot = -1;
    std::vector<Pedal> pedals;
    ToneLabRouting::Snapshot routing;
};
inline bool onMessageThread()
{
    auto* manager = juce::MessageManager::getInstanceWithoutCreating();
    return manager != nullptr && manager->isThisTheMessageThread();
}
inline bool allowed(const juce::RangedAudioParameter& p)
{
    return p.paramID == "on_off"
        || dynamic_cast<const chowdsp::FloatParameter*>(&p) != nullptr
        || dynamic_cast<const juce::AudioParameterFloat*>(&p) != nullptr;
}
inline Snapshot snapshot(ProcessorChain& chain, uint64_t generation, int slot)
{
    Snapshot result { generation, slot, {}, {} };
    if (!onMessageThread()) return {};
    const auto& processors = chain.getProcessors();
    // Follow the actual audio connections, not module creation order. Branches are
    // visited once, and modulation/unconnected modules remain accessible at the end.
    std::vector<BaseProcessor*> ordered;
    auto* input=&chain.getInputProcessor();
    auto* output=&chain.getOutputProcessor();
    std::vector<BaseProcessor*> seen;
    auto visit=[&](auto&& self, BaseProcessor* node)->void
    {
        if(node==nullptr||std::find(seen.begin(),seen.end(),node)!=seen.end())return;
        seen.push_back(node);
        if(node!=input&&node!=output&&processors.contains(node))ordered.push_back(node);
        for(int port=0;port<node->getNumOutputs();++port)
            if(node->getOutputPortType(port)==PortType::audio)
                for(int k=0;k<node->getNumOutputConnections(port);++k)
                {
                    const auto& wire=node->getOutputConnection(port,k);
                    if(wire.endProc!=nullptr&&wire.endPort>=0&&wire.endPort<wire.endProc->getNumInputs()
                       &&wire.endProc->getInputPortType(wire.endPort)==PortType::audio)self(self,wire.endProc);
                }
    };
    visit(visit,input);
    const auto audioCount=ordered.size();
    for(auto* proc:processors)if(std::find(ordered.begin(),ordered.end(),proc)==ordered.end())ordered.push_back(proc);
    for (size_t order=0;order<ordered.size();++order)
    {
        auto* proc=ordered[order];
        if (proc == nullptr) continue;
        Pedal pedal { processors.indexOf(proc), proc->getName(), {}, int(order+1), order<audioCount };
        for (auto* candidate : proc->getParameters())
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*>(candidate);
            if (p == nullptr || !allowed(*p)) continue;
            const auto value = p->getValue();
            if (!ToneLabScenes::finiteNormalised(value)) continue;
            const auto range = p->getNormalisableRange();
            pedal.parameters.push_back({p->paramID, p->name, p->getText(value, 64), value, p->paramID == "on_off",
                p->convertFrom0to1(value), range.start, range.end, range.interval, range.skew, p->getLabel()});
        }
        result.pedals.push_back(std::move(pedal));
    }
    result.routing=ToneLabRouting::inspect(chain);
    return result;
}
inline bool set(ProcessorChain& chain, int index, const juce::String& expectedName,
                const juce::String& parameterID, float normalised)
{
    if (!onMessageThread() || !ToneLabScenes::finiteNormalised(normalised)) return false;
    auto& processors = chain.getProcessors();
    if (index < 0 || index >= processors.size()) return false;
    auto* proc = processors[index];
    if (proc == nullptr || proc->getName() != expectedName) return false;
    auto* param = proc->getVTS().getParameter(parameterID);
    if (param == nullptr || !allowed(*param)) return false;
    param->beginChangeGesture();
    param->setValueNotifyingHost(normalised);
    param->endChangeGesture();
    return true;
}
inline bool setPhysical(ProcessorChain& chain,int index,const juce::String& expectedName,
                        const juce::String& parameterID,float value)
{
    if(!onMessageThread() || (std::bit_cast<uint32_t>(value)&0x7f800000u)==0x7f800000u) return false;
    auto& processors=chain.getProcessors();
    if(index<0||index>=processors.size())return false;
    auto* proc=processors[index];
    if(proc==nullptr||proc->getName()!=expectedName)return false;
    auto* param=proc->getVTS().getParameter(parameterID);
    if(param==nullptr||!allowed(*param))return false;
    const auto range=param->getNormalisableRange();
    if(value<range.start||value>range.end)return false;
    return set(chain,index,expectedName,parameterID,param->convertTo0to1(value));
}
inline juce::RangedAudioParameter* findParameter(ProcessorChain& chain,int index,const juce::String& expectedName,const juce::String& id)
{
    if(!onMessageThread())return nullptr;
    auto& processors=chain.getProcessors();if(index<0||index>=processors.size())return nullptr;
    auto* proc=processors[index];if(proc==nullptr||proc->getName()!=expectedName)return nullptr;
    auto* p=proc->getVTS().getParameter(id);return p!=nullptr&&allowed(*p)?p:nullptr;
}
inline juce::String textForPhysical(juce::RangedAudioParameter& p,float v)
{
    auto text=p.getText(p.convertTo0to1(v),48);
    // Keep meaningful native units and decimals; compact only insignificant
    // trailing zeroes if the native format would exceed a pedal value box.
    if(text.length()>8)
    {
        if(text.contains(".00 "))text=text.replace(".00 "," ");
        else if(text.contains(".0 "))text=text.replace(".0 "," ");
    }
    return text;
}
inline std::optional<float> physicalForText(juce::RangedAudioParameter& p,const juce::String& text)
{
    if(!text.containsAnyOf("0123456789")&&!text.containsIgnoreCase("inf"))return std::nullopt;
    const auto normalised=p.getValueForText(text);
    if(!ToneLabScenes::finiteNormalised(normalised))return std::nullopt;
    return p.convertFrom0to1(normalised);
}
}
