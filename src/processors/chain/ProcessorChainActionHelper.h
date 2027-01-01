#pragma once

#include "ProcessorChain.h"

class ProcessorChainActionHelper
{
public:
    explicit ProcessorChainActionHelper (ProcessorChain& thisChain);
    ~ProcessorChainActionHelper();

    struct ParallelLoopResult{BaseProcessor* send=nullptr;BaseProcessor* mixer=nullptr;};
    std::optional<ParallelLoopResult> createParallelLoop(BaseProcessor* effect,bool preserveDryUnity=false);
    std::optional<ParallelLoopResult> createParallelPorts(BaseProcessor* source,BaseProcessor* peer=nullptr,int peerPort=0,bool returning=false);
    void addProcessor (BaseProcessor::Ptr newProc);
    void removeProcessor (BaseProcessor* procToRemove);
    void removeProcessorBatch (const Array<BaseProcessor*>& procsToRemove);
    void replaceProcessor (BaseProcessor::Ptr newProc, BaseProcessor* procToReplace);
    void replaceConnectionWithProcessor (BaseProcessor::Ptr newProc, ConnectionInfo& connectionInfo);

    void addConnection (ConnectionInfo&& info);
    void removeConnection (ConnectionInfo&& info);

private:
    ProcessorChain& chain;
    UndoManager* um;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProcessorChainActionHelper)
};
