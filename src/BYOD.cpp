#include "BYOD.h"
#include "live/LiveSceneBank.h"
#include "gui/BYODPluginEditor.h"
#include "gui/utils/LookAndFeels.h"
#include "state/StateManager.h"
#include "state/presets/PresetManager.h"

namespace BYODPaths
{
const String settingsFilePath = "Kapioka/GuitarToneLab/.plugin_settings.json";
const String logFileSubDir = "Kapioka/GuitarToneLab/Logs";
const String logFileNameRoot = "BYOD_Log_";
} // namespace BYODPaths

BYOD::BYOD() : chowdsp::PluginBase<BYOD> (&undoManager),
               logger ({
                           .logFileSubDir = BYODPaths::logFileSubDir,
                           .logFileNameRoot = BYODPaths::logFileNameRoot,
                       },
                       [this] (const File& logFile)
                       { crashLogFile.emplace (logFile); }),
               procStore (&undoManager)
{
#if PERFETTO
    MelatoninPerfetto::get().beginSession();
#endif

    Logger::writeToLog (chowdsp::PluginDiagnosticInfo::getDiagnosticsString (*this));

    pluginSettings->initialise (BYODPaths::settingsFilePath);
    procs = std::make_unique<ProcessorChain> (procStore, vts, presetManager, paramForwarder, [&] (int l)
                                              { updateSampleLatency (l); });
    paramForwarder = std::make_unique<ParamForwardManager> (vts, *procs);
    presetManager = std::make_unique<PresetManager> (procs.get(), vts);
    stateManager = std::make_unique<StateManager> (vts, *procs, *presetManager);

#if JUCE_IOS
    LookAndFeel::setDefaultLookAndFeel (lnfAllocator->getLookAndFeel<chowdsp::ChowLNF>());
#else
    if (wrapperType == wrapperType_Standalone)
        LookAndFeel::setDefaultLookAndFeel(lnfAllocator->getLookAndFeel<ByodLNF>());
#endif
}

#if PERFETTO
BYOD::~BYOD()
{
    MelatoninPerfetto::get().endSession();
}
#else
BYOD::~BYOD() = default;
#endif

void BYOD::addParameters (Parameters& params)
{
    ProcessorChain::createParameters (params);
}

void BYOD::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    setRateAndBufferSizeDetails (sampleRate, samplesPerBlock);
    if (wrapperType == wrapperType_Standalone)
    {
        monitorArmed.store(false);
        liveMode.store(false);
        audioEpoch.fetch_add(1);
        liveSampleRate.store(sampleRate);
        liveBlockSize.store(samplesPerBlock);
        monitorGuard.prepare(sampleRate);
        analyzerTap.prepare(sampleRate);
        practice.prepare(sampleRate);
    }

    procs->prepare (sampleRate, samplesPerBlock);
    loadMeasurer.reset (sampleRate, samplesPerBlock);

    bypassDelay.prepare ({ sampleRate, (uint32) samplesPerBlock, 2 });
    bypassScratchBuffer.setSize (2, samplesPerBlock);
}

bool BYOD::beginLivePerformance(const std::array<const XmlElement*,7>& states,
                                const std::array<std::array<float,6>,7>& globals)
{
    if(wrapperType!=wrapperType_Standalone || isMonitorArmed() || isLivePerformance()
        || !juce::MessageManager::getInstance()->isThisTheMessageThread())return false;
    const auto epoch=audioEpoch.load();
    auto next=std::make_unique<LiveSceneBank>();
    if(!next->prepare(states,liveSampleRate.load(),liveBlockSize.load(),&globals,liveSpillover))return false;
    std::unique_ptr<LiveSceneBank> previous;
    {
        juce::SpinLock::ScopedLockType lock(liveBankLock);
        if(epoch!=audioEpoch.load() || isMonitorArmed())return false;
        previous=std::move(liveBank);
        liveBank=std::move(next);
        ++liveControlGeneration;
        liveActive.store(liveBank->activeSlot());
        liveBankEpoch.store(epoch);
        liveMode.store(true);
    } // destructor of the old bank is outside the audio lock and on the message thread
    return true;
}

