#pragma once
#include "SignalAnalyzerPanel.h"

// Separate non-modal utility window; tests suppress the OS peer but exercise the same content.
class SignalAnalyzerWindow final : public juce::DocumentWindow
{
public:
    explicit SignalAnalyzerWindow(RealtimeAnalyzerTap& tap, bool createNativePeer=true)
        : juce::DocumentWindow(juce::String::fromUTF8("波形・周波数アナライザー"),juce::Colour(0xff11110f),juce::DocumentWindow::maximiseButton|juce::DocumentWindow::closeButton,createNativePeer),
          nativePeer(createNativePeer)
    {
        setUsingNativeTitleBar(nativePeer);
        setResizable(true,true);setResizeLimits(500,300,8192,8192);
        panel=new SignalAnalyzerPanel(tap);panel->setSize(780,430);setContentOwned(panel,false);
        // A peerless test window has no desktop monitor on headless hosts.
        if(nativePeer)centreWithSize(780,460);else setSize(780,460);
        setWantsKeyboardFocus(false);setMouseClickGrabsKeyboardFocus(false);
        setVisible(false);
    }
    ~SignalAnalyzerWindow() override { if(panel!=nullptr)panel->setEnabledAnalysis(false); }
    void setAnalysisVisible(bool enable)
    {
        if(panel==nullptr)return;
        panel->setEnabledAnalysis(enable);setVisible(enable);
        if(enable&&nativePeer)toFront(false);
    }
    bool isAnalyzing()const noexcept { return panel!=nullptr&&panel->isActive(); }
    void closeButtonPressed() override { setAnalysisVisible(false);if(onClosed)onClosed(); }
    std::function<void()> onClosed;
private:
    SignalAnalyzerPanel* panel=nullptr; // Owned by DocumentWindow.
    bool nativePeer;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SignalAnalyzerWindow)
};
