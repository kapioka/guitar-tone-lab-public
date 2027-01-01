// Seven preloaded *actual* BYOD graphs, isolated from hardware and the user's main editor.
// Prototype for headless validation only. No app UI is attached yet.
#pragma once
#include <pch.h>
#include "SceneTransition.h"
#include "SceneSpillover.h"
#include <vector>
#include "SceneSlotStore.h"
#include "processors/chain/ProcessorChain.h"
#include "processors/chain/ProcessorChainStateHelper.h"
#include "state/ParamForwardManager.h"
#include "state/StateManager.h"
#include <array>
#include <bit>

class LiveSceneGraph final : public chowdsp::PluginBase<LiveSceneGraph>
{
    // Deliberately no PluginLogger, user-preset directory or audio-device wrapper.
    class PrivatePresetState final : public chowdsp::PresetManager
    {
    public:
        PrivatePresetState (AudioProcessorValueTreeState& state, ProcessorChain& c)
            : chowdsp::PresetManager (state), chain (c) {}
    private:
        std::unique_ptr<XmlElement> savePresetState() override { return chain.getStateHelper().saveProcChain (true); }
        void loadPresetState (const XmlElement* x) override
        {
            if (x != nullptr) chain.getStateHelper().loadProcChain (x, StateManager::getPluginVersionFromXML (x), true);
        }
        ProcessorChain& chain;
    };
    UndoManager undo;
    ProcessorStore store { &undo };
    std::unique_ptr<ProcessorChain> chain;
    std::unique_ptr<ParamForwardManager> forwarder;
    std::vector<BaseProcessor*> tailProcessors; // populated only while graph is not processing
public:
    LiveSceneGraph() : chowdsp::PluginBase<LiveSceneGraph> (&undo)
    {
        chain = std::make_unique<ProcessorChain> (store, vts, presetManager, forwarder,
                                                 [this] (int samples) { setLatencySamples (samples); });
        forwarder = std::make_unique<ParamForwardManager> (vts, *chain);
        presetManager = std::make_unique<PrivatePresetState> (vts, *chain);
        setUsePresetManagerForPluginInterface (false);
    }
    ~LiveSceneGraph() override = default;
    static void addParameters (Parameters& params) { ProcessorChain::createParameters (params); }
    bool hasEditor() const override { return false; }
    AudioProcessorEditor* createEditor() override { return nullptr; }
    bool acceptsMidi() const override { return true; }
    void prepareToPlay (double rate, int block) override
    {
        setRateAndBufferSizeDetails (rate, block);
        chain->prepare (rate, block);
    }
    void releaseResources() override {}
    void processAudioBlock (AudioBuffer<float>&) override {}
    // Prepare only on the message thread, outside playback.
    bool load (const XmlElement& state)
    {
        if (state.getChildByName("External_VST3") != nullptr) return false; // explicit trust, preload and PDC are not implemented
        if (! ProcessorChainStateHelper::validateProcChainState (&state, store)) return false;
        if (! juce::MessageManager::getInstance()->isThisTheMessageThread()) return false;
        chain->getStateHelper().loadProcChain (&state, StateManager::getPluginVersionFromXML (&state), true);
        int expected = 0;
        for (auto* child : state.getChildIterator())
            if (child->getTagName() != "Input" && child->getTagName() != "Output") ++expected;
        tailProcessors.clear();
        // Only actual connected signal paths count. Disconnected pedals must not
        // leave an entire inactive processing graph running for eight seconds.
        auto reaches=[&](BaseProcessor* from,BaseProcessor* target)
        {
            std::vector<BaseProcessor*> seen;
            auto visit=[&](auto&& self,BaseProcessor* node)->bool
            {
                if(node==nullptr||std::find(seen.begin(),seen.end(),node)!=seen.end())return false;
                if(node==target)return true;
                seen.push_back(node);
                for(int port=0;port<node->getNumOutputs();++port)
                    if(node->getOutputPortType(port)==PortType::audio)
                        for(int k=0;k<node->getNumOutputConnections(port);++k)
                        {
                            const auto& wire=node->getOutputConnection(port,k);
                            if(wire.endProc!=nullptr&&wire.endPort>=0&&wire.endPort<wire.endProc->getNumInputs()
                               &&wire.endProc->getInputPortType(wire.endPort)==PortType::audio&&self(self,wire.endProc))return true;
                        }
                return false;
            };
            return visit(visit,from);
        };
        for(auto* proc:chain->getProcessors())
        {
            const auto name=proc->getName();
            if((name=="Delay"||name=="Smooth Reverb"||name=="Spring Reverb"||name=="Shimmer Reverb")
               &&reaches(&chain->getInputProcessor(),proc)&&reaches(proc,&chain->getOutputProcessor()))
                tailProcessors.push_back(proc);
        }
        undo.clearUndoHistory();
        return expected == chain->getProcessors().size();
    }
    bool applyGlobals(const ToneLabScenes::GlobalValues& values) { return ToneLabScenes::applyGlobals(vts,values); }
    ProcessorChain& controlChain() { return *chain; }
    bool captureForSaving(std::unique_ptr<juce::XmlElement>& result, ToneLabScenes::GlobalValues& globals)
    {
        if(!ToneLabScenes::captureGlobals(vts, globals)) return false;
        result=chain->getStateHelper().saveProcChain(true);
        if(result == nullptr) return false;
        StateManager::setCurrentPluginVersionInXML(result.get());
        return true;
    }
    bool hasActiveTail() const noexcept
    {
        for(const auto* proc:tailProcessors)if(!proc->isBypassed())return true;
        return false;
    }
    void processScene (AudioBuffer<float>& audio, const MidiBuffer& midi)
    {
        chain->getPlayheadHelper().process (nullptr, audio.getNumSamples());
        chain->processAudio (audio, midi);
        for(int ch=0;ch<audio.getNumChannels();++ch)
        for(int n=0;n<audio.getNumSamples();++n)
            if((std::bit_cast<uint32_t>(audio.getSample(ch,n))&0x7f800000u)==0x7f800000u)
            {audio.clear();chain->reset();return;}
    }
};