bool BYOD::setLiveSpillover(bool enabled) noexcept
{
    // Configuration only: the next live bank consumes this value; edit monitoring never reads it.
    if(!ToneLabLiveControls::onMessageThread()||isLivePerformance())return false;
    liveSpillover=enabled;return true;
}
void BYOD::serviceLiveSpillover()
{
    // Bank construction/destruction and service are message-thread only.
    // No audio-bank lock while reconstructing an unreferenced retired slot.
    if(ToneLabLiveControls::onMessageThread()&&isLivePerformance()&&liveBank!=nullptr)
        liveBank->serviceRetired(getLiveSlot());
}
bool BYOD::liveSpilloverPending()const noexcept
{
    return ToneLabLiveControls::onMessageThread()&&isLivePerformance()&&liveBank!=nullptr&&liveBank->spilloverPending();
}
bool BYOD::liveSpilloverFailed()const noexcept
{
    return ToneLabLiveControls::onMessageThread()&&isLivePerformance()&&liveBank!=nullptr&&liveBank->spilloverFailed();
}
bool BYOD::endLivePerformance() noexcept
{
    if(isMonitorArmed())return false;
    liveMode.store(false);
    return true;
}

bool BYOD::requestLiveSlot(int slot) noexcept
{
    if(!isLivePerformance())return false;
    juce::SpinLock::ScopedLockType lock(liveBankLock);
    return isLivePerformance() && liveBank!=nullptr && liveBank->request(slot);
}

ToneLabLiveControls::Snapshot BYOD::getLiveControlSnapshot()
{
    if(!ToneLabLiveControls::onMessageThread() || !isLivePerformance() || liveBank == nullptr) return {};
    const auto slot=getLiveSlot();
    auto* graph=liveBank->controlGraph(slot);
    if(graph==nullptr) return {};
    auto result=ToneLabLiveControls::snapshot(graph->controlChain(),liveControlGeneration,slot);
    if(!isLivePerformance() || slot!=getLiveSlot()) return {};
    return result;
}

bool BYOD::setLiveControlValue(uint64_t generation,int slot,int processorIndex,
                                const juce::String& processorName,const juce::String& parameterID,float normalised)
{
    if(!ToneLabLiveControls::onMessageThread() || !isLivePerformance() || liveBank==nullptr
       || generation!=liveControlGeneration || slot!=getLiveSlot()) return false;
    // No long-lived locks or pointers in UI. Graph identity is fixed until the next message-thread prepare.
    auto* graph=liveBank->controlGraph(slot);
    return graph!=nullptr && ToneLabLiveControls::set(graph->controlChain(),processorIndex,processorName,parameterID,normalised);
}

bool BYOD::setLiveControlPhysicalValue(uint64_t generation,int slot,int processorIndex,
                                const juce::String& processorName,const juce::String& parameterID,float value)
{
    if(!ToneLabLiveControls::onMessageThread() || !isLivePerformance() || liveBank==nullptr
       || generation!=liveControlGeneration || slot!=getLiveSlot()) return false;
    auto* graph=liveBank->controlGraph(slot);
    return graph!=nullptr && ToneLabLiveControls::setPhysical(graph->controlChain(),processorIndex,processorName,parameterID,value);
}

juce::String BYOD::formatLiveControlValue(uint64_t generation,int slot,int index,const juce::String& name,const juce::String& id,float value)
{
    if(ToneLabLiveControls::onMessageThread()&&isLivePerformance()&&liveBank!=nullptr&&generation==liveControlGeneration&&slot==getLiveSlot())
        if(auto* graph=liveBank->controlGraph(slot))
            if(auto* p=ToneLabLiveControls::findParameter(graph->controlChain(),index,name,id))
                return ToneLabLiveControls::textForPhysical(*p,value);
    return juce::String(value,2);
}
std::optional<float> BYOD::parseLiveControlValue(uint64_t generation,int slot,int index,const juce::String& name,const juce::String& id,const juce::String& text)
{
    if(ToneLabLiveControls::onMessageThread()&&isLivePerformance()&&liveBank!=nullptr&&generation==liveControlGeneration&&slot==getLiveSlot())
        if(auto* graph=liveBank->controlGraph(slot))
            if(auto* p=ToneLabLiveControls::findParameter(graph->controlChain(),index,name,id))
                return ToneLabLiveControls::physicalForText(*p,text);
    return std::nullopt;
}

