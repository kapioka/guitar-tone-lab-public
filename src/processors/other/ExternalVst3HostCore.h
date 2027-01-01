// Guitar Tone Lab experimental external VST3 host, independently authored, GPL-3.0.
// Loading/prepare/capture/destruction belong to the message thread. The audio callback
// only tries the bounded instance gate and processes a preallocated stereo buffer.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <bit>
#include <cstdint>

namespace ToneLabExternal
{
inline constexpr auto nodeName = "External VST3";
inline constexpr int maxStateBytes = 4 * 1024 * 1024;
inline constexpr int maxFrames = 65536;

enum class Fault : int { none, invalidConfiguration, latency, output, busy };
inline bool finite(float f) noexcept
{
    return (std::bit_cast<uint32_t>(f) & 0x7f800000u) != 0x7f800000u;
}
inline bool selfNamed(const juce::String& name)
{
    const auto compact = name.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789");
    return compact.contains("guitartonelab") || compact.contains("kapiokaguitartonelab")
           || compact == "byod";
}
inline bool validSelectedFile(const juce::File& file)
{
    const auto path = file.getFullPathName();
    return path.length() < 2048 && !path.startsWith("\\\\") && !path.startsWith("//")
           && file.hasFileExtension(".vst3") && file.exists() && !file.isSymbolicLink()
           && !selfNamed(file.getFileNameWithoutExtension());
}
inline bool allowedDescriptor(const juce::PluginDescription& desc)
{
    return desc.pluginFormatName == "VST3" && !desc.isInstrument
           && desc.numInputChannels > 0 && desc.numOutputChannels > 0
           && !selfNamed(desc.name) && !selfNamed(desc.descriptiveName)
           && !desc.manufacturerName.equalsIgnoreCase("Kapioka");
}

// Path is intentionally not serialized. Preset data can never authorize execution;
// the user must explicitly choose the installed binary on restore.
struct SavedState
{
    juce::String name, manufacturer, version;
    int uid = 0, legacyUid = 0;
    juce::MemoryBlock bytes;
    bool valid = false;
    bool matches(const juce::PluginDescription& d) const
    {
        return valid && allowedDescriptor(d) && d.uniqueId == uid && d.deprecatedUid == legacyUid
               && d.name == name && d.manufacturerName == manufacturer;
    }
    std::unique_ptr<juce::XmlElement> xml() const
    {
        if (!valid || bytes.getSize() > maxStateBytes) return {};
        auto x = std::make_unique<juce::XmlElement>("external_vst3_state");
        x->setAttribute("schema", 1);
        x->setAttribute("name", name);
        x->setAttribute("manufacturer", manufacturer);
        x->setAttribute("version", version);
        x->setAttribute("uid", uid);
        x->setAttribute("legacyUid", legacyUid);
        x->setAttribute("size", int(bytes.getSize()));
        x->addTextElement(bytes.toBase64Encoding());
        return x;
    }
    static SavedState fromXml(const juce::XmlElement* x)
    {
        SavedState s;
        if (x == nullptr || !x->hasTagName("external_vst3_state")
            || x->getIntAttribute("schema") != 1)
            return s;
        auto size = x->getIntAttribute("size", -1);
        auto bound = maxStateBytes * 2 + 64; // do not decode unbounded state
        auto encoded = x->getAllSubText();
        if (size < 0 || size > maxStateBytes || encoded.length() > bound)
            return s;
        s.name = x->getStringAttribute("name");
        s.manufacturer = x->getStringAttribute("manufacturer");
        s.version = x->getStringAttribute("version");
        s.uid = x->getIntAttribute("uid");
        s.legacyUid = x->getIntAttribute("legacyUid");
        if (s.name.isEmpty() || s.name.length() > 256 || s.manufacturer.length() > 256
            || s.version.length() > 128 || selfNamed(s.name) || s.manufacturer.equalsIgnoreCase("Kapioka"))
            return {};
        // JUCE MemoryBlock custom base64 format prefixes the declared allocation;
        // independently bound that declaration before calling the decoder.
        const auto dot = encoded.indexOfChar('.');
        if (dot <= 0 || dot > 9 || !encoded.substring(0, dot).containsOnly("0123456789")
            || encoded.substring(0, dot).getIntValue() != size)
            return {};
        const auto payload = encoded.substring(dot+1);
        if (payload.length() != (size * 8 + 5) / 6
            || !payload.containsOnly(".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"))
            return {};
        if (!s.bytes.fromBase64Encoding(encoded) || s.bytes.getSize() != size_t(size)
            || s.bytes.toBase64Encoding() != encoded)
            return {};
        s.valid = true;
        return s;
    }
};

class HostCore
{
public:
    HostCore() { static_assert(std::atomic<int>::is_always_lock_free); }
    ~HostCore() { clearOnControlThread(); }

