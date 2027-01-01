#pragma once

#include "GlobalParamControls.h"
#include "SettingsButton.h"
#include "UndoRedoComponent.h"
#include "presets/PresetsComp.h"
#include "gui/utils/ToneLabHardwareSkin.h"
#include "gui/ToneLabUiSupport.h"

// Read-only capsule using the actual audio callback load, with UI-only smoothing.
class ToneLabLoadMeter final : public juce::Component, private juce::Timer
{
public:
    explicit ToneLabLoadMeter(const juce::AudioProcessLoadMeasurer& source):meter(source)
    {
        setInterceptsMouseClicks(false,false);setComponentID("tone-processing-load");
        setTitle(juce::String::fromUTF8("処理負荷"));smoother.prepare({20.0,128,1});
        smoother.setAttackTime(500.0);smoother.setReleaseTime(1000.0);startTimerHz(20);
    }
    ~ToneLabLoadMeter() override {stopTimer();}
    static void drawMeter(juce::Graphics& g,juce::Rectangle<float> bounds,double load)
    {
        if(bounds.isEmpty())return;
        auto r=bounds.reduced(1.f);auto radius=r.getHeight()*.5f;
        juce::Path capsule;capsule.addRoundedRectangle(r,radius);
        g.setColour(juce::Colour(0xff171411));g.fillPath(capsule);
        auto fraction=std::isfinite(load)?juce::jlimit(0.0,1.0,load):0.0;
        auto label=juce::String::fromUTF8("負荷 ")+juce::String(int(std::round(fraction*100.0)))+"%";
        auto ink=ToneLabSkin::ivory();g.setFont(ToneLabUi::font(juce::jmin(17.f,r.getHeight()*.58f),true));
        g.setColour(ink);g.drawFittedText(label,r.toNearestInt().reduced(3,0),juce::Justification::centred,1,.55f);
        if(fraction>0.0)
        {
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(capsule);g.reduceClipRegion(r.withWidth(float(fraction)*r.getWidth()).toNearestInt());
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xffbba071),r.getX(),r.getY(),juce::Colour(0xff826943),r.getX(),r.getBottom(),false));
            g.fillRect(r);g.setColour(juce::Colour(0xff21190e));
            g.drawFittedText(label,r.toNearestInt().reduced(3,0),juce::Justification::centred,1,.55f);
        }
        g.setColour(ToneLabSkin::neutral());g.drawRoundedRectangle(r,radius,1.2f);
    }
    void paint(juce::Graphics& g)override {drawMeter(g,getLocalBounds().toFloat(),shown);}
private:
    void timerCallback()override
    {
        const double value=smoother.processSample(0,meter.getLoadAsProportion());
        const double next=std::round(juce::jlimit(0.0,1.0,std::isfinite(value)?value:0.0)*100.0)/100.0;
        if(next!=shown){shown=next;repaint();}
    }
    const juce::AudioProcessLoadMeasurer& meter;juce::dsp::BallisticsFilter<double> smoother;double shown=0.0;
};
class BYOD;
class ToolBar : public Component
{
public:
    ToolBar (BYOD& plugin, chowdsp::HostContextProvider& hostContextProvider);

    void paint (Graphics& g) override;
    void resized() override;
    PresetsComp& movePresetSelectorTo(Component& destination);
    void setLevelMeters(Component* in,Component* out){globalParamControls.setLevelMeters(in,out);resized();}
    std::function<void()> onResetTone;

private:
    UndoRedoComponent undoRedoComp;
    GlobalParamControls globalParamControls;

    SettingsButton settingsButton;
    ToneLabLoadMeter cpuMeter;

    PresetsComp presetsComp;
    juce::TextButton resetTone;
    bool footerSelector=false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToolBar)
};
