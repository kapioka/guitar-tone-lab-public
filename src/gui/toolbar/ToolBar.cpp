#include "ToolBar.h"
#include "BYOD.h"
#include "gui/GUIConstants.h"

namespace GUIColours = GUIConstants::Colours;

ToolBar::ToolBar (BYOD& plugin, chowdsp::HostContextProvider& hostContextProvider) : undoRedoComp (plugin.getUndoManager()),
                                                                                     globalParamControls (plugin.getVTS(),
                                                                                                          hostContextProvider,
                                                                                                          plugin.getOversampling()),
                                                                                     settingsButton (plugin, plugin.getOpenGLHelper()),
                                                                                     cpuMeter (plugin.getLoadMeasurer()),
                                                                                     presetsComp (reinterpret_cast<PresetManager&> (plugin.getPresetManager()))
{
    addAndMakeVisible (undoRedoComp);
    addAndMakeVisible (globalParamControls);

    addAndMakeVisible (settingsButton);

    addAndMakeVisible (cpuMeter);


    addAndMakeVisible (presetsComp);
    presetsComp.setColour (chowdsp::PresetsComp::textHighlightColourID, GUIColours::titleTextColour);
}

PresetsComp& ToolBar::movePresetSelectorTo(Component& destination)
{
    footerSelector=true;destination.addAndMakeVisible(presetsComp);
    resetTone.setComponentID("tone-reset");resetTone.setButtonText(juce::String::fromUTF8("調整をリセット"));
    resetTone.setTooltip(juce::String::fromUTF8("読み込んだ時点の音色に戻します。保存済みの枠は変わりません"));
    resetTone.onClick=[this]{if(onResetTone)onResetTone();};addAndMakeVisible(resetTone);
    return presetsComp;
}

void ToolBar::paint (Graphics& g)
{
    g.fillAll (GUIColours::barBackgroundShade);
}

void ToolBar::resized()
{
    auto bounds = getLocalBounds().reduced (4, 0);

    const auto undoRedoWidth = proportionOfHeight (1.75f);
    undoRedoComp.setBounds (bounds.removeFromLeft (undoRedoWidth));

    bounds.removeFromLeft (3);
    if(footerSelector)resetTone.setBounds(bounds.removeFromLeft(juce::jlimit(110,154,proportionOfWidth(.12f))).reduced(2,7));
    const int loadWidth=footerSelector?juce::jlimit(94,116,proportionOfWidth(.095f)):juce::jlimit(68,90,proportionOfWidth(.075f));
    const int controlsWidth=footerSelector?juce::jlimit(0,820,bounds.getWidth()-getHeight()-loadWidth-3):proportionOfWidth(.42f);
    globalParamControls.setBounds (bounds.removeFromLeft(controlsWidth));
    bounds.removeFromLeft (3);

    settingsButton.setBounds (bounds.removeFromRight (getHeight()).reduced (4));
    cpuMeter.setBounds (bounds.removeFromRight (footerSelector?juce::jlimit(94,116,proportionOfWidth(.095f)):juce::jlimit(68,90,proportionOfWidth(.075f))).reduced (3, 8));

    if(!footerSelector)presetsComp.setBounds (bounds.reduced (0, 5));
}