bool BYOD::captureLiveSlotState(uint64_t generation,int slot,std::unique_ptr<juce::XmlElement>& state,
                                ToneLabScenes::GlobalValues& globals)
{
    // Saving requires stopped output; do not serialize a running graph under the real-time lock.
    if(!ToneLabLiveControls::onMessageThread() || isMonitorArmed() || !isLivePerformance()
       || liveBank==nullptr || generation!=liveControlGeneration || slot!=getLiveSlot()) return false;
    std::unique_ptr<juce::XmlElement> next;
    ToneLabScenes::GlobalValues values{};
    auto* graph=liveBank->controlGraph(slot);
    if(graph==nullptr || !graph->captureForSaving(next,values)
       || isMonitorArmed() || !isLivePerformance() || slot!=getLiveSlot()) return false;
    state=std::move(next);
    globals=values;
    return true;
}

void BYOD::memoryWarningReceived()
{
    const MessageManagerLock mml {};
    undoManager.clearUndoHistory();
}

void BYOD::capturePeakMeter(const juce::AudioBuffer<float>& audio,bool input) noexcept
{
    if(wrapperType!=wrapperType_Standalone||!peakMetersEnabled.load(std::memory_order_relaxed))return;
    if(audio.getNumSamples()<=0||audio.getNumChannels()<=0)return;
    float peak=0.f;
    for(int ch=0;ch<audio.getNumChannels();++ch)
    {
        const auto v=audio.getMagnitude(ch,0,audio.getNumSamples());
        if((std::bit_cast<uint32_t>(v)&0x7f800000u)!=0x7f800000u)peak=juce::jmax(peak,v);
    }
    auto& dest=input?peakIn:peakOut;
    auto old=dest.load(std::memory_order_relaxed);
    if(peak>old)dest.compare_exchange_strong(old,peak,std::memory_order_relaxed);
}

void BYOD::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    TRACE_DSP();

    const juce::ScopedNoDenormals noDenormals {};
    AudioProcessLoadMeasurer::ScopedTimer loadTimer { loadMeasurer, buffer.getNumSamples() };
    capturePeakMeter(buffer,true);

    if(wrapperType==wrapperType_Standalone && buffer.getNumChannels()>0)
        analyzerTap.capture(RealtimeAnalyzerTap::Input,buffer.getReadPointer(0),buffer.getNumSamples());

    if(wrapperType==wrapperType_Standalone && liveMode.load())
    {
        juce::SpinLock::ScopedTryLockType lock(liveBankLock);
        if(lock.isLocked() && isLivePerformance() && liveBank!=nullptr)
        {
            liveBank->process(buffer,midi);
            liveActive.store(liveBank->activeSlot());
        }
        else { buffer.clear(); practice.release(); }
        // Guitar-only analysis must occur BEFORE the practice click, backing and take mix.
        if(buffer.getNumChannels()>0)analyzerTap.capture(RealtimeAnalyzerTap::Output,buffer.getReadPointer(0),buffer.getNumSamples(),!monitorArmed.load());
        if(lock.isLocked() && isLivePerformance() && liveBank!=nullptr)
        {
            const int latency=liveBank->latency();
            practiceLatency.store(latency);
            practice.process(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),buffer.getNumSamples(),monitorArmed.load(),latency);
        }
        monitorGuard.process(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),buffer.getNumSamples(),monitorArmed.load());
        capturePeakMeter(buffer,false);
        return;
    }

    //get playhead
    procs->getPlayheadHelper().process (getPlayHead(), buffer.getNumSamples());

    // push samples into bypass delay
    bypassScratchBuffer.makeCopyOf (buffer, true);
    processBypassDelay (bypassScratchBuffer);

    // real processing here!
    procs->processAudio (buffer, midi);

    if (! chowdsp::BufferMath::sanitizeBuffer<AudioBuffer<float>, float> (buffer))
        procs->reset();
    if (wrapperType == wrapperType_Standalone)
    {
        const int latency=getLatencySamples();
        practiceLatency.store(latency);
        if(buffer.getNumChannels()>0)analyzerTap.capture(RealtimeAnalyzerTap::Output,buffer.getReadPointer(0),buffer.getNumSamples(),!monitorArmed.load());
        practice.process(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),buffer.getNumSamples(),monitorArmed.load(),latency);
        monitorGuard.process(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), monitorArmed.load());
        capturePeakMeter(buffer,false);
    }
}

