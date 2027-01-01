#include "BYODPluginEditor.h"
#include "GUIConstants.h"
#include "utils/LookAndFeels.h"

BYODPluginEditor::BYODPluginEditor (BYOD& p,juce::File liveSlotFile) : AudioProcessorEditor (p),
                                               plugin (p),
                                               hostContextProvider (plugin, *this),
                                               titleBar (plugin),
                                               board (plugin.getVTS(), plugin.getProcChain(), hostContextProvider),
                                               toolBar (plugin, hostContextProvider)
{
    setLookAndFeel (lnfAllocator->addLookAndFeel<ByodLNF>());

    addAndMakeVisible (titleBar);
    addAndMakeVisible (toolBar);
    toolBar.setComponentID("preset-toolbar");
    addAndMakeVisible (board);
    board.setComponentID("edit-graph");
    addChildComponent (errorMessageView);
    if(plugin.wrapperType==juce::AudioProcessor::wrapperType_Standalone)
    {
        titleBar.onAnalyzerToggle=[this](bool enable)
        {
            if(enable&&signalAnalyzer==nullptr)
            {
                signalAnalyzer=std::make_unique<SignalAnalyzerWindow>(plugin.getAnalyzerTap());
                signalAnalyzer->onClosed=[this]{titleBar.setAnalyzerToggleState(false);};
            }
            if(signalAnalyzer!=nullptr)signalAnalyzer->setAnalysisVisible(enable);
        };
        practiceToolbar=std::make_unique<ToneLabPractice::PracticeToolbar>(plugin);
        addAndMakeVisible(*practiceToolbar);
        livePanel=std::make_unique<LiveScenePanel>(plugin,std::move(liveSlotFile));
        addAndMakeVisible(*livePanel);
        livePanel->setComponentID("live-scene-panel");
        footerPresets=&toolBar.movePresetSelectorTo(*this);
        toolBar.setLevelMeters(&titleBar.getInputMeter(),&titleBar.getOutputMeter());
        titleBar.resized();
        toolBar.onResetTone=[this]{livePanel->requestResetTone();};
        liveQuickBoard=std::make_unique<LiveQuickControlPanel>(plugin);
        addChildComponent(*liveQuickBoard);
        editInspector=std::make_unique<EditQuickInspector>(plugin);
        addAndMakeVisible(*editInspector);
        board.setEditSelectionCallback([this](ProcessorEditor* selected){if(editInspector!=nullptr)editInspector->select(selected);});
        editInspector->onLoopCreated=[this](BaseProcessor* effect,BaseProcessor* send,BaseProcessor* mixer){board.arrangeNewParallelLoop(effect,send,mixer);};
        editInspector->onExpandLoop=[this](bool expanded){board.setLoopInternalsVisible(expanded);};
        board.setRoutingCallbacks([this]{return !plugin.isMonitorArmed()&&!plugin.isLivePerformance();},
            [this](const juce::String& message){
                if(editInspector!=nullptr)editInspector->showRoutingNotice(message);
                if(message.contains(juce::String::fromUTF8("接続完了")))plugin.getPresetManager().setIsDirty(true);
            });
        editInspector->setEditingVisible(true);
        liveDisplay.setFont(ToneLabUi::font(16.0f,true));
        liveDisplay.setColour(juce::Label::backgroundColourId,juce::Colour(0xFF352719));
        liveDisplay.setColour(juce::Label::outlineColourId,juce::Colour(0xFFE9AF64));
        liveDisplay.setJustificationType(juce::Justification::centredLeft);
        liveDisplay.setBorderSize(juce::BorderSize<int>(1,8,1,8));
        liveDisplay.setColour(juce::Label::textColourId,juce::Colours::white);
        addChildComponent(liveDisplay);
        liveDisplay.setComponentID("live-tone-header");
        livePanel->onModeChanged=[this](bool playing)
        {
            if(playing){titleBar.restorePeakMeters();toolBar.setLevelMeters(nullptr,nullptr);}
            else {toolBar.setLevelMeters(&titleBar.getInputMeter(),&titleBar.getOutputMeter());titleBar.resized();}
            board.setVisible(!playing);
            toolBar.setVisible(!playing);
            toolBar.setEnabled(!playing);
            if(footerPresets!=nullptr)footerPresets->setVisible(!playing);
            liveDisplay.setVisible(playing);
            if(liveQuickBoard!=nullptr)liveQuickBoard->setPerformanceVisible(playing);
            if(editInspector!=nullptr)editInspector->setEditingVisible(!playing);
            resized();
        };
        livePanel->onActiveChanged=[this](const juce::String& text)
        {
            if(plugin.isLivePerformance())liveDisplay.setText(text,juce::dontSendNotification);
            else if(footerPresets!=nullptr)footerPresets->setFooterCaption(text);
        };
        livePanel->refreshFromEditor();
        setWantsKeyboardFocus(true);
    }

    setResizeBehaviour();
}

