#include "TitleBar.h"
#include "gui/utils/ToneLabRecessedControl.h"
#include "gui/ToneLabUiSupport.h"
#include "BYOD.h"
#include "GUIConstants.h"

namespace GUIColours = GUIConstants::Colours;

TitleBar::TitleBar (BYOD& plugin) : processor(plugin)
{
    if (plugin.wrapperType == AudioProcessor::wrapperType_Standalone)
    {
        addAndMakeVisible(monitor);
        setComponentID("tone-title-bar");
        inputMeter.setComponentID("tone-input-level");outputMeter.setComponentID("tone-output-level");
        inputMeter.setTooltip(juce::String::fromUTF8("調整前の実際の入力レベル（表示のみ）"));
        outputMeter.setTooltip(juce::String::fromUTF8("最終出力の実測レベル（出力OFFでは無音）"));
        inputMeter.setInterceptsMouseClicks(false,false);outputMeter.setInterceptsMouseClicks(false,false);
        addAndMakeVisible(inputMeter);addAndMakeVisible(outputMeter);
        processor.setPeakMetersVisible(true);
        analyzer.setButtonText(juce::String::fromUTF8("波形・周波数"));
        analyzer.setClickingTogglesState(true);
        analyzer.setWantsKeyboardFocus(false);
        analyzer.setMouseClickGrabsKeyboardFocus(false);
        analyzer.onClick=[this]{if(onAnalyzerToggle)onAnalyzerToggle(analyzer.getToggleState());};
        addAndMakeVisible(analyzer);
        monitor.setMouseClickGrabsKeyboardFocus(false);
        ToneLabSkin::markRaisedControl(monitor);
        monitor.setTooltip (juce::String::fromUTF8("機器とヘッドホンの音量を下げてから試奏開始。再度押すとすぐミュート。"));
        monitor.onClick = [this] { processor.setMonitorArmed(! processor.isMonitorArmed()); timerCallback(); };
        startTimerHz(10);
        timerCallback();
    }
    addAndMakeVisible (titleComp);
    titleComp.setColour (chowdsp::TitleComp::text1ColourID, GUIColours::titleTextColour);

    infoComp = std::make_unique<BYODInfoComp> (plugin);
    addAndMakeVisible (infoComp.get());
    infoComp->setColour (BYODInfoComp::text1ColourID, GUIColours::infoTextColour);
}

TitleBar::~TitleBar() { stopTimer();processor.setPeakMetersVisible(false); }

void TitleBar::timerCallback()
{
    const bool armed = processor.isMonitorArmed();
    inputMeter.update(processor.readPeakMeter(true));outputMeter.update(processor.readPeakMeter(false),!armed);
    monitor.setWantsKeyboardFocus(!processor.isLivePerformance());
    monitor.setButtonText (armed ? juce::String::fromUTF8("出力ON・停止") : juce::String::fromUTF8("出力OFF・試奏開始"));
    monitor.setToggleState(armed,juce::dontSendNotification);
    monitor.setColour(TextButton::buttonColourId,juce::Colour(0xFF333336));
    monitor.setColour(TextButton::buttonOnColourId,juce::Colour(0xFFE9B34C));
    monitor.setColour(TextButton::textColourOffId,Colours::white);
    monitor.setColour(TextButton::textColourOnId,juce::Colour(0xFFFFE1A2));
}

void TitleBar::paint (Graphics& g)
{
    g.fillAll (GUIConstants::Colours::barBackgroundShade);
}

void TitleBar::resized()
{
    auto bounds = getLocalBounds().reduced (10, 0);

    const auto titleFont = 0.85f * (float) getHeight();
    titleComp.setStrings ("GUITAR TONE LAB", {}, titleFont * 0.60f);
    const auto titleWidth = proportionOfWidth (0.25f);
    titleComp.setBounds (bounds.removeFromLeft (titleWidth));

    if (monitor.isVisible())
        monitor.setBounds(bounds.removeFromLeft(jmin(180, bounds.getWidth()/2)).reduced(4, 4));

    if (analyzer.isVisible())
        analyzer.setBounds(bounds.removeFromLeft(jmin(114,bounds.getWidth()/2)).reduced(3,4));

    if(inputMeter.isVisible()&&inputMeter.getParentComponent()==this)
    {
        inputMeter.setBounds(bounds.removeFromLeft(88).reduced(1));outputMeter.setBounds(bounds.removeFromLeft(88).reduced(1));
    }
    const auto infoWidth = jmin (bounds.getWidth(), 400);
    infoComp->setBounds (bounds.removeFromRight (infoWidth));
}
