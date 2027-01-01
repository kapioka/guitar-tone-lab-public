// Derive display-only routing roles from the actual audio graph, not saved labels.
// -1 = input, -2 = output, non-negative IDs are current processor indices.
#pragma once
#include <pch.h>
#include "processors/chain/ProcessorChain.h"
#include <vector>

namespace ToneLabRouting
{
inline constexpr int input=-1,output=-2,invalid=-3;
enum class Role { Normal, Dry, Send, Wet, Return };
struct Edge
{
    int from=invalid,to=invalid,outPort=0,inPort=0;
    Role role=Role::Normal;
};
struct Loop
{
    int source=invalid,mixer=invalid,send=invalid;
    std::vector<int> wetNodes;
};
struct Snapshot{std::vector<Edge> edges;std::vector<Loop> loops;};
inline constexpr auto loopMarker="tone_lab_internal_loop";
struct PortGroup {BaseProcessor* source=nullptr;BaseProcessor* send=nullptr;BaseProcessor* mixer=nullptr;};
inline bool uniqueMainAudioOutput(const BaseProcessor* p)
{
    if(p==nullptr||p->getNumOutputs()<1||p->getOutputPortType(0)!=PortType::audio)return false;
    for(int i=1;i<p->getNumOutputs();++i)if(p->getOutputPortType(i)==PortType::audio)return false;
    return true;
}
inline std::vector<PortGroup> portGroups(ProcessorChain& chain)
{
    std::vector<PortGroup> groups;
    for(auto* send:chain.getProcessors())
    {
        const auto tag=send->getVTS().state.getProperty(loopMarker).toString();
        if(tag.isEmpty()||send->getName()!="Clean Gain"||send->getNumOutputs()!=1)continue;
        BaseProcessor* mixer=nullptr;int sameTag=0;
        for(auto* p:chain.getProcessors())
            if(p->getVTS().state.getProperty(loopMarker).toString()==tag)
            {++sameTag;if(p->getName()=="Mixer")mixer=p;}
        if(sameTag!=2||mixer==nullptr||mixer->getNumInputs()!=4||mixer->getNumOutputs()!=1)continue;
        // Both real hidden nodes must be fed by the same physical source port.
        // Ignore unsupported/ambiguous graphs and show the original real nodes.
        BaseProcessor* source=nullptr;int sourceCount=0;
        for(auto* p:chain.getProcessors())
        {
            if(p==send||p==mixer||!uniqueMainAudioOutput(p)||p->getNumOutputConnections(0)!=2)continue;
            bool toSend=false,toDry=false;
            for(int n=0;n<2;++n)
            {
                const auto& c=p->getOutputConnection(0,n);
                toSend|=c.endProc==send&&c.endPort==0;
                toDry|=c.endProc==mixer&&c.endPort==0;
            }
            if(toSend&&toDry){source=p;++sourceCount;}
        }
        if(sourceCount!=1)continue;
        // Never hide a user cable plugged into auxiliary mixer inputs.
        bool extraReturn=false;
        for(auto* p:chain.getProcessors())
            for(int port=0;port<p->getNumOutputs();++port)
                for(int n=0;n<p->getNumOutputConnections(port);++n)
                {
                    const auto& c=p->getOutputConnection(port,n);
                    if(c.endProc==mixer&&c.endPort>=2)extraReturn=true;
                }
        auto& inputProc=chain.getInputProcessor();
        for(int port=0;port<inputProc.getNumOutputs();++port)
            for(int n=0;n<inputProc.getNumOutputConnections(port);++n)
                {const auto& c=inputProc.getOutputConnection(port,n);if(c.endProc==mixer&&c.endPort>=2)extraReturn=true;}
        if(extraReturn)continue;
        groups.push_back({source,send,mixer});
    }
    // Nested group ownership would hide a source that another group needs.
    // Leave those graphs expanded, preserving every cable.
    std::vector<PortGroup> result;
    for(const auto& g:groups)
    {
        bool conflict=false;
        for(const auto& other:groups)
            if(other.source!=g.source&&(g.source==other.send||g.source==other.mixer||other.source==g.send||other.source==g.mixer))conflict=true;
        if(!conflict)result.push_back(g);
    }
    return result;
}
inline int id(ProcessorChain& c,const BaseProcessor* p)
{
    if(p==&c.getInputProcessor())return input;
    if(p==&c.getOutputProcessor())return output;
    const int i=c.getProcessors().indexOf(p);
    return i>=0?i:invalid;
}
inline BaseProcessor* proc(ProcessorChain& c,int index)
{
    if(index==input)return &c.getInputProcessor();
    if(index==output)return &c.getOutputProcessor();
    return index>=0&&index<c.getProcessors().size()?c.getProcessors()[index]:nullptr;
}
inline juce::Colour colour(Role role)
{
    switch(role)
    {
        case Role::Dry:return juce::Colour(0xFFE9AF64);
        case Role::Send:case Role::Wet:return juce::Colour(0xFF69CBE7);
        case Role::Return:return juce::Colour(0xFF7BE2AC);
        default:return juce::Colour(0xFFB1B0A9);
    }
}
inline Snapshot inspect(ProcessorChain& chain)
{
    Snapshot result;
    auto collect=[&](BaseProcessor& p)
    {
        const int source=id(chain,&p);
        for(int port=0;port<p.getNumOutputs();++port)
        {
            if(p.getOutputPortType(port)!=PortType::audio)continue;
            for(int n=0;n<p.getNumOutputConnections(port);++n)
            {
                const auto& c=p.getOutputConnection(port,n);
                if(c.endProc==nullptr||c.endPort<0||c.endPort>=c.endProc->getNumInputs()||
                   c.endProc->getInputPortType(c.endPort)!=PortType::audio)continue;
                const int target=id(chain,c.endProc);
                if(source!=invalid&&target!=invalid)result.edges.push_back({source,target,port,c.endPort,Role::Normal});
            }
        }
    };
    collect(chain.getInputProcessor());
    for(auto* p:chain.getProcessors())if(p!=nullptr)collect(*p);

    // A loop is labelled only for an unambiguous dry wire into mixer input 1
    // and exactly one alternate path from that same source to input 2.
    // Arbitrary/nested/ambiguous graphs still retain their real edges, unlabelled.
    for(int mixer=0;mixer<chain.getProcessors().size();++mixer)
    {
        const auto* m=chain.getProcessors()[mixer];if(m==nullptr||m->getName()!="Mixer")continue;
        int dry=-1,ret=-1;
        for(int i=0;i<int(result.edges.size());++i)
        {
            const auto& e=result.edges[size_t(i)];
            if(e.to==mixer&&e.inPort==0)dry=dry==-1?i:-2;
            if(e.to==mixer&&e.inPort==1)ret=ret==-1?i:-2;
        }
        if(dry<0||ret<0)continue;
        const auto source=result.edges[size_t(dry)].from;
        const auto endpoint=result.edges[size_t(ret)].from;
        if(source==endpoint)continue;
        std::vector<int> visited,path,accepted;
        int solutions=0,visits=0;
        auto search=[&](auto&& self,int node)->void
        {
            if(++visits>1024){solutions=2;return;}
            if(solutions>1||node==mixer||node==output||std::find(visited.begin(),visited.end(),node)!=visited.end())return;
            if(node==endpoint){++solutions;if(solutions==1)accepted=path;return;}
            visited.push_back(node);
            for(int j=0;j<int(result.edges.size())&&solutions<2;++j)
            {
                const auto& e=result.edges[size_t(j)];
                if(e.from==node&&e.to!=mixer)
                {
                    path.push_back(j);self(self,e.to);path.pop_back();
                }
            }
            visited.pop_back();
        };
        search(search,source);
        if(solutions!=1||accepted.empty())continue;
        // Two different output ports are not a shared dry/send signal.
        if(result.edges[size_t(accepted.front())].outPort!=result.edges[size_t(dry)].outPort)continue;
        if(result.edges[size_t(dry)].role!=Role::Normal||result.edges[size_t(ret)].role!=Role::Normal||
           std::any_of(accepted.begin(),accepted.end(),[&](int j){return result.edges[size_t(j)].role!=Role::Normal;}))continue;
        Loop loop;loop.source=source;loop.mixer=mixer;
        for(size_t n=0;n<accepted.size();++n)
        {
            auto& e=result.edges[size_t(accepted[n])];e.role=n==0?Role::Send:Role::Wet;
            loop.wetNodes.push_back(e.to);
        }
        loop.send=loop.wetNodes.front();
        result.edges[size_t(dry)].role=Role::Dry;result.edges[size_t(ret)].role=Role::Return;
        result.loops.push_back(std::move(loop));
    }
    return result;
}
inline Role role(const Snapshot& graph,int from,int to,int outPort,int inPort)
{
    for(const auto& e:graph.edges)if(e.from==from&&e.to==to&&e.outPort==outPort&&e.inPort==inPort)return e.role;
    return Role::Normal;
}
inline bool supportsSourcePorts(ProcessorChain& chain,BaseProcessor* source)
{
    return source!=nullptr&&chain.getProcessors().contains(source)&&!source->getVTS().state.hasProperty(loopMarker)&&
           uniqueMainAudioOutput(source);
}
inline bool canCreateSourcePorts(ProcessorChain& chain,BaseProcessor* source)
{
    if(!supportsSourcePorts(chain,source)||source->getNumOutputConnections(0)>1)return false;
    for(const auto& g:portGroups(chain))if(g.source==source)return false;
    if(source->getNumOutputConnections(0)==0)return true;
    const auto& dry=source->getOutputConnection(0,0);
    return dry.endProc!=nullptr&&dry.endProc!=source&&dry.endPort>=0&&dry.endPort<dry.endProc->getNumInputs()&&
           dry.endProc->getInputPortType(dry.endPort)==PortType::audio;
}
inline bool reaches(ProcessorChain& chain,BaseProcessor* from,BaseProcessor* target)
{
    std::vector<BaseProcessor*> stack{from},seen;
    while(!stack.empty())
    {
        auto* p=stack.back();stack.pop_back();
        if(p==nullptr||std::find(seen.begin(),seen.end(),p)!=seen.end())continue;
        if(p==target)return true;seen.push_back(p);
        for(int i=0;i<p->getNumOutputs();++i)for(int n=0;n<p->getNumOutputConnections(i);++n)
            stack.push_back(p->getOutputConnection(i,n).endProc);
    }
    return false;
}
inline bool inputOccupied(ProcessorChain& chain,BaseProcessor* target,int port)
{
    auto check=[&](BaseProcessor* p)
    {
        for(int i=0;i<p->getNumOutputs();++i)for(int n=0;n<p->getNumOutputConnections(i);++n)
        {const auto& c=p->getOutputConnection(i,n);if(c.endProc==target&&c.endPort==port)return true;}
        return false;
    };
    if(check(&chain.getInputProcessor()))return true;
    for(auto* p:chain.getProcessors())if(check(p))return true;
    return false;
}
inline bool validInitialPortConnection(ProcessorChain& chain,BaseProcessor* source,BaseProcessor* peer,int port,bool returning)
{
    if(!canCreateSourcePorts(chain,source)||peer==nullptr||peer==source||!chain.getProcessors().contains(peer))return false;
    if(returning)
    {
        if(port<0||port>=peer->getNumOutputs()||peer->getOutputPortType(port)!=PortType::audio)return false;
        // The wet return must not come from downstream of the new mixer.
        if(source->getNumOutputConnections(0)==1&&reaches(chain,source->getOutputConnection(0,0).endProc,peer))return false;
    }
    else if(port<0||port>=peer->getNumInputs()||peer->getInputPortType(port)!=PortType::audio||inputOccupied(chain,peer,port)||reaches(chain,peer,source))return false;
    return true;
}
inline bool eligible(ProcessorChain& chain,BaseProcessor* effect,ConnectionInfo* incoming=nullptr,ConnectionInfo* outgoing=nullptr,bool* danglingBranch=nullptr,const Snapshot* existingGraph=nullptr)
{
    if(effect==nullptr||!chain.getProcessors().contains(effect)||effect->getNumInputs()!=1||effect->getNumOutputs()!=1||
        effect->getInputPortType(0)!=PortType::audio||effect->getOutputPortType(0)!=PortType::audio||
        effect->getNumOutputConnections(0)>1)return false;
    int count=0;ConnectionInfo in{};
    auto check=[&](BaseProcessor* p)
    {
        for(int i=0;i<p->getNumOutputs();++i)for(int n=0;n<p->getNumOutputConnections(i);++n)
        {
            const auto& c=p->getOutputConnection(i,n);
            if(c.endProc==effect&&c.endPort==0){++count;in=c;}
        }
    };
    check(&chain.getInputProcessor());for(auto* p:chain.getProcessors())check(p);
    if(count!=1||in.startProc==nullptr||in.startProc->getOutputPortType(in.startPort)!=PortType::audio)return false;
    // A user may already have dragged a send cable to the effect, leaving its
    // output dangling because the downstream destination's only input is occupied.
    // Only a unique, existing dry cable from the same source port may be rerouted.
    // Ambiguous/unconnected branches must never be guessed or disconnected.
    const bool dangling=effect->getNumOutputConnections(0)==0;
    ConnectionInfo out{};
    if(dangling)
    {
        int dryCount=0;
        for(int n=0;n<in.startProc->getNumOutputConnections(in.startPort);++n)
        {
            const auto& e=in.startProc->getOutputConnection(in.startPort,n);
            if(e.endProc==effect&&e.endPort==0)continue;
            ++dryCount;out=e;
        }
        if(dryCount!=1||out.endProc==in.startProc)return false;
    }
    else out=effect->getOutputConnection(0,0);
    if(out.endProc==nullptr||out.endProc==effect||out.endPort<0||out.endPort>=out.endProc->getNumInputs()||
        out.endProc->getInputPortType(out.endPort)!=PortType::audio)return false;
    // Avoid creating a second dry branch inside an already detected loop by accident.
    const auto localGraph=existingGraph==nullptr?inspect(chain):Snapshot{};
    const auto& graph=existingGraph==nullptr?localGraph:*existingGraph;
    const int effectId=id(chain,effect);
    for(const auto& l:graph.loops)if(std::find(l.wetNodes.begin(),l.wetNodes.end(),effectId)!=l.wetNodes.end())return false;
    if(incoming)*incoming=in;
    if(outgoing)*outgoing=out;
    if(danglingBranch)*danglingBranch=dangling;
    return true;
}
inline bool canRepairLegacyReturn(ProcessorChain& chain,BaseProcessor* source,BaseProcessor* wet,int port)
{
    if(source==nullptr||wet==nullptr||port!=0||!supportsSourcePorts(chain,source))return false;
    ConnectionInfo incoming{},outgoing{};bool dangling=false;
    return eligible(chain,wet,&incoming,&outgoing,&dangling)&&dangling&&incoming.startProc==source;
}
}
