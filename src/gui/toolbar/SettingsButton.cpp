#include "SettingsButton.h"
#include "BYOD.h"
#include "gui/pedalboard/BoardViewport.h"
#include "processors/chain/ProcessorChainPortMagnitudesHelper.h"
#include "state/ParamForwardManager.h"

namespace SettingsColours
{
const Colour onColour = Colours::yellow;
const Colour offColour = Colours::white;
} // namespace SettingsColours

SettingsButton::SettingsButton (BYOD& processor, chowdsp::OpenGLHelper* oglHelper) : DrawableButton ("Settings", DrawableButton::ImageOnButtonBackground),
                                                                                     proc (processor),
                                                                                     openGLHelper (oglHelper)
#if BYOD_ENABLE_ADD_ON_MODULES
                                                                                     ,
                                                                                     modulePacksDialog (*this, processor.getPresetManager())
#endif
{
    Logger::writeToLog ("Checking OpenGL availability...");
    const auto shouldUseOpenGLByDefault = openGLHelper != nullptr && openGLHelper->isOpenGLAvailable();
#if CHOWDSP_OPENGL_IS_AVAILABLE
    Logger::writeToLog ("OpenGL is available on this system: " + String (shouldUseOpenGLByDefault ? "TRUE" : "FALSE"));
#else
    Logger::writeToLog ("Plugin was built without linking to OpenGL!");
#endif
    pluginSettings->addProperties<&SettingsButton::globalSettingChanged> ({ { openglID, shouldUseOpenGLByDefault } }, *this);
    globalSettingChanged (openglID);

    setComponentID("tone-settings");setEdgeIndent(7);setTooltip(juce::String::fromUTF8("設定"));
    setImages (Drawable::createFromImageData (BinaryData::cogsolid_svg, BinaryData::cogsolid_svgSize).get());
    onClick = [this]
    { showSettingsMenu(); };
}

void SettingsButton::globalSettingChanged (SettingID settingID)
{
    if (settingID != openglID)
        return;

    if (openGLHelper != nullptr)
    {
        const auto shouldUseOpenGL = pluginSettings->getProperty<bool> (openglID);
        if (shouldUseOpenGL == openGLHelper->isAttached())
            return; // no change

        Logger::writeToLog ("Using OpenGL: " + String (shouldUseOpenGL ? "TRUE" : "FALSE"));
        shouldUseOpenGL ? openGLHelper->attach() : openGLHelper->detach();
    }
}

bool SettingsButton::canChangeStandaloneState() const
{
    const auto& practice=proc.getPracticeEngine();
    return !proc.isMonitorArmed()&&!proc.isLivePerformance()
        &&!practice.isRunning()&&!practice.isRecording()&&!practice.isFileBusy();
}

bool SettingsButton::appendStandaloneOptions (PopupMenu& menu)
{
    auto* top=getTopLevelComponent();
    if(proc.wrapperType!=AudioProcessor::wrapperType_Standalone||top==nullptr
        ||!bool(top->getProperties()["tone-lab-standalone-options"]))return false;
    const auto jp=[](const char* s){return juce::String::fromUTF8(s);};
    const bool enabled=canChangeStandaloneState();
    menu.addSectionHeader(jp(enabled?"機器・全体設定":"機器・全体設定（出力OFF／停止時）"));
    const char* names[]{"オーディオ・MIDI機器設定","現在の全体状態を保存…","保存した全体状態を読込…","全体を初期状態に戻す…"};
    for(int choice=1;choice<=4;++choice)
        menu.addItem(jp(names[choice-1]),enabled,false,[self=Component::SafePointer<SettingsButton>(this),window=Component::SafePointer<Component>(top),choice]{
            if(self==nullptr||window==nullptr||!self->canChangeStandaloneState())return;
            if(choice!=4){window->postCommandMessage(0x544c1000+choice);return;}
            AlertWindow::showOkCancelBox(AlertWindow::WarningIcon,juce::String::fromUTF8("全体の初期化"),
                juce::String::fromUTF8("現在のエフェクト状態を初期化します。未保存の音色や録音は失われます。保存済みのファイルは削除しません。続行しますか？"),
                juce::String::fromUTF8("初期化"),juce::String::fromUTF8("取消"),window.getComponent(),
                ModalCallbackFunction::create([self,window](int ok){
                    if(ok&&self!=nullptr&&window!=nullptr&&self->canChangeStandaloneState())
                        window->postCommandMessage(0x544c1004);
                }));
        });
    menu.addSeparator();
    return true;
}

