#include "ExternalVst3Node.h"
#include "gui/pedalboard/editors/ProcessorEditor.h"
#include "gui/ToneLabUiSupport.h"
#include "BYOD.h"

namespace
{
String jp(const char* s) { return String::fromUTF8(s); }
ExternalVst3Node* nodeFrom(const Component::SafePointer<ProcessorEditor>& safe)
{
    if (safe == nullptr) return nullptr;
    return dynamic_cast<ExternalVst3Node*>(safe->getProcPtr());
}
BYOD* owner(const Component::SafePointer<ProcessorEditor>& safe)
{
    auto* e=safe==nullptr?nullptr:safe->findParentComponentOfClass<AudioProcessorEditor>();
    auto* p=e==nullptr?nullptr:dynamic_cast<BYOD*>(e->getAudioProcessor());
    return p!=nullptr&&p->wrapperType==AudioProcessor::wrapperType_Standalone?p:nullptr;
}
}

ExternalVst3Node::ExternalVst3Node(UndoManager* um)
    : BaseProcessor(ToneLabExternal::nodeName,layout(),um)
{
    uiOptions.backgroundColour=Colour(0xff283849);
    uiOptions.info.description="Experimental explicit VST3 host. Zero latency stereo audio effects only. No automatic loading.";
    uiOptions.info.authors={"Guitar Tone Lab"};
}
ExternalVst3Node::~ExternalVst3Node() { clearCurrentInstance(); }

bool ExternalVst3Node::canConfigure() const
{
    if (!MessageManager::getInstance()->isThisTheMessageThread()) return false;
    auto* p=owner(getEditor());
    return p!=nullptr && !p->isMonitorArmed() && !p->isLivePerformance();
}

void ExternalVst3Node::markDirty()
{
    if (auto* p=owner(getEditor()))
        p->getPresetManager().setIsDirty(true);
}

void ExternalVst3Node::warn(const String& message)
{
    lastError=message;
    if (getEditor()!=nullptr)
        AlertWindow::showAsync(MessageBoxOptions().withIconType(MessageBoxIconType::WarningIcon)
                               .withTitle(jp("外部VST3（試験機能）")).withMessage(message)
                               .withButton("OK").withAssociatedComponent(getEditor().getComponent()),nullptr);
}

String ExternalVst3Node::displayStatus() const
{
    const ScopedLock lock(stateLock);
    if (host.isReady()) return host.loadedName()+" / 0 samples";
    if (unreadableState!=nullptr) return jp("状態読込不可・バイパス");
    if (host.getFault()==ToneLabExternal::Fault::latency) return jp("遅延あり・バイパス");
    if (host.getFault()==ToneLabExternal::Fault::output) return jp("異常出力・バイパス");
    if (saved.valid) return saved.name+jp(" / 要再選択・バイパス");
    return jp("未選択・バイパス");
}

bool ExternalVst3Node::getCustomComponents(OwnedArray<Component>& comps,chowdsp::HostContextProvider&)
{
    class Status final : public Component, private Timer
    {
    public:
        explicit Status(ExternalVst3Node& n) : node(n)
        {
            addAndMakeVisible(label);
            label.setJustificationType(Justification::centred);
            label.setFont(ToneLabUi::font(13));
            label.setColour(Label::textColourId,Colours::white);
            startTimerHz(4);
            timerCallback();
        }
        void resized() override { label.setBounds(getLocalBounds().reduced(2)); }
        void timerCallback() override { label.setText(node.displayStatus(),dontSendNotification); }
    private:
        ExternalVst3Node& node;
        Label label;
    };
    comps.add(new Status(*this));
    return true;
}