    // Can be invoked by BYOD's oversampling path from an audio callback.
    // No plugin methods, allocations, locks, or destruction here.
    void setProcessingConfiguration(double rate, int frames) noexcept
    {
        auto nextRate = int(rate >= 8000.0 && rate <= 3072000.0 ? rate : 0);
        auto nextFrames = frames > 0 && frames <= maxFrames ? frames : 0;
        auto oldRate = configuredRate.exchange(nextRate);
        auto oldFrames = configuredFrames.exchange(nextFrames);
        if (oldRate != nextRate || oldFrames != nextFrames)
        {
            ready.store(false, std::memory_order_release);
            configEpoch.fetch_add(1, std::memory_order_acq_rel);
            fault.store(Fault::invalidConfiguration);
        }
    }

    bool isReady() const noexcept { return ready.load(std::memory_order_acquire); }
    Fault getFault() const noexcept { return fault.load(std::memory_order_acquire); }
    std::pair<int,int> processingConfiguration() const noexcept
    { return { configuredRate.load(), configuredFrames.load() }; }
    juce::String loadedName() const { return activeName; } // control thread only

    // Injected processor allows native synthetic fixture tests without loading third-party code.
    // Zero-latency 2-in/2-out effects only until graph-level PDC exists.
    bool installOnControlThread(std::unique_ptr<juce::AudioProcessor> candidate,
                                const juce::String& name,
                                const SavedState* restoration,
                                juce::String& error)
    {
        if (candidate == nullptr) { error = "No plugin instance."; return false; }
        const auto epoch = configEpoch.load(std::memory_order_acquire);
        const int rate = configuredRate.load(), frames = configuredFrames.load();
        if (rate <= 0 || frames <= 0) { error = "Audio device configuration is not ready."; return false; }

        if (candidate->getBusCount(true) != 1 || candidate->getBusCount(false) != 1)
        {
            error = "Only a stereo main input/output bus is supported."; return false;
        }
        auto layout = candidate->getBusesLayout();
        layout.inputBuses.set(0, juce::AudioChannelSet::stereo());
        layout.outputBuses.set(0, juce::AudioChannelSet::stereo());
        if (!candidate->setBusesLayout(layout) || candidate->getTotalNumInputChannels() != 2
            || candidate->getTotalNumOutputChannels() != 2 || candidate->isMidiEffect())
        {
            error = "Stereo audio effect layout is unsupported."; return false;
        }

        try
        {
            candidate->setRateAndBufferSizeDetails(double(rate), frames);
            candidate->prepareToPlay(double(rate), frames);
            if (restoration != nullptr && restoration->valid && restoration->bytes.getSize() != 0)
                candidate->setStateInformation(restoration->bytes.getData(), int(restoration->bytes.getSize()));
            if (candidate->getLatencySamples() != 0)
            {
                candidate->releaseResources();
                error = "Plugin has latency. This preview accepts only zero-latency effects.";
                return false;
            }
            if (candidate->getTotalNumInputChannels() != 2 || candidate->getTotalNumOutputChannels() != 2)
            {
                candidate->releaseResources();
                error = "Plugin changed its stereo buses.";
                return false;
            }
            juce::AudioBuffer<float> newScratch(2, frames);
            newScratch.clear();
            if (epoch != configEpoch.load(std::memory_order_acquire))
            {
                candidate->releaseResources();
                error = "Audio configuration changed during plugin preparation.";
                return false;
            }
            std::unique_ptr<juce::AudioProcessor> old;
            {
                juce::SpinLock::ScopedLockType lock(instanceLock);
                old = std::move(instance);
                instance = std::move(candidate);
                scratch = std::move(newScratch);
                preparedEpoch = epoch;
                preparedFrames = frames;
                activeName = name;
                fault.store(Fault::none);
                ready.store(true, std::memory_order_release);
            }
            if (old != nullptr) { try { old->releaseResources(); } catch (...) {} }
            return true;
        }
        catch (...)
        {
            error = "Plugin raised an exception during preparation. It was not installed.";
            return false;
        }
    }