class LiveSceneBank
{
public:
    static constexpr int count = SceneTransition::slots;
    using Presets = std::array<const XmlElement*, count>;
    // Caller must stop scene processing before preparing or destroying the bank.
    bool prepare (const Presets& states, double rate, int maxBlock, const std::array<ToneLabScenes::GlobalValues,count>* globals=nullptr, bool enableSpillover=false)
    {
        if (! juce::MessageManager::getInstance()->isThisTheMessageThread()
            || rate < 22050.0 || rate > 192000.0 || maxBlock < 16 || maxBlock > 4096) return false;
        std::array<std::unique_ptr<LiveSceneGraph>, count> next;
        uint32_t ready = 0;
        int commonLatency = -1, initial = -1;
        for (int i = 0; i < count; ++i)
        {
            if (states[(size_t) i] == nullptr) continue;
            auto graph = std::make_unique<LiveSceneGraph>();
            if (! graph->load (*states[(size_t) i])) return false;
            if(globals!=nullptr && !graph->applyGlobals((*globals)[size_t(i)]))return false;
            graph->prepareToPlay (rate, maxBlock);
            const int latency = graph->getLatencySamples();
            if (commonLatency < 0) { commonLatency = latency; initial = i; }
            else if (latency != commonLatency) return false; // fail closed until delay compensation is implemented
            ready |= 1u << i;
            next[(size_t) i] = std::move (graph);
        }
        if (ready == 0) return false;
        scratch.setSize (2, maxBlock);
        graphs = std::move (next);
        blockLimit = maxBlock;
        latencySamples = commonLatency;
        transition.prepare (rate, initial, ready);
        spillover.prepare(rate,initial,ready);
        spillEnabled=enableSpillover;
        sampleRate=rate;
        return true;
    }
    bool request (int index) noexcept {return spillEnabled?spillover.request(index):transition.request(index);}
    bool spilloverEnabled()const noexcept{return spillEnabled;}
    bool spilloverPending()const noexcept{return spillEnabled&&spillover.pending();}
    bool spilloverFailed()const noexcept{return spillEnabled&&spillover.hasFailure();}
    // A retired graph is excluded from both DSP paths until recreated on the message thread.
    // Reconstructing (not only resetting the chain IO) removes internal delay/reverb history.
    // Keep its latest in-memory parameter state, including edits made in live mode.
    void serviceRetired(int publishedActive)
    {
        if(!spillEnabled||!juce::MessageManager::getInstance()->isThisTheMessageThread())return;
        for(int i=0;i<count;++i)
        {
            if(i==publishedActive||!spillover.beginRebuild(i))continue;
            bool ok=false;
            try
            {
                std::unique_ptr<juce::XmlElement> state;
                ToneLabScenes::GlobalValues globals{};
                auto& old=graphs[size_t(i)];
                if(old!=nullptr&&old->captureForSaving(state,globals)&&state!=nullptr)
                {
                    auto fresh=std::make_unique<LiveSceneGraph>();
                    if(fresh->load(*state)&&fresh->applyGlobals(globals))
                    {
                        fresh->prepareToPlay(sampleRate,blockLimit);
                        if(fresh->getLatencySamples()==latencySamples)
                        {old=std::move(fresh);ok=true;}
                    }
                }
            }
            catch(...) {ok=false;}
            spillover.finishRebuild(i,ok);
            // At most one rebuild on each UI timer; the running audio graph is never locked.
            return;
        }
    }
    int activeSlot() const noexcept {return spillEnabled?spillover.activeSlot():transition.activeSlot();}
    // Bank is constructed/replaced on the message thread, and never destroyed by the audio callback.
    LiveSceneGraph* controlGraph(int slot) noexcept
    {
        if(slot<0||slot>=count)return nullptr;
        if(spillEnabled&&spillover.state(slot)!=SceneSpillover::Slot::ready)return nullptr;
        return graphs[size_t(slot)].get();
    }
    int latency() const noexcept { return latencySamples; }
    void process (AudioBuffer<float>& audio, const MidiBuffer& midi)
    {
        const auto samples = audio.getNumSamples();
        const auto channels = audio.getNumChannels();
        if (samples <= 0 || samples > blockLimit || channels != 2) { audio.clear(); return; }
        if(spillEnabled)processSpillover(audio,midi);
        else
        {
        const auto mix = transition.beginBlock();
        if (mix.from < 0 || graphs[(size_t) mix.from] == nullptr) { audio.clear(); return; }
        if (mix.transitioning())
        {
            scratch.setSize (channels, samples, false, false, true);
            for (int ch = 0; ch < channels; ++ch) scratch.copyFrom (ch, 0, audio, ch, 0, samples);
            graphs[(size_t) mix.from]->processScene (audio, midi);
            graphs[(size_t) mix.to]->processScene (scratch, midi);
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* dst = audio.getWritePointer (ch);
                const auto* other = scratch.getReadPointer (ch);
                for (int n = 0; n < samples; ++n)
                    dst[n] = dst[n] * mix.sourceGain (n) + other[n] * mix.targetGain (n);
            }
            transition.endBlock (samples);
        }
        else graphs[(size_t) mix.from]->processScene (audio, midi);
        }
        // Integer IEEE check is not optimised away by finite-only DSP compiler flags.
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* dst = audio.getWritePointer (ch);
            for (int n = 0; n < samples; ++n)
                if ((std::bit_cast<uint32_t> (dst[n]) & 0x7F800000u) == 0x7F800000u) dst[n] = 0.0f;
        }
    }
