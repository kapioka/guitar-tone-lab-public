#include "ProcessorChainActionHelper.h"
#include "ProcessorChainActions.h"
#include "gui/InternalRoutingModel.h"

ProcessorChainActionHelper::ProcessorChainActionHelper (ProcessorChain& thisChain) : chain (thisChain),
                                                                                     um (chain.um)
{
    chain.procStore.addProcessorCallback = [this] (auto newProc)
    { addProcessor (std::move (newProc)); };
    chain.procStore.replaceProcessorCallback = [this] (auto newProc, auto procToReplace)
    { replaceProcessor (std::move (newProc), procToReplace); };
    chain.procStore.replaceConnectionWithProcessorCallback = [this] (auto newProc, auto connectionInfo)
    { replaceConnectionWithProcessor (std::move (newProc), connectionInfo); };
}

ProcessorChainActionHelper::~ProcessorChainActionHelper() = default;

std::optional<ProcessorChainActionHelper::ParallelLoopResult> ProcessorChainActionHelper::createParallelLoop(BaseProcessor* effect,bool preserveDryUnity)
{
    auto* manager=juce::MessageManager::getInstanceWithoutCreating();
    if(manager==nullptr||!manager->isThisTheMessageThread())return std::nullopt;
    ConnectionInfo incoming{},outgoing{};
    if(!ToneLabRouting::eligible(chain,effect,&incoming,&outgoing))return std::nullopt;
    auto send=chain.getProcStore().createProcByName("Clean Gain");
    auto mixer=chain.getProcStore().createProcByName("Mixer");
    if(send==nullptr||mixer==nullptr||send->getNumInputs()!=1||send->getNumOutputs()!=1||
       mixer->getNumInputs()<2||mixer->getNumOutputs()!=1)return std::nullopt;
    auto setDb=[](BaseProcessor& p,const juce::String& parameter,float value)
    {
        if(auto* q=p.getVTS().getParameter(parameter)){q->setValueNotifyingHost(q->convertTo0to1(value));return true;}
        return false;
    };
    // Do not modify any parameters of the original effect. Conservative branch
    // levels allow auditioning the new route without a sudden coherent sum boost.
    um->beginNewTransaction("SEND / RETURN");
    if(!setDb(*send,"gain",0.f)||!setDb(*mixer,"gain0",preserveDryUnity?0.f:-3.f)||!setDb(*mixer,"gain1",-12.f))
    {um->undoCurrentTransactionOnly();return std::nullopt;}
    // Flush APVTS parameter values into the same undo transaction. Otherwise
    // the asynchronous first tree write can become a separate later undo step.
    send->getVTS().copyState();mixer->getVTS().copyState();
    // The group marker is copied with the actual nodes' XML, and never modifies
    // the original source or user presets until explicitly saved.
    const auto group=juce::Uuid().toString();
    send->getVTS().state.setProperty(ToneLabRouting::loopMarker,group,nullptr);
    mixer->getVTS().state.setProperty(ToneLabRouting::loopMarker,group,nullptr);
    auto* sendPtr=send.get();auto* mixPtr=mixer.get();
    bool success=um->perform(new AddOrRemoveProcessor(chain,std::move(send)))&&
        um->perform(new AddOrRemoveProcessor(chain,std::move(mixer)))&&
        um->perform(new AddOrRemoveConnection(chain,ConnectionInfo(incoming),true))&&
        um->perform(new AddOrRemoveConnection(chain,ConnectionInfo(outgoing),true))&&
        um->perform(new AddOrRemoveConnection(chain,{incoming.startProc,incoming.startPort,sendPtr,0}))&&
        um->perform(new AddOrRemoveConnection(chain,{sendPtr,0,effect,0}))&&
        um->perform(new AddOrRemoveConnection(chain,{incoming.startProc,incoming.startPort,mixPtr,0}))&&
        um->perform(new AddOrRemoveConnection(chain,{effect,0,mixPtr,1}))&&
        um->perform(new AddOrRemoveConnection(chain,{mixPtr,0,outgoing.endProc,outgoing.endPort}));
    if(!success){um->undoCurrentTransactionOnly();return std::nullopt;}
    um->beginNewTransaction();
    return ParallelLoopResult{sendPtr,mixPtr};
}