    void clearOnControlThread() noexcept
    {
        ready.store(false, std::memory_order_release);
        std::unique_ptr<juce::AudioProcessor> old;
        {
            juce::SpinLock::ScopedLockType lock(instanceLock);
            old = std::move(instance);
            activeName.clear();
        }
        if (old != nullptr)
        {
            try { old->releaseResources(); } catch (...) {}
        }
    }

    // Must be called on the control thread with monitoring OFF. No plugin call in toXML().
    bool captureOnControlThread(juce::MemoryBlock& out)
    {
        juce::SpinLock::ScopedLockType lock(instanceLock);
        if (instance == nullptr) return false;
        try
        {
            juce::MemoryBlock candidate;
            instance->getStateInformation(candidate);
            if (candidate.getSize() > maxStateBytes) return false;
            out = std::move(candidate);
            return true;
        }
        catch (...) { return false; }
    }

    juce::AudioProcessor* instanceOnControlThread() noexcept { return instance.get(); }

    // Returns false without modifying the supplied dry buffer on any failure.
    // No audio callback loads, scans, prepares, releases, resizes owning sample storage,
    // or waits for UI locks. Mono input is duplicated then folded (stereo native otherwise).
    bool process(juce::AudioBuffer<float>& buffer) noexcept
    {
        if (!ready.load(std::memory_order_acquire)) return false;
        juce::SpinLock::ScopedTryLockType lock(instanceLock);
        if (!lock.isLocked()) return false;
        if (instance == nullptr || !ready.load(std::memory_order_acquire)
            || preparedEpoch != configEpoch.load(std::memory_order_acquire))
            return false;
        const int frames = buffer.getNumSamples(), channels = buffer.getNumChannels();
        if (frames <= 0 || frames > preparedFrames || channels < 1 || channels > 2)
            return invalidate(Fault::invalidConfiguration);
        if (instance->getLatencySamples() != 0)
            return invalidate(Fault::latency);
        if (instance->getTotalNumInputChannels() != 2 || instance->getTotalNumOutputChannels() != 2)
            return invalidate(Fault::invalidConfiguration);
        for (int ch=0;ch<2;++ch) scratch.copyFrom(ch,0,buffer,std::min(ch,channels-1),0,frames);
        float* pointers[] = { scratch.getWritePointer(0), scratch.getWritePointer(1) };
        juce::AudioBuffer<float> block(pointers, 2, frames);
        try
        {
            midi.clear(); // no MIDI routing in this preview
            instance->processBlock(block, midi);
        }
        catch (...) { return invalidate(Fault::output); }
        if (instance->getLatencySamples() != 0) return invalidate(Fault::latency);
        if (block.getNumChannels() != 2 || block.getNumSamples() != frames)
            return invalidate(Fault::output);
        for (int ch=0;ch<2;++ch)
            for (int n=0;n<frames;++n)
            {
                auto val=block.getSample(ch,n);
                if (!finite(val) || std::abs(val) > 32.0f) return invalidate(Fault::output);
            }
        if (preparedEpoch != configEpoch.load(std::memory_order_acquire))
            return invalidate(Fault::invalidConfiguration);
        if (channels == 1)
        {
            auto* dst = buffer.getWritePointer(0);
            auto* left = block.getReadPointer(0);
            auto* right = block.getReadPointer(1);
            for (int n=0;n<frames;++n) dst[n]=0.5f*(left[n]+right[n]);
        }
        else for (int ch=0;ch<2;++ch) buffer.copyFrom(ch,0,block,ch,0,frames);
        return true;
    }

private:
    bool invalidate(Fault why) noexcept
    {
        ready.store(false, std::memory_order_release); fault.store(why); return false;
    }
    std::atomic<int> configuredRate { 0 }, configuredFrames { 0 }, configEpoch { 0 };
    std::atomic<bool> ready { false };
    std::atomic<Fault> fault { Fault::none };
    int preparedEpoch = -1, preparedFrames = 0;
    juce::SpinLock instanceLock;
    std::unique_ptr<juce::AudioProcessor> instance;
    juce::AudioBuffer<float> scratch;
    juce::MidiBuffer midi;
    juce::String activeName;
};
} // namespace ToneLabExternal