void ExternalVst3Node::addToPopupMenu(PopupMenu& menu)
{
    BaseProcessor::addToPopupMenu(menu);
    const Component::SafePointer<ProcessorEditor> safe(getEditor());
    menu.addItem(displayStatus(),false,false,[]{});
#if JUCE_PLUGINHOST_VST3
    menu.addItem(jp("信頼済みVST3を選択（出力OFF）"),canConfigure(),false,
        [safe]{if(auto* n=nodeFrom(safe))n->chooseExplicitFile();});
    menu.addItem(jp("プラグイン画面を開く"),canConfigure()&&host.isReady(),false,
        [safe]{if(auto* n=nodeFrom(safe))n->openPluginEditor();});
    menu.addItem(jp("VST3状態を保存（出力OFF）"),canConfigure()&&host.isReady(),false,
        [safe]{if(auto* n=nodeFrom(safe))n->captureState();});
#else
    menu.addItem(jp("このビルドはVST3読込無効"),false,false,[]{});
#endif
}

void ExternalVst3Node::chooseExplicitFile()
{
#if JUCE_PLUGINHOST_VST3
    if (!canConfigure()) return;
    const Component::SafePointer<ProcessorEditor> safe(getEditor());
    // Choose a specific file or .vst3 bundle, never recursively scan a directory.
    auto pending=std::make_shared<FileChooser>(jp("信頼済みのVST3ファイルを選択"),File{},"*",true);
    chooser=pending;
    pending->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::canSelectDirectories,
        [safe](const FileChooser& c)
        {
            auto* n=nodeFrom(safe);
            if(n==nullptr||!n->canConfigure()||c.getResults().size()!=1) return;
            auto path=c.getResult();
            if (!ToneLabExternal::validSelectedFile(path))
            {
                n->warn(jp("ローカルのVST3ファイル／バンドルを1つ選択してください。"));
                return;
            }
            // Loading a VST3 runs third-party native code. This confirmation never grants
            // standing permission to later execute a file named in a preset.
            AlertWindow::showAsync(MessageBoxOptions().withIconType(MessageBoxIconType::WarningIcon)
                .withTitle(jp("VST3実行の確認"))
                .withMessage(jp("選択したプラグインのコードをこのアプリ内で実行します。信頼できる入手元のみ使用してください。クラッシュ隔離はありません。\n\n")+path.getFullPathName())
                .withButton(jp("このファイルを試す")).withButton(jp("キャンセル")).withAssociatedComponent(safe.getComponent()),
                [safe,path](int result){if(result==1)if(auto* m=nodeFrom(safe))m->approvedLoad(path);});
        });
#endif
}

void ExternalVst3Node::approvedLoad(const File& path)
{
#if JUCE_PLUGINHOST_VST3
    if (!canConfigure() || !ToneLabExternal::validSelectedFile(path)) return;
    const ScopedLock lock(stateLock);
    if (unreadableState!=nullptr) {warn(jp("保存状態が破損しています。元ノードの保存を保持するため、別ノードで選択してください。"));return;}
    auto candidateManager=std::make_unique<AudioPluginFormatManager>();
    auto vst3=std::make_unique<VST3PluginFormat>();
    OwnedArray<PluginDescription> descriptions;
    try { vst3->findAllTypesForFile(descriptions,path.getFullPathName()); }
    catch (...) {warn(jp("VST3の確認時に例外が発生しました。"));return;}
    const PluginDescription* selected=nullptr;
    for(auto* d:descriptions)
    {
        if(!ToneLabExternal::allowedDescriptor(*d))continue;
        if(saved.valid&&!saved.matches(*d))continue;
        if(selected!=nullptr){warn(jp("複数のVST3クラスがあります。この試験版では単独クラスのみ選択できます。"));return;}
        selected=d;
    }
    if(selected==nullptr){warn(jp("対応するVST3オーディオエフェクトがありません。状態のあるノードは同じ製品を選んでください。"));return;}
    if(saved.valid && saved.version!=selected->version)
    {
        warn(jp("保存時と別のプラグイン版です。状態保護のため読み込みを停止しました。"));return;
    }
    const auto desc=*selected;
    candidateManager->addFormat(vst3.release());
    String error;
    std::unique_ptr<AudioPluginInstance> instance;
    auto [rate,frames]=host.processingConfiguration();
    if(rate<=0||frames<=0){warn(jp("オーディオ設定がまだ準備できていません。"));return;}
    try { instance=candidateManager->createPluginInstance(desc,double(rate),frames,error); }
    catch (...) {warn(jp("VST3の生成時に例外が発生しました。"));return;}
    if(instance==nullptr){warn(jp("VST3を生成できません: ")+error);return;}
    closePluginEditor();
    if(!host.installOnControlThread(std::move(instance),desc.name,saved.valid?&saved:nullptr,error))
    {warn(jp("このVST3の試験読込はできません: ")+error);return;}
    // Destroy old manager only after its old plugin instance has been destroyed.
    formatManager=std::move(candidateManager);
    if(!saved.valid)
    {
        saved.name=desc.name; saved.manufacturer=desc.manufacturerName; saved.version=desc.version;
        saved.uid=desc.uniqueId; saved.legacyUid=desc.deprecatedUid; saved.valid=true;
    }
    captureState();
    lastError.clear();
    markDirty();
#else
    ignoreUnused(path);
#endif
}