std::optional<ProcessorChainActionHelper::ParallelLoopResult> ProcessorChainActionHelper::createParallelPorts(BaseProcessor* source,BaseProcessor* peer,int peerPort,bool returning)
{
    auto* manager=juce::MessageManager::getInstanceWithoutCreating();
    if(manager==nullptr||!manager->isThisTheMessageThread()||!ToneLabRouting::canCreateSourcePorts(chain,source))return std::nullopt;
    if(peer!=nullptr&&!ToneLabRouting::validInitialPortConnection(chain,source,peer,peerPort,returning))return std::nullopt;
    const bool hasDry=source->getNumOutputConnections(0)==1;
    ConnectionInfo dry{};
    if(hasDry)dry=source->getOutputConnection(0,0);
    auto* destination=dry.endProc;const int destinationPort=dry.endPort;
    auto send=chain.getProcStore().createProcByName("Clean Gain");
    auto mixer=chain.getProcStore().createProcByName("Mixer");
    if(send==nullptr||mixer==nullptr||send->getNumInputs()!=1||send->getNumOutputs()!=1||mixer->getNumInputs()!=4||mixer->getNumOutputs()!=1)return std::nullopt;
    auto setDb=[](BaseProcessor& p,const juce::String& id,float db)
    {if(auto* q=p.getVTS().getParameter(id)){q->setValueNotifyingHost(q->convertTo0to1(db));return true;}return false;};
    um->beginNewTransaction("SEND / RETURN ports");
    // No wet leg yet: dry stays unity, and the new return is attenuated.
    if(!setDb(*send,"gain",0.f)||!setDb(*mixer,"gain0",0.f)||!setDb(*mixer,"gain1",-12.f))
    {um->undoCurrentTransactionOnly();return std::nullopt;}
    send->getVTS().copyState();mixer->getVTS().copyState();
    const auto tag=juce::Uuid().toString();
    send->getVTS().state.setProperty(ToneLabRouting::loopMarker,tag,nullptr);
    mixer->getVTS().state.setProperty(ToneLabRouting::loopMarker,tag,nullptr);
    auto* s=send.get();auto* m=mixer.get();
    const bool ok=um->perform(new AddOrRemoveProcessor(chain,std::move(send)))&&
      um->perform(new AddOrRemoveProcessor(chain,std::move(mixer)))&&
      (!hasDry||um->perform(new AddOrRemoveConnection(chain,std::move(dry),true)))&&
      um->perform(new AddOrRemoveConnection(chain,{source,0,s,0}))&&
      um->perform(new AddOrRemoveConnection(chain,{source,0,m,0}))&&
      (!hasDry||um->perform(new AddOrRemoveConnection(chain,{m,0,destination,destinationPort})))&&
      (peer==nullptr||(returning?um->perform(new AddOrRemoveConnection(chain,{peer,peerPort,m,1})):
                                 um->perform(new AddOrRemoveConnection(chain,{s,0,peer,peerPort}))));
    if(!ok){um->undoCurrentTransactionOnly();return std::nullopt;}
    um->beginNewTransaction();
    return ParallelLoopResult{s,m};
}

void ProcessorChainActionHelper::addProcessor (BaseProcessor::Ptr newProc)
{
    if (newProc == nullptr)
    {
        jassertfalse; // unable to create this processor!
        return;
    }
    else
    {
        um->beginNewTransaction();
        um->perform (new AddOrRemoveProcessor (chain, std::move (newProc)));
    }
}

void ProcessorChainActionHelper::replaceConnectionWithProcessor (BaseProcessor::Ptr newProc, ConnectionInfo& connectionInfo)
{
    um->beginNewTransaction();

    um->perform (new AddOrRemoveConnection (chain, { connectionInfo.startProc, connectionInfo.startPort, connectionInfo.endProc, connectionInfo.endPort }, true));

    auto newProcRaw = newProc.get();
    um->perform (new AddOrRemoveProcessor (chain, std::move (newProc)));

    um->perform (new AddOrRemoveConnection (chain, { connectionInfo.startProc, connectionInfo.startPort, newProcRaw, 0 }));
    um->perform (new AddOrRemoveConnection (chain, { newProcRaw, 0, connectionInfo.endProc, connectionInfo.endPort }));
}

static void removeConnections (BaseProcessor* startProc, const BaseProcessor* endProc, UndoManager* um, ProcessorChain& chain)
{
    for (int portIdx = 0; portIdx < startProc->getNumOutputs(); ++portIdx)
    {
        int numConnections = startProc->getNumOutputConnections (portIdx);
        for (int cIdx = numConnections - 1; cIdx >= 0; --cIdx)
        {
            auto connection = startProc->getOutputConnection (portIdx, cIdx);
            if (connection.endProc == endProc)
                um->perform (new AddOrRemoveConnection (chain, std::move (connection), true));
        }
    }
}

void ProcessorChainActionHelper::removeProcessor (BaseProcessor* procToRemove)
{
    um->beginNewTransaction();

    for (auto* proc : chain.procs)
    {
        if (proc == procToRemove)
            continue;
        removeConnections (proc, procToRemove, um, chain);
    }
    removeConnections (&chain.inputProcessor, procToRemove, um, chain);

    um->perform (new AddOrRemoveProcessor (chain, procToRemove));
}

void ProcessorChainActionHelper::removeProcessorBatch (const Array<BaseProcessor*>& procsToRemove)
{
    um->beginNewTransaction();

    for (auto* proc : chain.procs)
    {
        if (procsToRemove.contains (proc))
            continue;
        for (auto* procToRemove : procsToRemove)
            removeConnections (proc, procToRemove, um, chain);
    }

    for (auto* procToRemove : procsToRemove)
    {
        removeConnections (&chain.inputProcessor, procToRemove, um, chain);
        um->perform (new AddOrRemoveProcessor (chain, procToRemove));
    }
}

