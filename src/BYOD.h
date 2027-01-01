#pragma once

#include "processors/ProcessorStore.h"
#include "MonitorGuard.h"
#include "live/PracticeEngine.h"
#include "live/RealtimeAnalyzerTap.h"
#include "live/LiveControlAccess.h"
#include "processors/chain/ProcessorChain.h"

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wattributes", "-Woverloaded-virtual")

class ParamForwardManager;
class StateManager;
class LiveSceneBank;
class BYOD : public chowdsp::PluginBase<BYOD>
{
public:
    BYOD();
    ~BYOD() override;

    static void addParameters (Parameters& params);
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { if(wrapperType==wrapperType_Standalone) practice.release(); }
    bool acceptsMidi() const override { return true; }
    bool isMonitorArmed() const noexcept { return monitorArmed.load(); }
    void setMonitorArmed(bool armed) noexcept { monitorArmed.store(armed); }
    // Standalone performance bank: audio callback only takes a non-blocking try-lock.
    bool beginLivePerformance(const std::array<const XmlElement*,7>& states,
                              const std::array<std::array<float,6>,7>& globals);
    bool endLivePerformance() noexcept;
    // Explicit per-performance mode: cannot change while the live bank is running.
    bool setLiveSpillover(bool enabled) noexcept;
    bool getLiveSpillover()const noexcept{return liveSpillover;}
    void serviceLiveSpillover();
    bool liveSpilloverPending()const noexcept;
    bool liveSpilloverFailed()const noexcept;
    bool isLivePerformance() const noexcept { return liveMode.load() && liveBankEpoch.load()==audioEpoch.load(); }
    bool requestLiveSlot(int slot) noexcept;
    int getLiveSlot() const noexcept { return liveActive.load(); }
    // Only the message thread may access these value-copy APIs. No graph pointers escape.
    ToneLabLiveControls::Snapshot getLiveControlSnapshot();
    bool setLiveControlValue(uint64_t generation, int slot, int processorIndex,
                             const juce::String& processorName, const juce::String& parameterID, float normalised);
    bool setLiveControlPhysicalValue(uint64_t generation, int slot, int processorIndex,
                                   const juce::String& processorName, const juce::String& parameterID, float value);
    juce::String formatLiveControlValue(uint64_t generation,int slot,int index,const juce::String& name,const juce::String& id,float value);
    std::optional<float> parseLiveControlValue(uint64_t generation,int slot,int index,const juce::String& name,const juce::String& id,const juce::String& text);
    bool captureLiveSlotState(uint64_t generation, int slot, std::unique_ptr<juce::XmlElement>& state,
                              ToneLabScenes::GlobalValues& globals);

    void processAudioBlock (AudioBuffer<float>&) override {}
    void processBlock (AudioBuffer<float>& buffer, MidiBuffer& midiMessages) override;
    void processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer& midiMessages) override;

    AudioProcessorEditor* createEditor() override;

    void getStateInformation (MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void memoryWarningReceived() override;

    auto& getPracticeEngine() noexcept { return practice; }
    int getPracticeLatency() const noexcept { return practiceLatency.load(); }
    auto& getAnalyzerTap() noexcept { return analyzerTap; }
    void setPeakMetersVisible(bool visible) noexcept
    {
        peakMetersEnabled.store(visible,std::memory_order_relaxed);
        peakIn.store(0.f,std::memory_order_relaxed);peakOut.store(0.f,std::memory_order_relaxed);
    }
    float readPeakMeter(bool input) noexcept
    {return (input?peakIn:peakOut).exchange(0.f,std::memory_order_relaxed);}

    auto& getProcChain() { return *procs; }
    auto& getVTS() { return vts; }
    const auto& getVTS() const { return vts; }
    const auto& getParamForwarder() const { return *paramForwarder; }
    auto& getOversampling() { return procs->getOversampling(); }
    auto& getLoadMeasurer() { return loadMeasurer; }
    auto* getOpenGLHelper() { return openGLHelper.get(); }
    auto& getUndoManager() { return undoManager; }
    auto& getStateManager() { return *stateManager; }

#if HAS_CLAP_JUCE_EXTENSIONS
    bool supportsPresetLoad() const noexcept override
    {
        return true;
    }
    bool presetLoadFromLocation (uint32_t location_kind, const char* location, const char* load_key) noexcept override;
#endif

private:
    void processBypassDelay (AudioBuffer<float>& buffer);
    void updateSampleLatency (int latencySamples);

    std::optional<File> crashLogFile;
    chowdsp::PluginLogger logger;
    chowdsp::SharedPluginSettings pluginSettings;
    [[maybe_unused]] chowdsp::SharedLNFAllocator lnfAllocator; // keep alive!

    ProcessorStore procStore;
    std::unique_ptr<ProcessorChain> procs; //ptrs to processor chain
    [[maybe_unused]] std::unique_ptr<ParamForwardManager> paramForwarder;

    ToneLabMonitorGuard monitorGuard;
    ToneLabPractice::Engine practice;
    std::atomic<int> practiceLatency{0};
    RealtimeAnalyzerTap analyzerTap;
    std::atomic<bool> peakMetersEnabled { false };
    std::atomic<float> peakIn { 0.f },peakOut { 0.f };
    void capturePeakMeter(const juce::AudioBuffer<float>& audio,bool input) noexcept;

    std::atomic<bool> monitorArmed { false };
    std::atomic<bool> liveMode { false };
    std::atomic<uint64_t> audioEpoch { 0 }, liveBankEpoch { 0 };
    std::atomic<int> liveActive { -1 }, liveBlockSize { 0 };
    std::atomic<double> liveSampleRate { 0.0 };
    juce::SpinLock liveBankLock;
    std::unique_ptr<LiveSceneBank> liveBank;
    bool liveSpillover=false; // message thread only
    uint64_t liveControlGeneration = 0; // message thread only; independent from audio-device epoch


    AudioBuffer<float> bypassScratchBuffer;
    chowdsp::DelayLine<float, chowdsp::DelayLineInterpolationTypes::None> bypassDelay { 1 << 10 };

    UndoManager undoManager { 500000 };

    AudioProcessLoadMeasurer loadMeasurer;

    std::unique_ptr<StateManager> stateManager;

    std::unique_ptr<chowdsp::OpenGLHelper> openGLHelper = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BYOD)
};

JUCE_END_IGNORE_WARNINGS_GCC_LIKE
