#pragma once
#include <pch.h>
#include "live/RealtimeAnalyzerTap.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/LookAndFeels.h"
#include "gui/utils/ToneLabHardwareSkin.h"
namespace ToneLabAnalysis
{
class Spectrum
{
public:
    static constexpr int bands=24;
    std::array<float,bands> db{};
    float peakFrequency=0;
    void update(const RealtimeAnalyzerTap::Frame& frame)
    {
        data.fill(0);
        constexpr int n=RealtimeAnalyzerTap::frameSize;
        for(int i=0;i<n;++i)
        {
            const auto sample=frame.samples[size_t(i)];
            data[size_t(i)]=(std::isfinite(sample)?sample:0.f)*(.5f-.5f*std::cos(juce::MathConstants<float>::twoPi*float(i)/float(n-1)));
        }
        fft.performFrequencyOnlyForwardTransform(data.data());
        const auto resolution=float(frame.sampleRate)/float(n);
        if(!(resolution>0)){db.fill(-90.f);peakFrequency=0;return;}
        int peak=1;for(int i=2;i<n/2;++i)if(data[size_t(i)]>data[size_t(peak)])peak=i;
        peakFrequency=float(peak)*resolution;
        for(int b=0;b<bands;++b)
        {
            const auto lo=50.f*std::pow(240.f,float(b)/bands);
            const auto hi=50.f*std::pow(240.f,float(b+1)/bands);
            int from=juce::jlimit(1,n/2-1,int(std::floor(lo/resolution)));
            int to=juce::jlimit(from,n/2-1,int(std::ceil(hi/resolution)));
            float magnitude=0;for(int i=from;i<=to;++i)magnitude=std::max(magnitude,data[size_t(i)]);
            db[size_t(b)]=juce::jlimit(-90.f,0.f,20.f*std::log10(std::max(magnitude/(float(n)*.25f),1.e-9f)));
        }
    }
private:
    juce::dsp::FFT fft{RealtimeAnalyzerTap::order};
    std::array<float,2*RealtimeAnalyzerTap::frameSize> data{};
};
}