private:
    void processSpillover(AudioBuffer<float>& audio,const MidiBuffer& midi)
    {
        const auto active=spillover.activeSlot();
        if(active<0||active>=count||graphs[size_t(active)]==nullptr){audio.clear();return;}
        const auto plan=spillover.beginBlock(graphs[size_t(active)]->hasActiveTail());
        const auto samples=audio.getNumSamples();
        auto& current=*graphs[size_t(plan.primary)];
        if(plan.secondary<0)
        {
            current.processScene(audio,midi);
        }
        else
        {
            scratch.setSize(2,samples,false,false,true);
            for(int ch=0;ch<2;++ch)
            {
                auto* a=audio.getWritePointer(ch);auto* b=scratch.getWritePointer(ch);
                for(int n=0;n<samples;++n)
                {
                    const auto input=a[n];const auto gainB=plan.secondaryInput(n),gainA=plan.primaryInput(n);
                    b[n]=gainB==0.f?0.f:input*gainB;a[n]=gainA==0.f?0.f:input*gainA;
                }
            }
            current.processScene(audio,midi);
            // Tail-only path never receives fresh input or performance MIDI.
            const bool feedSecondary=plan.stage==SceneSpillover::Stage::inputHandoff
                ||plan.stage==SceneSpillover::Stage::outputCrossfade;
            graphs[size_t(plan.secondary)]->processScene(scratch,feedSecondary?midi:emptyMidi);
            for(int ch=0;ch<2;++ch)
            {
                auto* a=audio.getWritePointer(ch);const auto* b=scratch.getReadPointer(ch);
                for(int n=0;n<samples;++n)a[n]=a[n]*plan.primaryOutput(n)+b[n]*plan.secondaryOutput(n);
            }
        }
        spillover.endBlock(samples);
    }
    std::array<std::unique_ptr<LiveSceneGraph>, count> graphs;
    AudioBuffer<float> scratch;
    SceneTransition transition;
    SceneSpillover spillover;
    const MidiBuffer emptyMidi{};
    bool spillEnabled=false;
    double sampleRate=48000;
    int blockLimit = 0, latencySamples = 0;
};
