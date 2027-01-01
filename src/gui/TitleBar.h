#pragma once

#include <pch.h>
#include "gui/utils/ToneLabHardwareSkin.h"
#include "gui/ToneLabUiSupport.h"

class BYOD;
class TitleBar : public Component, private Timer
{
public:
    explicit TitleBar (BYOD& plugin);
    ~TitleBar() override;

    void paint (Graphics& g) override;
    void resized() override;
    Component& getInputMeter() noexcept{return inputMeter;}
    Component& getOutputMeter() noexcept{return outputMeter;}
    void restorePeakMeters(){addAndMakeVisible(inputMeter);addAndMakeVisible(outputMeter);resized();}
    std::function<void(bool)> onAnalyzerToggle;
    void setAnalyzerToggleState(bool enabled){analyzer.setToggleState(enabled,juce::dontSendNotification);}

private:
    void timerCallback() override;
    BYOD& processor;
    TextButton monitor { "MONITOR OFF" };
    TextButton analyzer;
    struct PeakMeter final : juce::Component,juce::SettableTooltipClient
    {
        explicit PeakMeter(const juce::String& s):label(s){}
        juce::String label;float peak=0.f;
        void update(float next,bool hardReset=false){peak=hardReset?0.f:juce::jmax(next,peak*0.58f);repaint();}
        void paintCompact(juce::Graphics& g){
            auto r=getLocalBounds().toFloat().reduced(1.f);
            const auto db=juce::Decibels::gainToDecibels(peak,-60.f);
            const auto fraction=juce::jlimit(0.f,1.f,(db+60.f)/60.f);
            const auto name=juce::String::fromUTF8(label=="IN"?"入力レベル":"出力レベル");
            const auto caption=name+"  "+(db<=-60.f?juce::String("-inf"):juce::String(db,0))+" dB";
            const float radius=r.getHeight()*.5f;
            juce::Path pill;pill.addRoundedRectangle(r,radius);
            g.setColour(juce::Colour(0xff171411));g.fillPath(pill);
            g.setFont(ToneLabUi::font(juce::jlimit(11.f,14.f,r.getHeight()*.94f),true));
            g.setColour(juce::Colour(0xffe8dfd0));g.drawFittedText(caption,r.toNearestInt().reduced(4,0),juce::Justification::centred,1,.65f);
            if(fraction>0){
                juce::Graphics::ScopedSaveState state(g);
                g.reduceClipRegion(pill);g.reduceClipRegion(r.withWidth(r.getWidth()*fraction).toNearestInt());
                g.setColour(peak>=.98f?juce::Colour(0xffbf7264):juce::Colour(0xffbba071));g.fillRect(r);
                g.setColour(juce::Colour(0xff21190e));g.drawFittedText(caption,r.toNearestInt().reduced(4,0),juce::Justification::centred,1,.65f);
            }
            g.setColour(juce::Colour(0xff625443));g.drawRoundedRectangle(r,radius,1.f);
        }
        void paint(juce::Graphics& g)override
        {
            if(getHeight()<32){paintCompact(g);return;}
            auto a=getLocalBounds().reduced(3,4);
            auto txt=a.removeFromTop(16);
            g.setColour(juce::Colour(0xFFF2E6D2));g.setFont(13.f);
            const auto db=juce::Decibels::gainToDecibels(peak,-60.f);
            g.drawText(label,txt.removeFromLeft(28),juce::Justification::centredLeft);
            g.drawText(db<=-60.f?"-inf":juce::String(db,0)+" dB",txt,juce::Justification::centredRight);
            a.removeFromTop(3);auto track=a.removeFromTop(8).toFloat();
            ToneLabSkin::gauge(g,track,juce::jlimit(0.f,1.f,(db+60.f)/60.f),peak>=0.98f);
        }
    };
    PeakMeter inputMeter{"IN"},outputMeter{"OUT"};
    chowdsp::TitleComp titleComp;

    struct DSPCredit : chowdsp::StandardInfoProvider
    {
        static juce::String getManufacturerString() { return "Chowdhury DSP"; }
        static juce::URL getManufacturerWebsiteURL() { return juce::URL { "https://chowdsp.com" }; }
    };
    using BYODInfoComp = chowdsp::InfoComp<BYOD, DSPCredit>;
    std::unique_ptr<BYODInfoComp> infoComp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TitleBar)
};
