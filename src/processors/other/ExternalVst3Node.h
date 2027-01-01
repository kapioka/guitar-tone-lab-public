// Guitar Tone Lab external host preview; GPL-3.0.
#pragma once
#include "processors/BaseProcessor.h"
#include "processors/ParameterHelpers.h"
#include "ExternalVst3HostCore.h"

class ExternalVst3Node final : public BaseProcessor
{
public:
    explicit ExternalVst3Node(UndoManager* um);
    ~ExternalVst3Node() override;
    ProcessorType getProcessorType() const override { return Utility; }
    std::unique_ptr<XmlElement> toXML() override;
    void fromXML(XmlElement*, const chowdsp::Version&, bool loadPosition = true) override;
    void addToPopupMenu(PopupMenu&) override;
    bool getCustomComponents(OwnedArray<Component>&, chowdsp::HostContextProvider&) override;
    ToneLabExternal::SavedState stateForTests() const { const ScopedLock lock(stateLock); return saved; }

protected:
    void prepare(double rate, int samples) override { host.setProcessingConfiguration(rate, samples); }
    void releaseMemory() override;
    void processAudio(AudioBuffer<float>& buffer) override { host.process(buffer); }
    void processAudioBypassed(AudioBuffer<float>&) override {}

private:
    static ParamLayout layout()
    {
        auto params=ParameterHelpers::createBaseParams();
        return {params.begin(),params.end()};
    }
    bool canConfigure() const;
    String displayStatus() const;
    void chooseExplicitFile();
    void approvedLoad(const File&);
    void openPluginEditor();
    void captureState();
    void warn(const String&);
    void closePluginEditor();
    void clearCurrentInstance();
    void markDirty();

    class PluginWindow final : public DocumentWindow
    {
    public:
        PluginWindow(const String& title, AudioProcessorEditor* content)
            : DocumentWindow(title, Colours::darkgrey, DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar(true);
            setResizable(true,false);
            setContentOwned(content,true);
            centreAroundComponent(nullptr,jmax(320,getWidth()),jmax(200,getHeight()));
            setVisible(true);
        }
        void closeButtonPressed() override { setVisible(false); }
    };

    // Window must be released before its underlying instance.
    ToneLabExternal::HostCore host;
    mutable CriticalSection stateLock;
    ToneLabExternal::SavedState saved;
    std::unique_ptr<XmlElement> unreadableState;
    std::unique_ptr<AudioPluginFormatManager> formatManager;
    std::unique_ptr<PluginWindow> pluginWindow;
    std::shared_ptr<FileChooser> chooser;
    String lastError;
};
