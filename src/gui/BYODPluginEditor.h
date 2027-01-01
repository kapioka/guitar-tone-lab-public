#pragma once

#include "BYOD.h"
#include "TitleBar.h"
#include "LiveScenePanel.h"
#include "LiveQuickControlPanel.h"
#include "EditQuickInspector.h"
#include "SignalAnalyzerWindow.h"
#include "PracticePanel.h"
#include "pedalboard/BoardViewport.h"
#include "toolbar/ToolBar.h"
#include "utils/ErrorMessageView.h"
#include "utils/HostContextProvider.h"

class BYODPluginEditor : public AudioProcessorEditor
{
public:
    explicit BYODPluginEditor (BYOD& plugin,juce::File liveSlotFile=ToneLabScenes::SlotStore::defaultFile());
    ~BYODPluginEditor() override;

    void paint (Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& press) override;
    bool keyStateChanged(bool isKeyDown) override;

    int getControlParameterIndex (Component& c) override;

    auto& getErrorMessageView() { return errorMessageView; }

private:
    void setResizeBehaviour();

    BYOD& plugin;
    HostContextProvider hostContextProvider;

    ComponentBoundsConstrainer constrainer;

    chowdsp::SharedLNFAllocator lnfAllocator;
    TitleBar titleBar;
    BoardViewport board;
    ToolBar toolBar;
    std::unique_ptr<LiveScenePanel> livePanel;
    std::unique_ptr<LiveQuickControlPanel> liveQuickBoard;
    std::unique_ptr<EditQuickInspector> editInspector;
    juce::Label liveDisplay;
    PresetsComp* footerPresets=nullptr;
    std::unique_ptr<SignalAnalyzerWindow> signalAnalyzer;
    std::unique_ptr<ToneLabPractice::PracticeToolbar> practiceToolbar;
    ErrorMessageView errorMessageView;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BYODPluginEditor)
};