BYODPluginEditor::~BYODPluginEditor() = default;

void BYODPluginEditor::setResizeBehaviour()
{
    using namespace GUIConstants;
    const bool standalone=plugin.wrapperType==juce::AudioProcessor::wrapperType_Standalone;
    constrainer.setSizeLimits (standalone?defaultWidth:int ((float) defaultWidth * 0.5f),
                               standalone?defaultHeight:int ((float) defaultHeight * 0.5f),
                               int ((float) defaultWidth * 5.0f),
                               int ((float) defaultHeight * 5.0f));
    setConstrainer (&constrainer);
    setResizable (true, true);
}

void BYODPluginEditor::paint (Graphics& g)
{
    g.fillAll (GUIConstants::Colours::backgroundGrey);
}

void BYODPluginEditor::resized()
{
    auto bounds = getLocalBounds();
    const auto barHeight = jlimit (44, 58, proportionOfHeight (0.07f));

    titleBar.setBounds (bounds.removeFromTop (barHeight));
    if(practiceToolbar!=nullptr)practiceToolbar->setBounds(bounds.removeFromTop(35));

    if(livePanel!=nullptr)livePanel->setBounds(bounds.removeFromBottom(plugin.isLivePerformance()?201:245));
    if(liveQuickBoard!=nullptr && plugin.isLivePerformance())
    {
        // Use the existing bottom row, not a full-width header. The live graph recovers its 48 px.
        liveDisplay.setBounds(livePanel!=nullptr?getLocalArea(livePanel.get(),livePanel->getToneDisplayBounds()):juce::Rectangle<int>{});
        liveQuickBoard->setBounds(bounds);
        errorMessageView.setBounds(getLocalBounds());
        return;
    }

#if JUCE_IOS
    toolBar.setBounds (bounds.removeFromTop (barHeight));
#else
    toolBar.setBounds (livePanel!=nullptr?bounds.removeFromTop(barHeight):bounds.removeFromBottom(barHeight));
#endif

    if(editInspector!=nullptr)
        editInspector->setBounds(bounds.removeFromRight(juce::jlimit(200,290,bounds.getWidth()/4)).reduced(3));
    board.setBounds (bounds);
    if(footerPresets!=nullptr&&livePanel!=nullptr)footerPresets->setBounds(getLocalArea(livePanel.get(),livePanel->getPresetSelectorBounds()));
    liveDisplay.setBounds(livePanel!=nullptr?getLocalArea(livePanel.get(),livePanel->getToneDisplayBounds()):juce::Rectangle<int>{});

    errorMessageView.setBounds (getLocalBounds());
}

bool BYODPluginEditor::keyPressed(const juce::KeyPress& press)
{
    return livePanel!=nullptr && livePanel->handleKey(press);
}

bool BYODPluginEditor::keyStateChanged(bool isKeyDown)
{
    return livePanel!=nullptr && livePanel->keyStateChanged(isKeyDown);
}

int BYODPluginEditor::getControlParameterIndex (Component& comp)
{
    return hostContextProvider.getParameterIndexForComponent (comp);
}