void BYOD::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    AudioProcessLoadMeasurer::ScopedTimer loadTimer { loadMeasurer, buffer.getNumSamples() };
    capturePeakMeter(buffer,true);

    if(wrapperType==wrapperType_Standalone&&buffer.getNumChannels()>0)analyzerTap.capture(RealtimeAnalyzerTap::Input,buffer.getReadPointer(0),buffer.getNumSamples());
    processBypassDelay (buffer);
    if (wrapperType == wrapperType_Standalone)
    {
        const int latency=getLatencySamples();
        practiceLatency.store(latency);
        if(buffer.getNumChannels()>0)analyzerTap.capture(RealtimeAnalyzerTap::Output,buffer.getReadPointer(0),buffer.getNumSamples(),!monitorArmed.load());
        practice.process(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),buffer.getNumSamples(),monitorArmed.load(),latency);
        monitorGuard.process(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), monitorArmed.load());
        capturePeakMeter(buffer,false);
    }
}

void BYOD::processBypassDelay (AudioBuffer<float>& buffer)
{
    auto&& block = dsp::AudioBlock<float> { buffer };
    bypassDelay.process (dsp::ProcessContextReplacing<float> { block });
}

void BYOD::updateSampleLatency (int latencySamples)
{
    setLatencySamples (latencySamples);
    bypassDelay.setDelay ((float) latencySamples);
}

AudioProcessorEditor* BYOD::createEditor()
{
    if (openGLHelper == nullptr)
        openGLHelper = std::make_unique<chowdsp::OpenGLHelper>();

    auto* editor = new BYODPluginEditor (*this);
    stateManager->getUIState().attachToComponent (*editor);
    openGLHelper->setComponent (editor);

    if (crashLogFile.has_value())
    {
        ErrorMessageView::showCrashLogView (*crashLogFile, editor);
        crashLogFile.reset();
    }

    return editor;
}

void BYOD::getStateInformation (MemoryBlock& destData)
{
    copyXmlToBinary (*stateManager->saveState(), destData);
}

void BYOD::setStateInformation (const void* data, int sizeInBytes)
{
    stateManager->loadState (getXmlFromBinary (data, sizeInBytes).get(), *paramForwarder);

    if (wrapperType == WrapperType::wrapperType_AudioUnitv3)
    {
        // In the AUv3 we need to alert the host about parameter tree changes
        // _after_ the host has finished loading the plugin state.
        Timer::callAfterDelay (500, [this]
                               { updateHostDisplay (ChangeDetails {}.withParameterInfoChanged (true)); });
    }
}

// This creates new instances of the plugin
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BYOD();
}

#if HAS_CLAP_JUCE_EXTENSIONS
#include "state/presets/PresetDiscovery.h"

bool BYOD::presetLoadFromLocation (uint32_t location_kind, const char* location, const char* load_key) noexcept
{
    return preset_discovery::presetLoadFromLocation (*presetManager, location_kind, location, load_key);
}

static const clap_preset_discovery_factory byod_preset_discovery_factory {
    .count = preset_discovery::count,
    .get_descriptor = preset_discovery::get_descriptor,
    .create = preset_discovery::create,
};

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wmissing-prototypes")
const void* JUCE_CALLTYPE clapJuceExtensionCustomFactory (const char* factory_id)
{
    if (strcmp (factory_id, CLAP_PRESET_DISCOVERY_FACTORY_ID) == 0)
    {
        return &byod_preset_discovery_factory;
    }
    return nullptr;
}
JUCE_END_IGNORE_WARNINGS_GCC_LIKE
#endif