void ExternalVst3Node::openPluginEditor()
{
    if (!canConfigure()||!host.isReady()) return;
    if(pluginWindow!=nullptr){pluginWindow->setVisible(true);pluginWindow->toFront(true);return;}
    auto* p=host.instanceOnControlThread();
    if(p==nullptr||!p->hasEditor()){warn(jp("このプラグインには専用画面がありません。"));return;}
    if(auto* editor=p->createEditorIfNeeded())
        pluginWindow=std::make_unique<PluginWindow>(host.loadedName(),editor);
}

void ExternalVst3Node::captureState()
{
    const ScopedLock lock(stateLock);
    if(!canConfigure()||!saved.valid||!host.isReady())return;
    auto bytes=saved.bytes;
    if(!host.captureOnControlThread(bytes)){warn(jp("VST3の状態を保存できません。前の状態は保持します。"));return;}
    saved.bytes=std::move(bytes);
    markDirty();
}

std::unique_ptr<XmlElement> ExternalVst3Node::toXML()
{
    const ScopedLock lock(stateLock);
    // Never execute the plugin's state call from a host/non-message thread.
    // Explicit control-thread save while monitoring is off is the update authority.
    if(canConfigure()&&host.isReady())
    {
        auto bytes=saved.bytes;
        if(host.captureOnControlThread(bytes))saved.bytes=std::move(bytes);
    }
    auto x=BaseProcessor::toXML();
    if(unreadableState!=nullptr)x->addChildElement(new XmlElement(*unreadableState));
    else if(auto state=saved.xml())x->addChildElement(state.release());
    return x;
}
void ExternalVst3Node::fromXML(XmlElement* x,const chowdsp::Version& version,bool pos)
{
    if (x==nullptr || !x->hasTagName("Parameters")) return;
    // State loading in BYOD is deferred to the message thread. Preset data never loads code.
    if (!MessageManager::getInstance()->isThisTheMessageThread()) return;
    const ScopedLock lock(stateLock);
    clearCurrentInstance();
    unreadableState.reset();
    auto* data=x->getChildByName("external_vst3_state");
    saved=ToneLabExternal::SavedState::fromXml(data);
    if(data!=nullptr&&!saved.valid&&data->getAllSubText().length()<=ToneLabExternal::maxStateBytes*2+64)
        unreadableState=std::make_unique<XmlElement>(*data);
    // Avoid putting the external state child into the parameter ValueTree.
    XmlElement parameters(*x);
    if(auto* tag=parameters.getChildByName("external_vst3_state"))parameters.removeChildElement(tag,true);
    BaseProcessor::fromXML(&parameters,version,pos);
}
void ExternalVst3Node::closePluginEditor(){pluginWindow.reset();}
void ExternalVst3Node::clearCurrentInstance()
{
    closePluginEditor();
    host.clearOnControlThread();
    formatManager.reset();
}
void ExternalVst3Node::releaseMemory()
{
    const ScopedLock lock(stateLock);
    // Called after the processor has been removed from graph traversal, on message thread.
    // Keep last state in the node for undo; never silently load executable code on undo.
    if(host.isReady()&&saved.valid)
    {
        auto bytes=saved.bytes;
        if(host.captureOnControlThread(bytes))saved.bytes=std::move(bytes);
    }
    clearCurrentInstance();
}