void SettingsButton::showSettingsMenu()
{
    PopupMenu menu;
    appendStandaloneOptions(menu);
    menu.addSectionHeader(juce::String::fromUTF8("表示・その他"));

    addPluginSettingMenuOption (juce::String::fromUTF8("信号ケーブルの可視化"), ProcessorChainPortMagnitudesHelper::cableVizOnOffID, menu, 100);

    if (openGLHelper != nullptr && openGLHelper->isOpenGLAvailable())
        addPluginSettingMenuOption (juce::String::fromUTF8("OpenGLを使用"), openglID, menu, 200);

    if (pluginSettings->hasProperty (ParamForwardManager::refreshParamTreeID))
        addPluginSettingMenuOption (juce::String::fromUTF8("パラメーター一覧を更新"), ParamForwardManager::refreshParamTreeID, menu, 300);

    defaultZoomMenu (menu, 400);
    addPluginSettingMenuOption (juce::String::fromUTF8("接続端子の説明を表示"), BoardViewport::portTooltipsSettingID, menu, 500);

    menu.addSeparator();
    menu.addItem (juce::String::fromUTF8("元の使い方ガイド（英語）"), []
                  { URL ("https://github.com/Chowdhury-DSP/BYOD/blob/main/manual/Manual.md#byod-user-manual").launchInDefaultBrowser(); });
    menu.addItem (juce::String::fromUTF8("元のBYODソースを表示"), []
                  { URL ("https://github.com/Chowdhury-DSP/BYOD").launchInDefaultBrowser(); });

    menu.addItem (juce::String::fromUTF8("診断情報をコピー"), [this]
                  { copyDiagnosticInfo(); });

#if BYOD_ENABLE_ADD_ON_MODULES
    menu.addSeparator();
    menu.addItem ("Purchase Add-On Modules", [this]
                  { modulePacksDialog.show(); });
#endif

    auto options = PopupMenu::Options()
                       .withParentComponent (getParentComponent()->getParentComponent()) // BYODPluginEditor
                       .withTargetComponent (this)
                       .withPreferredPopupDirection (PopupMenu::Options::PopupDirection::downwards)
                       .withStandardItemHeight (27);
    menu.setLookAndFeel (lnfAllocator->getLookAndFeel<ByodLNF>());
    menu.showMenuAsync (options);
}

void SettingsButton::defaultZoomMenu (PopupMenu& menu, int itemID)
{
    PopupMenu defaultZoomMenu;

    const auto curDefaultZoomLevel = pluginSettings->getProperty<double> (BoardViewport::defaultZoomSettingID);
    for (auto zoomExp : { -4, -3, -2, -1, 0, 1, 2, 3, 4 })
    {
        auto zoomLevel = std::pow (1.1, (double) zoomExp);

        PopupMenu::Item item;
        item.itemID = ++itemID;
        item.text = String (int (zoomLevel * 100.0)) + "%";
        item.action = [this, zoomLevel]
        { pluginSettings->setProperty (BoardViewport::defaultZoomSettingID, zoomLevel); };
        item.colour = isWithin (zoomLevel, curDefaultZoomLevel, 0.001) ? SettingsColours::onColour : SettingsColours::offColour;

        defaultZoomMenu.addItem (item);
    }

    menu.addSubMenu (juce::String::fromUTF8("標準の拡大率"), defaultZoomMenu);
}

void SettingsButton::copyDiagnosticInfo()
{
    Logger::writeToLog ("Copying diagnostic info...");
    SystemClipboard::copyTextToClipboard (chowdsp::PluginDiagnosticInfo::getDiagnosticsString (proc));
}

void SettingsButton::addPluginSettingMenuOption (const String& name, const SettingID& id, PopupMenu& menu, int itemID)
{
    const auto isCurrentlyOn = pluginSettings->getProperty<bool> (id);

    PopupMenu::Item item;
    item.itemID = itemID;
    item.text = name;
    item.action = [this, id, isCurrentlyOn]
    { pluginSettings->setProperty (id, ! isCurrentlyOn); };
    item.colour = isCurrentlyOn ? SettingsColours::onColour : SettingsColours::offColour;

    menu.addItem (item);
}