void ProcessorChainActionHelper::replaceProcessor (BaseProcessor::Ptr newProc, BaseProcessor* procToReplace)
{
    if (newProc == nullptr)
    {
        // only 1-in/1-out modules can be replaced with nothing
        jassert (procToReplace->getNumInputs() == 1);
        jassert (procToReplace->getNumOutputs() == 1);

        um->beginNewTransaction();

        const auto removeIncomingConnection = [this, &procToReplace] (BaseProcessor* proc) -> std::pair<BaseProcessor*, int>
        {
            for (int portIdx = 0; portIdx < proc->getNumOutputs(); ++portIdx)
            {
                int numConnections = proc->getNumOutputConnections (portIdx);
                for (int cIdx = numConnections - 1; cIdx >= 0; --cIdx)
                {
                    auto connection = proc->getOutputConnection (portIdx, cIdx);
                    if (connection.endProc == procToReplace)
                    {
                        auto* startProc = connection.startProc;
                        const auto startPort = connection.startPort;
                        um->perform (new AddOrRemoveConnection (chain, std::move (connection), true));
                        return std::make_pair (startProc, startPort);
                    }
                }
            }
            return {};
        };

        auto [startProc, startPort] = removeIncomingConnection (&chain.inputProcessor);
        for (auto* proc : chain.procs)
        {
            if (startProc != nullptr)
                break;

            if (proc == procToReplace)
                continue;

            std::tie (startProc, startPort) = removeIncomingConnection (proc);
        }

        // swap all outgoing connections from proc to replace
        for (int portIdx = 0; portIdx < procToReplace->getNumOutputs(); ++portIdx)
        {
            int numConnections = procToReplace->getNumOutputConnections (portIdx);
            for (int cIdx = numConnections - 1; cIdx >= 0; --cIdx)
            {
                auto connection = procToReplace->getOutputConnection (portIdx, cIdx);
                auto newConnection = connection;
                newConnection.startProc = startProc;
                newConnection.startPort = startPort;

                um->perform (new AddOrRemoveConnection (chain, std::move (connection), true));

                if (startProc != nullptr)
                    um->perform (new AddOrRemoveConnection (chain, std::move (newConnection)));
            }
        }

        um->perform (new AddOrRemoveProcessor (chain, procToReplace));

        return;
    }

    // 1-to-1 replacement requires the same I/O channels!
    jassert (newProc->getNumInputs() == procToReplace->getNumInputs());
    jassert (newProc->getNumOutputs() == procToReplace->getNumOutputs());

    um->beginNewTransaction();

    newProc->setPosition (*procToReplace);
    um->perform (new AddOrRemoveProcessor (chain, std::move (newProc)));
    auto* procJustAdded = chain.procs.getLast();

    auto swapConnections = [&] (BaseProcessor* proc)
    {
        for (int portIdx = 0; portIdx < proc->getNumOutputs(); ++portIdx)
        {
            int numConnections = proc->getNumOutputConnections (portIdx);
            for (int cIdx = numConnections - 1; cIdx >= 0; --cIdx)
            {
                auto connection = proc->getOutputConnection (portIdx, cIdx);
                if (connection.endProc == procToReplace)
                {
                    auto newConnection = connection;
                    newConnection.endProc = procJustAdded;

                    um->perform (new AddOrRemoveConnection (chain, std::move (connection), true));
                    um->perform (new AddOrRemoveConnection (chain, std::move (newConnection)));
                }
            }
        }
    };

    // swap all incoming connections to proc to replace
    for (auto* proc : chain.procs)
    {
        if (proc == procToReplace)
            continue;

        swapConnections (proc);
    }

    swapConnections (&chain.inputProcessor);

    // swap all outgoing connections from proc to replace
    for (int portIdx = 0; portIdx < procToReplace->getNumOutputs(); ++portIdx)
    {
        int numConnections = procToReplace->getNumOutputConnections (portIdx);
        for (int cIdx = numConnections - 1; cIdx >= 0; --cIdx)
        {
            auto connection = procToReplace->getOutputConnection (portIdx, cIdx);
            auto newConnection = connection;
            newConnection.startProc = procJustAdded;

            um->perform (new AddOrRemoveConnection (chain, std::move (connection), true));
            um->perform (new AddOrRemoveConnection (chain, std::move (newConnection)));
        }
    }

    um->perform (new AddOrRemoveProcessor (chain, procToReplace));
}

void ProcessorChainActionHelper::addConnection (ConnectionInfo&& info)
{
    um->beginNewTransaction();
    um->perform (new AddOrRemoveConnection (chain, std::move (info)));
}

void ProcessorChainActionHelper::removeConnection (ConnectionInfo&& info)
{
    um->beginNewTransaction();
    um->perform (new AddOrRemoveConnection (chain, std::move (info), true));
}