class SignalAnalyzerPanel final : public juce::Component, private juce::Timer
{
    static juce::String jp(const char* s){return juce::String::fromUTF8(s);}
public:
    explicit SignalAnalyzerPanel(RealtimeAnalyzerTap& t):tap(t)
    {
        setLookAndFeel(&look);
        input.setComponentID("analyzer-input");output.setComponentID("analyzer-output");view.setComponentID("analyzer-view");
        for(auto* b:{&input,&output,&view})
        {
            b->setColour(juce::TextButton::buttonColourId,juce::Colour(0xff333331));
            b->setColour(juce::TextButton::buttonOnColourId,ToneLabSkin::amber());
            b->setColour(juce::TextButton::textColourOffId,ToneLabSkin::ivory());
            b->setColour(juce::TextButton::textColourOnId,ToneLabSkin::ivory());
        }
        input.setButtonText(jp("入力 L"));output.setButtonText(jp("処理後 L"));view.setButtonText(jp("波形へ"));
        for(auto* b:{&input,&output,&view}){b->setWantsKeyboardFocus(false);b->setMouseClickGrabsKeyboardFocus(false);addAndMakeVisible(b);}
        input.onClick=[this]{select(RealtimeAnalyzerTap::Input);};
        output.onClick=[this]{select(RealtimeAnalyzerTap::Output);};
        view.onClick=[this]{waveform=!waveform;view.setToggleState(waveform,juce::dontSendNotification);view.setButtonText(waveform?jp("周波数へ"):jp("波形へ"));repaint();};
        setEnabledAnalysis(false);
    }
    ~SignalAnalyzerPanel() override { setEnabledAnalysis(false);setLookAndFeel(nullptr); }
    void setEnabledAnalysis(bool enabled)
    {
        active=enabled;setVisible(active);haveFrame=false;
        if(active){select(selected);startTimerHz(20);}
        else{stopTimer();tap.setSource(RealtimeAnalyzerTap::Off);}
    }
    bool isActive()const noexcept{return active;}
    void resized()override
    {
        auto bar=getLocalBounds().reduced(5).removeFromTop(28);
        input.setBounds(bar.removeFromLeft(90).reduced(2));output.setBounds(bar.removeFromLeft(90).reduced(2));view.setBounds(bar.removeFromLeft(90).reduced(2));
    }
    void paint(juce::Graphics& g)override
    {
        g.fillAll(juce::Colour(0xff11110f));
        auto a=getLocalBounds().reduced(8);auto header=a.removeFromTop(28);
        g.setFont(ToneLabUi::font(13.f));g.setColour(juce::Colours::white);
        g.drawFittedText(jp("ギターのみ・クリック／伴奏なし"),header.withTrimmedLeft(270),juce::Justification::centredRight,1);
        // Larger standalone display: reserve axes and draw calibrated dBFS grid.
        auto plot=a.withTrimmedBottom(26).withTrimmedLeft(48).withTrimmedRight(14).toFloat();
        g.setColour(juce::Colour(0xff555047));g.drawRect(plot,1.f);
        g.setFont(ToneLabUi::font(12.f));
        if(!waveform)
        {
            for(int db : {-90,-60,-30,0})
            {
                const float y=plot.getBottom()-plot.getHeight()*float(db+90)/90.f;
                g.setColour(juce::Colour(0xff37342e));g.drawHorizontalLine(juce::roundToInt(y),plot.getX(),plot.getRight());
                g.setColour(juce::Colours::lightgrey);g.drawText(juce::String(db),juce::Rectangle<int>(4,juce::roundToInt(y)-9,48,18),juce::Justification::centredRight);
            }
        }
        else
        {
            g.setColour(juce::Colour(0xff555047));g.drawHorizontalLine(juce::roundToInt(plot.getCentreY()),plot.getX(),plot.getRight());
            g.setColour(juce::Colours::lightgrey);
            for(float level:{-1.f,0.f,1.f})
                g.drawText(juce::String(level,1),juce::Rectangle<int>(4,juce::roundToInt(plot.getCentreY()-level*plot.getHeight()*.48f)-9,48,18),juce::Justification::centredRight);
        }
        if(!haveFrame){g.setColour(juce::Colours::lightgrey);g.drawFittedText(jp("信号待ち"),plot.toNearestInt(),juce::Justification::centred,1);return;}
        g.setColour(juce::Colour(0xffd8b77f));
        if(waveform)
        {
            juce::Path line;auto centre=plot.getCentreY();
            for(int i=0;i<RealtimeAnalyzerTap::frameSize;++i)
            {
                float v=frame.samples[size_t(i)];if(!std::isfinite(v))v=0;
                auto x=plot.getX()+plot.getWidth()*float(i)/float(RealtimeAnalyzerTap::frameSize-1);
                auto y=centre-juce::jlimit(-1.f,1.f,v)*plot.getHeight()*.48f;
                if(i==0)line.startNewSubPath(x,y);else line.lineTo(x,y);
            }
            g.strokePath(line,juce::PathStrokeType(1.4f));
            g.setColour(juce::Colours::lightgrey);g.drawFittedText(jp("振幅 ±1.0"),a.removeFromBottom(18),juce::Justification::centredLeft,1);
        }
        else
        {
            const auto w=plot.getWidth()/float(ToneLabAnalysis::Spectrum::bands);
            for(int b=0;b<ToneLabAnalysis::Spectrum::bands;++b)
            {
                const auto h=plot.getHeight()*juce::jlimit(0.f,1.f,(spectrum.db[size_t(b)]+90.f)/90.f);
                g.fillRoundedRectangle(plot.getX()+w*b+1.f,plot.getBottom()-h,juce::jmax(1.f,w-2.f),h,1.f);
            }
            g.setColour(juce::Colours::lightgrey);g.setFont(ToneLabUi::font(12.f));
            const std::array<float,5> hz{50.f,250.f,1000.f,4000.f,12000.f};
            const std::array<const char*,5> labels{"50 Hz","250 Hz","1 kHz","4 kHz","12 kHz"};
            for(size_t i=0;i<hz.size();++i)
            {
                const float x=plot.getX()+plot.getWidth()*std::log(hz[i]/50.f)/std::log(240.f);
                const auto labelX=juce::jlimit(0,juce::jmax(0,getWidth()-68),juce::roundToInt(x)-34);
                g.drawFittedText(labels[i],juce::Rectangle<int>(labelX,juce::roundToInt(plot.getBottom())+3,68,21),juce::Justification::centred,1);
            }

        }
    }
private:
    void select(RealtimeAnalyzerTap::Source s)
    {
        selected=s;haveFrame=false;tap.setSource(active?s:RealtimeAnalyzerTap::Off);
        input.setToggleState(s==RealtimeAnalyzerTap::Input,juce::dontSendNotification);
        output.setToggleState(s==RealtimeAnalyzerTap::Output,juce::dontSendNotification);repaint();
    }
    void timerCallback()override
    {
        if(tap.takeLatest(frame)){haveFrame=true;if(!waveform)spectrum.update(frame);repaint();}
    }
    RealtimeAnalyzerTap& tap;RealtimeAnalyzerTap::Frame frame;ToneLabAnalysis::Spectrum spectrum;
    ByodLNF look;
    juce::TextButton input,output,view;RealtimeAnalyzerTap::Source selected=RealtimeAnalyzerTap::Output;
    bool active=false,waveform=false,haveFrame=false;
};
