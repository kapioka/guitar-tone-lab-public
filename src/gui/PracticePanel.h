#pragma once
#include <pch.h>
#include <thread>
#include "BYOD.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/LookAndFeels.h"
#include "gui/utils/ToneLabRecessedControl.h"
#include "PracticeFiles.h"

namespace ToneLabPractice {
inline juce::String jp(const char* s){return juce::String::fromUTF8(s);}

inline juce::Colour background(){return juce::Colour(0xff11110f);}
inline juce::Colour card(){return juce::Colour(0xff282622);}
inline juce::Colour text(){return juce::Colour(0xffefe8dc);}
inline juce::Colour mutedText(){return juce::Colour(0xffbdb8ae);}
inline juce::Colour amber(){return juce::Colour(0xffd8b77f);}
inline juce::Colour green(){return juce::Colour(0xffd1b68a);}
inline juce::Colour recordColour(){return juce::Colour(0xffdc776b);}
inline juce::Colour prepareColour(){return juce::Colour(0xff83bd8b);}

class PracticeLook final : public ByodLNF {
public:
    PracticeLook(){
        setColour(juce::TextButton::buttonColourId,juce::Colour(0xff333331));
        setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xff66523b));
        setColour(juce::TextButton::textColourOffId,text());
        setColour(juce::TextButton::textColourOnId,juce::Colours::white);
        setColour(juce::ComboBox::backgroundColourId,juce::Colour(0xff1c1b18));
        setColour(juce::ComboBox::outlineColourId,juce::Colour(0xff514b41));
        setColour(juce::ComboBox::textColourId,text());
        setColour(juce::Label::textColourId,text());
        setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xff191815));
        setColour(juce::Slider::textBoxTextColourId,text());
        setColour(juce::Slider::textBoxOutlineColourId,juce::Colour(0xff514b41));
        setColour(juce::Slider::trackColourId,amber());
        setColour(juce::Slider::thumbColourId,juce::Colour(0xffe9dcc6));
        setColour(juce::PopupMenu::backgroundColourId,card());
        setColour(juce::PopupMenu::textColourId,text());
        setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff51453a));
        setColour(juce::PopupMenu::highlightedTextColourId,text());
    }
    juce::Font getTextButtonFont(juce::TextButton&,int height) override
        {return ToneLabUi::font(juce::jlimit(13.f,16.f,float(height)*.62f),true);}
    juce::Font getComboBoxFont(juce::ComboBox&) override{return ToneLabUi::font(15.f);}
    juce::Font getPopupMenuFont() override{return ToneLabUi::font(15.f);}
    juce::Font getLabelFont(juce::Label& label) override{
        if(dynamic_cast<juce::Slider*>(label.getParentComponent())!=nullptr)return ToneLabUi::font(15.f);
        return juce::LookAndFeel_V4::getLabelFont(label);
    }
    juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider) override{
        if(!slider.isHorizontal()) return juce::LookAndFeel_V4::getSliderLayout(slider);
        auto area=slider.getLocalBounds();
        juce::Slider::SliderLayout result;
        const auto boxWidth=juce::jmin(80,area.getWidth()/2);
        result.textBoxBounds=area.removeFromRight(boxWidth).withSizeKeepingCentre(boxWidth,juce::jmin(28,slider.getHeight()));
        result.sliderBounds=area.reduced(7,2);
        return result;
    }
};

inline juce::String practiceStatus(const Engine& engine,bool armed){
    auto status=engine.isRecording()?jp("録音中"):engine.isRunning()?jp("再生中"):jp("停止");
    const auto loop=engine.loopProgress();
    if(engine.isRunning()&&engine.preparationProgress().active)status=jp("準備中");
    if(loop.active&&engine.isRunning())status=(loop.preparing?jp("準備中"):jp("録音中"))+jp(" / テイク ")+juce::String(loop.pass);
    if(engine.isCountIn()&&engine.isRunning())status=jp("録音まであと ")+juce::String(engine.countInBeatsRemaining())+jp(" 拍");
    if(engine.hasFault())status=jp("録音中断・確認");
    if(engine.isFileBusy())status=jp("ファイル処理中");
    return status+"  |  "+juce::String(engine.seconds(),1)+jp(" 秒  |  ")+juce::String(int(engine.clipCount()))+
        jp(" トラック  |  クリック ")+(engine.clickEnabled()?"ON":"OFF")+jp("  |  出力 ")+(armed?"ON":"OFF");
}
inline juce::Colour practiceStatusColour(const Engine& engine,bool armed){
    if(engine.isCountIn()&&engine.isRunning())return amber();
    if(engine.isRunning()&&engine.preparationProgress().active)return prepareColour();
    return engine.hasFault()||engine.isRecording()?recordColour():
        engine.isRunning()?green():armed?mutedText():amber();
}
class WavePreview : public juce::Component {
public:
    void setClip(const Clip* c) {
        live=false;counting=false;looping=false;peaks.fill(0);hasClip=c!=nullptr&&c->size()>0;if(hasClip)
            for(size_t col=0;col<peaks.size();++col){
                const size_t first=col*c->size()/peaks.size(),last=std::min(c->size(),std::max(first+1,(col+1)*c->size()/peaks.size()));
                // Bound work while choosing a long take.
                const auto stride=std::max<size_t>(1,(last-first)/256);
                for(auto i=first;i<last;i+=stride)peaks[col]=std::max({peaks[col],std::abs(c->left[i]),std::abs(c->right[i])});
            }
        repaint();
    }
    void setRecording(const Engine& engine){
        live=true;counting=engine.isCountIn();remaining=engine.countInBeatsRemaining();
        elapsed=engine.recordedSeconds();horizon=std::max(10.,std::ceil((elapsed+0.1)/10.)*10.);
        peaks.fill(0);
        const auto loop=engine.loopProgress();const auto prep=engine.preparationProgress();
        looping=loop.active;preparing=prep.active;prepSeconds=prep.duration;pass=loop.pass;
        if(!looping&&preparing){elapsed=prep.elapsed;horizon=prep.duration;repaint();return;}
        if(looping){
            const auto totalCaptured=elapsed;
            horizon=loop.preparation+loop.duration;elapsed=loop.elapsed;
            const auto takeOffset=double(pass-1)*loop.duration;
            const auto captured=std::clamp(totalCaptured-takeOffset,0.,loop.duration);
            if(captured>0){
                const auto first=std::min(Engine::waveBins,size_t(std::floor(takeOffset*10.)));
                const auto last=std::min(Engine::waveBins,size_t(std::ceil((takeOffset+captured)*10.)));
                for(size_t i=first;i<last;++i){
                    const auto t=prepSeconds+std::max(0.,double(i)/10.-takeOffset);
                    auto col=std::min(peaks.size()-1,size_t(t/horizon*peaks.size()));
                    peaks[col]=std::max(peaks[col],engine.recordingPeak(i));
                }
            }
            repaint();return;
        }
        const auto bins=std::min(Engine::waveBins,size_t(std::ceil(elapsed*10.)));
        for(size_t i=0;i<bins;++i){
            auto col=std::min(peaks.size()-1,size_t(i*peaks.size()/(horizon*10.)));
            peaks[col]=std::max(peaks[col],engine.recordingPeak(i));
        }
        repaint();
    }
    void paint(juce::Graphics& g)override{
        g.fillAll(juce::Colour(0xff191815));
        const auto area=getLocalBounds().toFloat().reduced(6.f);const auto mid=area.getCentreY();
        g.setColour(juce::Colour(0xff4c4943));g.drawHorizontalLine(int(mid),area.getX(),area.getRight());
        if(live&&counting){
            g.setColour(amber());g.setFont(ToneLabUi::font(24.f,true));
            g.drawFittedText(jp("録音開始まで  ")+juce::String(remaining)+jp(" 拍"),getLocalBounds().reduced(5),juce::Justification::centred,1);return;
        }
        if(live&&!looping&&preparing){
            auto waveArea=area;auto label=waveArea.removeFromTop(23.f);
            const auto ratio=float(std::clamp(elapsed/std::max(.001,horizon),0.,1.));
            g.setColour(prepareColour());g.setFont(ToneLabUi::font(14.f,true));
            g.drawText(jp("● 準備中（録音しない）  ")+juce::String(elapsed,1)+"/"+juce::String(horizon,1)+" s",label,juce::Justification::centredLeft);
            g.setColour(prepareColour().withAlpha(.18f));g.fillRect(waveArea.withWidth(waveArea.getWidth()*ratio));
            g.setColour(prepareColour());g.fillRect(waveArea.getX(),waveArea.getCentreY()-1.5f,waveArea.getWidth()*ratio,3.f);
            g.fillRect(waveArea.getX()+waveArea.getWidth()*ratio,waveArea.getY(),2.f,waveArea.getHeight());
            return;
        }
        if(live&&looping){
            auto waveArea=area;auto label=waveArea.removeFromTop(23.f);
            auto scale=waveArea.removeFromBottom(19.f);
            const auto centre=waveArea.getCentreY();
            const auto stageColour=preparing?prepareColour():recordColour();
            g.setColour(stageColour);g.setFont(ToneLabUi::font(14.f,true));
            const auto stageElapsed=preparing?elapsed:std::max(0.,elapsed-prepSeconds);
            const auto stageTotal=preparing?prepSeconds:horizon-prepSeconds;
            g.drawFittedText((preparing?jp("● 準備中（録音しない）"):jp("● 録音中"))+
                "  "+juce::String(stageElapsed,1)+"/"+juce::String(stageTotal,1)+" s  |  "+jp("テイク ")+juce::String(pass),
                label.toNearestInt(),juce::Justification::centredLeft,1);
            const auto split=float(std::clamp(prepSeconds/horizon,0.,1.));
            const auto progress=float(std::clamp(elapsed/horizon,0.,1.));
            const auto start=waveArea.getX(),width=waveArea.getWidth();
            g.setColour(juce::Colour(0xff514b41));g.drawHorizontalLine(int(centre),start,waveArea.getRight());
            const auto greenEnd=std::min(progress,split);
            g.setColour(prepareColour().withAlpha(.18f));g.fillRect(waveArea.withWidth(width*greenEnd));
            g.setColour(prepareColour());g.fillRect(start,centre-1.5f,width*greenEnd,3.f);
            if(progress>split){
                g.setColour(recordColour().withAlpha(.12f));
                g.fillRect(start+width*split,waveArea.getY(),width*(progress-split),waveArea.getHeight());
                g.setColour(recordColour());
                for(size_t i=0;i<peaks.size();++i){
                    const auto x=start+float(i)*width/float(peaks.size());
                    if(x<start+split*width)continue;
                    if(x>start+progress*width)break;
                    const auto h=std::clamp(peaks[i],0.f,1.f)*waveArea.getHeight()*.45f;
                    g.drawVerticalLine(int(x),centre-h,centre+h);
                }
            }
            if(split>0){g.setColour(mutedText().withAlpha(.6f));g.drawVerticalLine(int(start+split*width),waveArea.getY(),waveArea.getBottom());}
            g.setColour(stageColour);g.fillRect(start+progress*width,waveArea.getY(),2.f,waveArea.getHeight());
            g.setFont(ToneLabUi::font(12.f));g.setColour(prepareColour());
            g.drawFittedText(jp("準備"),scale.withWidth(width*split).toNearestInt(),juce::Justification::centred,1);
            g.setColour(recordColour());g.drawFittedText(jp("録音"),scale.withTrimmedLeft(width*split).toNearestInt(),juce::Justification::centred,1);
            return;
        }
        if(live){
            auto waveArea=area;auto label=waveArea.removeFromTop(23.f);
            auto scale=waveArea.removeFromBottom(19.f);
            const auto centre=waveArea.getCentreY();
            g.setColour(recordColour());g.setFont(ToneLabUi::font(14.f,true));
            g.drawText(jp("● 録音中  ")+juce::String(elapsed,1)+" s",label,juce::Justification::centredLeft);
            g.setColour(juce::Colour(0xff514b41));g.drawHorizontalLine(int(centre),waveArea.getX(),waveArea.getRight());
            const auto progress=float(std::clamp(elapsed/horizon,0.,1.));
            g.setColour(recordColour().withAlpha(.11f));g.fillRect(waveArea.withWidth(waveArea.getWidth()*progress));
            g.setColour(recordColour());
            for(size_t i=0;i<peaks.size();++i){
                const auto x=waveArea.getX()+float(i)*waveArea.getWidth()/float(peaks.size());
                if(x>waveArea.getX()+progress*waveArea.getWidth())break;
                const auto h=std::clamp(peaks[i],0.f,1.f)*waveArea.getHeight()*.45f;
                g.drawVerticalLine(int(x),centre-h,centre+h);
            }
            g.setColour(amber());const auto x=waveArea.getX()+progress*waveArea.getWidth();
            g.fillRect(x,waveArea.getY(),2.f,waveArea.getHeight());
            g.setFont(ToneLabUi::font(12.f));g.setColour(mutedText());
            g.drawText("0 s",scale,juce::Justification::centredLeft);
            g.drawText(juce::String(horizon,0)+" s",scale,juce::Justification::centredRight);
            return;
        }
        if(!hasClip){
            g.setColour(mutedText());g.setFont(ToneLabUi::font(15.f));g.drawFittedText(jp("トラックを選ぶと波形が表示されます"),getLocalBounds().reduced(5),juce::Justification::centred,1);return;
        }
        g.setColour(green());
        for(size_t col=0;col<peaks.size();++col){
            const auto x=area.getX()+float(col)*area.getWidth()/float(peaks.size());
            const auto h=std::clamp(peaks[col],0.f,1.f)*area.getHeight()*.45f;
            g.drawVerticalLine(int(x),mid-h,mid+h);
        }
    }
private:std::array<float,256> peaks{};bool hasClip=false,live=false,counting=false,looping=false,preparing=false;int remaining=0,pass=1;double elapsed=0,horizon=10,prepSeconds=0;
};

class BarStepButton final : public juce::Button {
public:
    explicit BarStepButton(bool up):juce::Button(up?jp("増やす"):jp("減らす")),upward(up){
        setMouseClickGrabsKeyboardFocus(false);
        setTriggeredOnMouseDown(true);setRepeatSpeed(350,110,75);
    }
    void paintButton(juce::Graphics& g,bool over,bool down) override{
        auto r=getLocalBounds().toFloat().reduced(.5f);
        g.setColour(!isEnabled()?juce::Colour(0xff25231f):down?juce::Colour(0xff66523b):over?juce::Colour(0xff51483b):juce::Colour(0xff33312d));
        g.fillRoundedRectangle(r,3.f);g.setColour(juce::Colour(0xff61564a));g.drawRoundedRectangle(r,3.f,.8f);
        auto x=r.getCentreX(),y=r.getCentreY();const auto h=std::min(3.5f,r.getHeight()*.31f);
        juce::Path arrow;arrow.startNewSubPath(x,y+(upward?-h:h));arrow.lineTo(x-4.5f,y+(upward?h:-h));arrow.lineTo(x+4.5f,y+(upward?h:-h));arrow.closeSubPath();
        g.setColour(isEnabled()?amber():mutedText().withAlpha(.35f));g.fillPath(arrow);
    }
private:bool upward;
};

class DetailPanel final : public juce::Component,private juce::Timer,private juce::ListBoxModel {
public:
    explicit DetailPanel(BYOD& p):plugin(p),engine(p.getPracticeEngine()){
        setLookAndFeel(&look);
        auto addButton=[this](juce::TextButton& b,const char* title,std::function<void()> f){
            b.setButtonText(jp(title));b.setMouseClickGrabsKeyboardFocus(false);b.onClick=std::move(f);addAndMakeVisible(b);
        };
        auto addLabel=[this](juce::Label& l,const char* title,float size=15.f,bool bold=false){
            l.setText(jp(title),juce::dontSendNotification);l.setFont(ToneLabUi::font(size,bold));
            l.setColour(juce::Label::textColourId,text());addAndMakeVisible(l);
        };
        auto setupSlider=[this](juce::Slider& s,double min,double max,double interval,double v){
            s.setSliderStyle(juce::Slider::LinearHorizontal);s.setTextBoxStyle(juce::Slider::TextBoxRight,false,76,26);
            s.setRange(min,max,interval);s.setValue(v,juce::dontSendNotification);addAndMakeVisible(s);
        };
        addLabel(heading,"練習・録音",23.f,true);addLabel(status,"",16.f,true);
        addLabel(summary,"録音は保存するまでメモリ内です（1テイク最大10分・容量制限あり）。",14.f);
        summary.setColour(juce::Label::textColourId,mutedText());
        addLabel(transportHeading,"演奏・録音",18.f,true);addLabel(metroHeading,"メトロノーム",18.f,true);
        addLabel(tracksHeading,"トラック一覧・調整",18.f,true);addLabel(filesHeading,"保存・読み込み・WAV書き出し",18.f,true);
        for(auto* label:{&transportHeading,&metroHeading,&tracksHeading,&filesHeading})
            label->setColour(juce::Label::textColourId,amber());
        addLabel(positionLabel,"録音開始小節");addLabel(loopLabel,"くり返す小節数");
        addLabel(tempoLabel,"BPM");addLabel(clickVolumeLabel,"クリック音量");
        addLabel(soundLabel,"クリック音",14.f);addLabel(meterLabel,"拍子",14.f);
        addLabel(gainLabel,"音量");addLabel(panLabel,"左右");
        addLabel(selectedTitle,"選択トラックなし",15.f,true);
        addLabel(trackEmpty,"録音または伴奏WAV追加で\nここにトラックが並びます。",15.f);
        trackEmpty.setJustificationType(juce::Justification::centred);trackEmpty.setColour(juce::Label::textColourId,mutedText());
        trackEmpty.setInterceptsMouseClicks(false,false);
        addLabel(notice,"録音開始小節の手前は準備（録音なし）。BPM・拍子を変えても既存録音は伸縮しません。",14.f);
        notice.setColour(juce::Label::textColourId,amber());
        const auto cfg=engine.getSettings();
        setupSlider(position,1,1+std::floor(600./barSeconds(cfg)),1,barAtSeconds(engine.seconds(),cfg));
        setupSlider(loopDuration,1,std::max(1.,std::floor(300./barSeconds(cfg))),1,4);
        position.setNumDecimalPlacesToDisplay(0);loopDuration.setNumDecimalPlacesToDisplay(0);
        setupSlider(tempo,30,300,1,cfg.bpm);
        setupSlider(clickVolume,0,100,1,engine.getClickGain()/.45*100);clickVolume.setTextValueSuffix("%");
        setupSlider(gain,0,200,1,100);gain.setTextValueSuffix("%");
        setupSlider(pan,-100,100,1,0);
        position.setTextValueSuffix(jp(" 小節目"));loopDuration.setTextValueSuffix(jp(" 小節"));
        position.setTooltip(jp("通常・繰り返し録音とも曲頭から準備し、指定小節から録音。1小節目ならそのまま開始。"));
        loopDuration.setTooltip(jp("開始小節から指定した小節数を繰り返します。"));
        clickVolume.setTooltip(jp("クリックのみの音量。録音には入りません。"));
        tempo.setTooltip(jp("1分あたりの拍数（6/8では8分音符）"));
        pan.setTooltip(jp("左 -100 / 中央 0 / 右 +100"));
        const char* styles[]{"電子ビープ","ウッドブロック","カウベル風","ハイハット","バスドラ＋スネア"};
        for(int i=0;i<5;++i)clickSound.addItem(jp(styles[i]),i+1);
        for(auto m:{2,3,4,5,6,7,8})meter.addItem(juce::String(m)+(m==6?"/8":"/4"),m);
        clickSound.setSelectedId(cfg.style+1,juce::dontSendNotification);meter.setSelectedId(cfg.beats,juce::dontSendNotification);
        for(auto* box:{&clickSound,&meter})addAndMakeVisible(*box);
        track.setModel(this);track.setRowHeight(31);track.setMultipleSelectionEnabled(false);
        track.setColour(juce::ListBox::backgroundColourId,juce::Colour(0xff191815));
        track.setOutlineThickness(1);track.setColour(juce::ListBox::outlineColourId,juce::Colour(0xff4c4943));
        addAndMakeVisible(track);trackEmpty.toFront(false);
        auto addStepper=[this](BarStepButton& b,juce::Slider& slider,int direction,const char* name,const char* id){
            b.setName(jp(name));b.setTooltip(jp(name));b.setComponentID(id);
            b.onClick=[this,&slider,direction]{
                if(engine.isRunning()||engine.isRecording()||engine.isFileBusy())return;
                slider.setValue(juce::jlimit(slider.getMinimum(),slider.getMaximum(),slider.getValue()+direction),juce::sendNotificationSync);
                refreshSteppers();
            };
            addAndMakeVisible(b);
        };
        addStepper(positionUp,position,1,"開始小節を1増やす","practice-position-up");
        addStepper(positionDown,position,-1,"開始小節を1減らす","practice-position-down");
        addStepper(loopUp,loopDuration,1,"繰り返し小節数を1増やす","practice-loop-up");
        addStepper(loopDown,loopDuration,-1,"繰り返し小節数を1減らす","practice-loop-down");
        position.onValueChange=[this]{engine.seek(selectedStartSeconds());refreshSteppers();};
        loopDuration.onValueChange=[this]{refreshSteppers();};
        auto configure=[this]{
            if(!engine.isRunning()&&!engine.isRecording()&&engine.setSettings({int(tempo.getValue()),meter.getSelectedId(),clickSound.getSelectedId()-1,0})){
                refreshBarGrid();engine.seek(selectedStartSeconds());updateSelected(false);
            }
        };
        tempo.onValueChange=configure;meter.onChange=configure;clickSound.onChange=configure;
        clickVolume.onValueChange=[this]{engine.setClickGain(.45f*float(clickVolume.getValue()/100.));};
        addButton(click,"クリック OFF",[this]{engine.setClick(click.getToggleState());refreshClick();});
        click.setClickingTogglesState(true);click.setTooltip(jp("出力ONでクリックを鳴らす。録音には入りません。"));
        addButton(tap,"タップ BPM",[this]{
            const double now=juce::Time::getMillisecondCounterHiRes();const double d=now-lastTap;
            if(lastTap>0&&d>=200&&d<=2000)tempo.setValue(std::round(60000./d),juce::sendNotificationSync);
            lastTap=now;
        });
        addButton(rec,"録音・重ね録り",[this]{startRecord(false);});
        rec.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff8c3936));
        rec.setTooltip(jp("録音済み音・伴奏を聞きながら新しいトラックに録音"));
        addButton(loopRec,"区間をくり返し録音",[this]{startRecord(true);});
        loopRec.setTooltip(jp("曲頭から準備し、開始小節から指定小節数だけ録音。毎回曲頭に戻り繰り返します。"));
        addButton(play,"再生",[this]{if(plugin.isMonitorArmed()&&!engine.isFileBusy()&&!engine.isRunning()&&!engine.isRecording()){if(selectedStartSeconds()>=mixEnd(engine.getClips(),true)){say("開始小節が録音の範囲外です。小節を選び直してください");return;}if(engine.seek(selectedStartSeconds())&&engine.play()){say("再生中");return;}}say("出力ONと停止状態を確認してください");});
        addButton(stop,"停止",[this]{finish();});
        play.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff333331));
        for(auto* transport:{&rec,&loopRec,&play,&stop})ToneLabSkin::markRaisedControl(*transport);
        addButton(preview,"選択テイク試聴",[this]{const auto i=selected();if(i>=0&&plugin.isMonitorArmed()&&engine.previewTake(size_t(i)))say("選択テイクを試聴中");});
        addButton(adopt,"採用テイクにする",[this]{const auto i=selected();if(i>=0&&engine.adopt(size_t(i))){refreshTracks();say("採用テイクを変更しました（他のテイクは保持）");}});
        auto adjust=[this]{const auto i=selected();if(i>=0)engine.setMix(size_t(i),float(gain.getValue()/100),float(pan.getValue()/100),mute.getToggleState(),solo.getToggleState());};
        addButton(mute,"消音",adjust);addButton(solo,"単独",adjust);
        mute.setClickingTogglesState(true);solo.setClickingTogglesState(true);
        mute.setTooltip(jp("このトラックを消音"));solo.setTooltip(jp("単独再生（複数選択可）"));
        gain.onValueChange=adjust;pan.onValueChange=adjust;
        addButton(loadBgm,"伴奏WAV追加",[this]{choose(0);});
        addButton(saveSessionButton,"録音・設定を保存",[this]{choose(1);});
        saveSessionButton.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff66523b));
        addButton(loadSessionButton,"セッション読込",[this]{choose(2);});
        addButton(exportAll,"伴奏込みWAV",[this]{choose(3);});
        addButton(exportGuitar,"ギターのみWAV",[this]{choose(4);});
        addButton(exportOne,"選択テイクWAV",[this]{choose(5);});
        addButton(newSession,"新規（未保存注意）",[this]{
            if(!engine.isRunning()&&!engine.isRecording())
                juce::AlertWindow::showOkCancelBox(juce::AlertWindow::WarningIcon,jp("新規セッション"),jp("メモリ内の録音を空にします。未保存の録音は失われます。保存済みWAVは削除しません。続けますか？"),jp("新規"),jp("中止"),this,
                    juce::ModalCallbackFunction::create([safe=juce::Component::SafePointer<DetailPanel>(this)](int ok){if(ok&&safe!=nullptr&&safe->engine.clearSession()){safe->position.setValue(1,juce::dontSendNotification);safe->refreshTracks();safe->say("新規セッション");}}));
        });
        addButton(deleteSelected,"選択削除",[this]{confirmDelete(false);});
        addButton(deleteAll,"一括削除",[this]{confirmDelete(true);});
        deleteSelected.setTooltip(jp("選択中のトラックだけを現在のセッションから削除"));
        deleteAll.setTooltip(jp("現在のセッションの全トラックを削除。保存済みファイルは残ります"));
        addAndMakeVisible(wave);
        for(auto [component,id]:std::initializer_list<std::pair<juce::Component*,const char*>>{
            {&rec,"practice-record"},{&loopRec,"practice-loop-record"},{&play,"practice-play"},{&stop,"practice-stop"},
            {&click,"practice-click"},{&tempo,"practice-tempo"},{&tap,"practice-tap"},{&clickVolume,"practice-click-volume"},
            {&clickSound,"practice-click-style"},{&meter,"practice-meter"},
            {&position,"practice-position"},{&loopDuration,"practice-loop-duration"},
            {&track,"practice-track-list"},{&deleteSelected,"practice-delete-selected"},{&deleteAll,"practice-delete-all"},{&wave,"practice-wave"},{&gain,"practice-gain"},{&pan,"practice-pan"},
            {&mute,"practice-mute"},{&solo,"practice-solo"},{&preview,"practice-preview"},{&adopt,"practice-adopt"},
            {&loadBgm,"practice-backing"},{&saveSessionButton,"practice-save"},{&loadSessionButton,"practice-load"},
            {&newSession,"practice-new"},{&exportAll,"practice-export-all"},{&exportGuitar,"practice-export-guitar"},
            {&exportOne,"practice-export-one"},{&status,"practice-window-status"},{&notice,"practice-notice"}})
            component->setComponentID(id);
        refreshTracks();refreshClick();timerCallback();startTimerHz(20);
    }
    ~DetailPanel()override{
        stopTimer();track.setModel(nullptr);
        if(worker.joinable()){worker.request_stop();worker.join();engine.endFileWork();}
        setLookAndFeel(nullptr);
    }
    void resized()override{
        auto a=getLocalBounds().reduced(13);
        auto header=a.removeFromTop(48);
        heading.setBounds(header.removeFromLeft(180));status.setBounds(header.removeFromTop(25));summary.setBounds(header);
        notice.setBounds(a.removeFromBottom(42));
        a.removeFromTop(7);a.removeFromBottom(5);
        auto top=a.removeFromTop(180);
        transportCard=top.removeFromLeft((top.getWidth()-8)/2);top.removeFromLeft(8);metroCard=top;
        a.removeFromTop(8);filesCard=a.removeFromBottom(103);a.removeFromBottom(8);tracksCard=a;

        auto equalButtons=[](juce::Rectangle<int> row,std::initializer_list<juce::Component*> buttons){
            int left=int(buttons.size());
            for(auto* b:buttons)b->setBounds(row.removeFromLeft(row.getWidth()/left--).reduced(3,2));
        };
        auto fitField=[](juce::Rectangle<int> row,juce::Component& label,juce::Component& control,int labelWidth){
            label.setBounds(row.removeFromLeft(labelWidth));control.setBounds(row.reduced(2));
        };
        auto t=transportCard.reduced(10,8);
        transportHeading.setBounds(t.removeFromTop(24));
        equalButtons(t.removeFromTop(40),{&rec,&loopRec});
        equalButtons(t.removeFromTop(36),{&play,&stop});
        auto fitBarField=[&](juce::Rectangle<int> row,juce::Component& label,juce::Slider& slider,int labelWidth,BarStepButton& up,BarStepButton& down){
            // Keep the numeric text box and slider exactly as before, only reserve the narrow stepper.
            auto buttons=row.removeFromRight(23).reduced(1,2);
            up.setBounds(buttons.removeFromTop(buttons.getHeight()/2));
            down.setBounds(buttons);
            fitField(row,label,slider,labelWidth);
        };
        fitBarField(t.removeFromTop(31),positionLabel,position,108,positionUp,positionDown);
        fitBarField(t.removeFromTop(31),loopLabel,loopDuration,135,loopUp,loopDown);
        auto m=metroCard.reduced(10,8);
        metroHeading.setBounds(m.removeFromTop(24));
        auto row=m.removeFromTop(36);click.setBounds(row.removeFromLeft(121).reduced(2));tap.setBounds(row.removeFromRight(75).reduced(2));
        fitField(row,tempoLabel,tempo,42);
        fitField(m.removeFromTop(33),clickVolumeLabel,clickVolume,115);
        auto config=m.removeFromTop(61);
        auto soundCol=config.removeFromLeft(config.getWidth()*58/100);
        auto meterCol=config;
        soundLabel.setBounds(soundCol.removeFromTop(19));clickSound.setBounds(soundCol.removeFromTop(31).reduced(2));
        meterLabel.setBounds(meterCol.removeFromTop(19));meter.setBounds(meterCol.removeFromTop(31).reduced(2));


        auto k=tracksCard.reduced(10,8);
        auto trackHeader=k.removeFromTop(32);
        tracksHeading.setBounds(trackHeader.removeFromLeft(116));
        deleteSelected.setBounds(trackHeader.removeFromLeft(90).reduced(3,2));
        deleteAll.setBounds(trackHeader.removeFromLeft(90).reduced(3,2));
        auto list=k.removeFromLeft(k.getWidth()*33/100);
        track.setBounds(list.reduced(1));trackEmpty.setBounds(list.reduced(8));k.removeFromLeft(9);
        selectedTitle.setBounds(k.removeFromTop(23));
        auto actions=k.removeFromBottom(35);equalButtons(actions,{&preview,&adopt});
        auto mix=k.removeFromBottom(33);
        solo.setBounds(mix.removeFromRight(52).reduced(2));mute.setBounds(mix.removeFromRight(54).reduced(2));
        auto gainRow=mix.removeFromLeft(mix.getWidth()/2);
        fitField(gainRow,gainLabel,gain,39);fitField(mix,panLabel,pan,39);
        wave.setBounds(k.reduced(2));

        auto f=filesCard.reduced(10,6);filesHeading.setBounds(f.removeFromTop(22));
        equalButtons(f.removeFromTop(35),{&loadBgm,&saveSessionButton,&loadSessionButton,&newSession});
        equalButtons(f.removeFromTop(35),{&exportAll,&exportGuitar,&exportOne});
    }
    void paint(juce::Graphics& g)override{
        g.fillAll(background());
        for(auto r:{transportCard,metroCard,tracksCard,filesCard}){
            auto b=r.toFloat().reduced(.5f);g.setColour(card());g.fillRoundedRectangle(b,8.f);
            g.setColour(juce::Colour(0xff47433c));g.drawRoundedRectangle(b,8.f,1.f);
        }
    }
    void refreshTracks(){
        if(engine.isFileBusy()||engine.isRunning()||engine.isRecording())return;
        const int previous=selected();refreshingTracks=true;trackItems.clear();
        const auto& clips=engine.getClips();
        for(const auto& c:clips){
            auto name=juce::String::fromUTF8(c.name.c_str());
            if(c.backing)name=jp("伴奏  ")+name;
            else if(c.group>0)name=(c.adopted?jp("採用  "):jp("候補  "))+name;
            else name=jp("録音  ")+name;
            if(!c.complete)name+=jp("（未完）");
            trackItems.add(name);
        }
        track.updateContent();
        if(!clips.empty())track.selectRow(juce::jlimit(0,int(clips.size())-1,previous<0?int(clips.size())-1:previous));
        else track.deselectAllRows();
        refreshingTracks=false;trackEmpty.setVisible(clips.empty());updateSelected(false);knownCount=int(clips.size());
    }
private:
    int getNumRows()override{return trackItems.size();}
    void paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selectedRow)override{
        if(row<0||row>=trackItems.size())return;
        if(selectedRow){g.setColour(juce::Colour(0xff594832));g.fillRoundedRectangle(2.f,2.f,float(width-4),float(height-4),4.f);}
        else if(row%2!=0){g.setColour(juce::Colour(0xff25231f));g.fillRect(0,0,width,height);}
        g.setColour(text());g.setFont(ToneLabUi::font(15.f,selectedRow));
        g.drawFittedText(trackItems[row],8,0,juce::jmax(1,width-12),height,juce::Justification::centredLeft,1);
    }
    void selectedRowsChanged(int)override{if(!refreshingTracks)updateSelected();}
    int selected()const{return track.getSelectedRow();}
    void refreshClick(){
        click.setToggleState(engine.clickEnabled(),juce::dontSendNotification);
        click.setButtonText(engine.clickEnabled()?jp("クリック ON"):jp("クリック OFF"));
    }
    void say(const char* s){notice.setText(jp(s),juce::dontSendNotification);}
    double selectedStartSeconds()const noexcept{return barStartSeconds(int(position.getValue()),engine.getSettings());}
    double selectedLoopSeconds()const noexcept{return loopDuration.getValue()*barSeconds(engine.getSettings());}
    void refreshSteppers(){
        const bool idle=!engine.isRunning()&&!engine.isRecording()&&!engine.isFileBusy();
        positionUp.setEnabled(idle&&position.getValue()<position.getMaximum());
        positionDown.setEnabled(idle&&position.getValue()>position.getMinimum());
        loopUp.setEnabled(idle&&loopDuration.getValue()<loopDuration.getMaximum());
        loopDown.setEnabled(idle&&loopDuration.getValue()>loopDuration.getMinimum());
    }
    void refreshBarGrid(){
        const auto cfg=engine.getSettings();
        position.setRange(1,1+std::floor(600./barSeconds(cfg)),1);
        loopDuration.setRange(1,std::max(1.,std::floor(300./barSeconds(cfg))),1);
    }
    void startRecord(bool loop){
        if(!plugin.isMonitorArmed()){say("先にメイン画面で出力ONにしてください");return;}
        if(engine.isRunning()||engine.isRecording()||!engine.seek(selectedStartSeconds())){say("停止状態と開始小節を確認してください");return;}
        // The chosen start bar is now the sole lead-in control. Old saved
        // files with separate count-in fields remain readable but never add a hidden wait.
        auto cfg=engine.getSettings();cfg.countIn=0;
        if(!engine.setSettings(cfg)){say("録音設定を確認してください");return;}
        if(engine.record(plugin.getPracticeLatency(),loop?selectedLoopSeconds():0,selectedStartSeconds())){
            say(loop?"準備（録音なし）→録音→曲頭から準備を繰り返します。":"曲頭から開始小節まで準備し、指定小節から録音します。");timerCallback();
        }
        else say("停止状態、空きメモリ、区間長を確認してください");
    }
    void confirmDelete(bool all){
        if(deletePending||engine.isFileBusy()||engine.isRunning()||engine.isRecording())return;
        const int i=selected();const auto n=engine.clipCount();
        if(n==0||(!all&&(i<0||size_t(i)>=n)))return;
        deletePending=true;
        auto message=all?jp("全トラック（伴奏を含む）を削除しますか？"):
            jp("選択トラック「")+trackItems[i]+jp("」を削除しますか？");
        message+=jp("\n未保存の録音は戻せません。\n保存済みファイルは削除しません。");
        juce::AlertWindow::showOkCancelBox(juce::AlertWindow::WarningIcon,jp("トラック削除"),message,jp("削除"),jp("取消"),this,
            juce::ModalCallbackFunction::create([safe=juce::Component::SafePointer<DetailPanel>(this),all,i,n](int ok){
                if(safe==nullptr)return;
                safe->deletePending=false;
                if(ok&&safe->engine.clipCount()==n&&!safe->engine.isRunning()&&!safe->engine.isRecording()&&!safe->engine.isFileBusy()){
                    const bool changed=all?safe->engine.clearSession():safe->engine.removeClip(size_t(i));
                    if(changed){safe->refreshTracks();if(all)safe->position.setValue(1,juce::dontSendNotification);safe->say("削除しました。保存済みファイルは変更していません");}
                }
                safe->timerCallback();
            }));
    }
    void finish(){engine.stop();refreshTracks();say(engine.hasFault()?"録音中断／欠落の可能性。未完表示を確認":"停止。保存するまでメモリ内の録音です");}
    void timerCallback()override{
        const bool running=engine.isRunning(),recording=engine.isRecording(),active=running||recording||engine.isFileBusy();
        if(recording&&!running){finish();return;}
        for(auto* comp:std::initializer_list<juce::Component*>{&tempo,&clickSound,&meter,&tap,&position,&loopDuration,&loadBgm,&saveSessionButton,&loadSessionButton,&exportAll,&exportGuitar,&newSession,&track})comp->setEnabled(!active);
        refreshSteppers();
        // Keep the chosen start bar stable when playback/recording moves the clock.
        if(!active&&knownCount!=int(engine.clipCount()))refreshTracks();
        const auto i=selected();const auto n=engine.clipCount();const auto armed=plugin.isMonitorArmed();
        const bool selection=!active&&i>=0&&size_t(i)<n;
        deleteSelected.setEnabled(selection&&!deletePending);deleteAll.setEnabled(!active&&n>0&&!deletePending);
        if(recording&&running){
            wave.setRecording(engine);
            selectedTitle.setText(engine.isCountIn()?jp("カウントイン中"):engine.preparationProgress().active?jp("準備区間・録音なし"):jp("現在の録音波形"),juce::dontSendNotification);
        }else if(wasActive&&!active){updateSelected(false);}
        rec.setEnabled(!active&&armed);loopRec.setEnabled(!active&&armed);
        play.setEnabled(!active&&armed&&n>0);stop.setEnabled(running||recording);
        preview.setEnabled(selection&&armed);
        for(auto* comp:std::initializer_list<juce::Component*>{&gain,&pan,&mute,&solo,&exportOne})comp->setEnabled(selection);
        adopt.setEnabled(selection&&engine.getClips()[size_t(i)].group>0&&engine.getClips()[size_t(i)].complete&&!engine.getClips()[size_t(i)].adopted);
        saveSessionButton.setEnabled(!active&&n>0);exportAll.setEnabled(!active&&n>0);exportGuitar.setEnabled(!active&&n>0);
        auto currentStatus=practiceStatus(engine,armed);
        if(running&&!engine.isCountIn())currentStatus+=jp("  |  現在 ")+juce::String(barAtSeconds(engine.seconds(),engine.getSettings()))+jp(" 小節目");
        status.setText(currentStatus,juce::dontSendNotification);
        status.setColour(juce::Label::textColourId,practiceStatusColour(engine,armed));
        refreshClick();
        wasActive=active;
    }
    void updateSelected(bool seekToClip=true){
        if(engine.isRunning()||engine.isRecording()||engine.isFileBusy())return;
        const auto i=selected();const auto& clips=engine.getClips();const auto* c=i>=0&&size_t(i)<clips.size()?&clips[size_t(i)]:nullptr;
        wave.setClip(c);
        if(!c){
            selectedTitle.setText(jp("選択トラックなし"),juce::dontSendNotification);
            gain.setValue(100,juce::dontSendNotification);pan.setValue(0,juce::dontSendNotification);
            mute.setToggleState(false,juce::dontSendNotification);solo.setToggleState(false,juce::dontSendNotification);
            return;
        }
        selectedTitle.setText(juce::String::fromUTF8(c->name.c_str())+"  |  "+juce::String(c->startSeconds,2)+
            jp(" 秒から  /  長さ ")+juce::String(c->end()-c->startSeconds,2)+jp(" 秒"),juce::dontSendNotification);
        gain.setValue(c->gain*100,juce::dontSendNotification);pan.setValue(c->pan*100,juce::dontSendNotification);
        mute.setToggleState(c->mute,juce::dontSendNotification);solo.setToggleState(c->solo,juce::dontSendNotification);
        if(seekToClip){position.setValue(barAtSeconds(c->startSeconds,engine.getSettings()),juce::dontSendNotification);engine.seek(selectedStartSeconds());}
    }
    void choose(int op){
        if(engine.isFileBusy()||engine.isRunning()||engine.isRecording())return;
        if(op==2&&engine.clipCount()!=0){say("読込前に保存し、空の新規セッションにしてください");return;}
        const bool directory=op==1;const bool load=op==0||op==2;
        chooser=std::make_shared<juce::FileChooser>(jp(op==0?"伴奏WAVを選択":op==1?"保存先フォルダを選択":op==2?"session.xml を選択":"新しいWAVファイル名"),juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),directory?"":op==2?"*.xml":"*.wav",true,false,getTopLevelComponent());
        const int flags=directory?(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories):
            (juce::FileBrowserComponent::canSelectFiles|(load?juce::FileBrowserComponent::openMode:juce::FileBrowserComponent::saveMode));
        chooser->launchAsync(flags,[safe=juce::Component::SafePointer<DetailPanel>(this),op](const juce::FileChooser& fc){
            if(safe==nullptr)return;
            const auto file=fc.getResult();if(file==juce::File{}||safe->engine.isRunning()||safe->engine.isRecording())return;
            safe->handleFile(op,file);
        });
    }
    struct FileResult {bool ok=false,adjusted=false;Clip clip;std::vector<Clip> incoming;ClickSettings cfg;juce::File folder;};
    void handleFile(int op,juce::File file){
        if(engine.isFileBusy()||engine.isRunning()||engine.isRecording())return;
        if(op>=3){file=file.withFileExtension(".wav");if(file.exists()){say("既存ファイルは上書きしません。新しい名前を選択してください");return;}}
        const size_t limit=engine.availableFrames();const auto selectedIndex=selected();
        const auto where=selectedStartSeconds();const auto settings=engine.getSettings();const auto sr=engine.sampleRate();
        if(!engine.beginFileWork())return;
        if(worker.joinable())worker.join();
        say("ファイル処理中…完了までお待ちください");
        auto result=std::make_shared<FileResult>();
        try {
            worker=std::jthread([this,safe=juce::Component::SafePointer<DetailPanel>(this),result,op,file,limit,selectedIndex,where,settings,sr](std::stop_token stop){
                try {
                    // Engine is frozen while this job reads source clips. The audio callback
                    // may continue idle click but only reads these immutable clips.
                    const auto& clips=engine.getClips();
                    if(op==0){
                        result->ok=readWav(file,result->clip,limit,stop);
                        result->clip.backing=true;result->clip.startSeconds=where;
                    }else if(op==1){
                        result->folder=file.getNonexistentChildFile("GuitarToneLab-"+juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S"),"",false);
                        result->ok=saveSession(result->folder,clips,settings,stop);
                    }else if(op==2)result->ok=readSession(file,result->incoming,result->cfg,stop);
                    else if(op==5){if(selectedIndex>=0&&size_t(selectedIndex)<clips.size())result->ok=writeClip(file,clips[size_t(selectedIndex)],stop);}
                    else result->ok=exportMix(file,clips,op==3,sr,result->adjusted,stop);
                }catch(...){result->ok=false;}
                juce::MessageManager::callAsync([safe,result,op]{
                    if(safe==nullptr)return;
                    safe->engine.endFileWork();
                    bool ok=result->ok;
                    if(ok&&op==0)ok=safe->engine.addClip(std::move(result->clip));
                    if(ok&&op==2){
                        auto cfg=result->cfg;cfg.countIn=0;
                        ok=safe->engine.importSession(std::move(result->incoming))&&safe->engine.setSettings(cfg);
                        if(ok){safe->tempo.setValue(cfg.bpm,juce::dontSendNotification);safe->meter.setSelectedId(cfg.beats,juce::dontSendNotification);safe->clickSound.setSelectedId(cfg.style+1,juce::dontSendNotification);safe->refreshBarGrid();safe->position.setValue(1,juce::dontSendNotification);safe->engine.seek(safe->selectedStartSeconds());}
                    }
                    safe->refreshTracks();
                    if(ok&&op==1){safe->notice.setText(jp("保存先：")+result->folder.getFullPathName(),juce::dontSendNotification);return;}
                    if(ok&&result->adjusted){safe->say("保存しました（ピーク超過防止の全体音量補正あり）");return;}
                    safe->say(ok?"完了しました":"処理できません。保存先、容量、WAV形式、既存セッションを確認してください");
                });
            });
        }catch(...){engine.endFileWork();say("ファイル処理を開始できませんでした");}
    }
    BYOD& plugin;Engine& engine;PracticeLook look;
    juce::Label heading,status,summary,transportHeading,metroHeading,tracksHeading,filesHeading,
        positionLabel,loopLabel,tempoLabel,clickVolumeLabel,soundLabel,meterLabel,
        selectedTitle,trackEmpty,gainLabel,panLabel,notice;
    juce::Slider position,loopDuration,tempo,clickVolume,gain,pan;
    BarStepButton positionUp{true},positionDown{false},loopUp{true},loopDown{false};
    juce::ComboBox clickSound,meter;
    juce::ListBox track;juce::StringArray trackItems;
    juce::TextButton tap,rec,loopRec,play,stop,preview,adopt,loadBgm,saveSessionButton,loadSessionButton,
        exportAll,exportGuitar,exportOne,newSession,click,mute,solo,deleteSelected,deleteAll;
    WavePreview wave;
    juce::Rectangle<int> transportCard,metroCard,tracksCard,filesCard;
    std::shared_ptr<juce::FileChooser> chooser;
    std::jthread worker;
    double lastTap=0;int knownCount=-1;bool wasActive=false,refreshingTracks=false,deletePending=false;
};
class PracticeWindow final : public juce::DocumentWindow{
public:
    explicit PracticeWindow(BYOD& p,bool native=true):
        DocumentWindow(jp("Guitar Tone Lab  練習・録音"),background(),juce::DocumentWindow::maximiseButton|juce::DocumentWindow::closeButton,native){
        setUsingNativeTitleBar(native);setResizable(true,true);setResizeLimits(860,650,8192,8192);
        auto* content=new DetailPanel(p);content->setSize(920,650);setContentOwned(content,true);
        if(native)centreWithSize(920,680);else setSize(920,680);
        setVisible(false);
    }
    // Hiding the window does not silently stop an active take. The main strip
    // shows its status and the opener remains reachable while recording.
    void closeButtonPressed()override{setVisible(false);}
};
class PracticeToolbar final : public juce::Component,private juce::Timer{
public:
    explicit PracticeToolbar(BYOD& p):plugin(p),engine(p.getPracticeEngine()){
        setLookAndFeel(&look);
        details.setButtonText(jp("練習・録音を開く"));details.setComponentID("practice-details");
        details.setTooltip(jp("録音・再生・メトロノーム・伴奏・WAV保存を別ウィンドウで操作"));
        details.setWantsKeyboardFocus(false);details.setMouseClickGrabsKeyboardFocus(false);
        details.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff665236));
        details.onClick=[this]{if(!window)window=std::make_unique<PracticeWindow>(plugin);window->setVisible(true);window->toFront(false);};
        addAndMakeVisible(details);
        state.setFont(ToneLabUi::font(14.f,true));state.setComponentID("practice-status");
        state.setTooltip(jp("操作は「練習・録音を開く」。閉じている間も録音・再生状態を表示します。"));
        addAndMakeVisible(state);startTimerHz(12);timerCallback();
    }
    ~PracticeToolbar()override{stopTimer();setLookAndFeel(nullptr);}
    void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff282622));}
    void resized()override{
        auto a=getLocalBounds().reduced(8,2);
        details.setBounds(a.removeFromLeft(192).reduced(2));a.removeFromLeft(9);state.setBounds(a);
    }
private:
    void timerCallback()override{
        if(engine.isRecording()&&!engine.isRunning())engine.stop();
        const auto armed=plugin.isMonitorArmed();
        state.setText(practiceStatus(engine,armed),juce::dontSendNotification);
        state.setColour(juce::Label::textColourId,practiceStatusColour(engine,armed));
    }
    BYOD& plugin;Engine& engine;PracticeLook look;
    juce::TextButton details;juce::Label state;
    std::unique_ptr<PracticeWindow> window;
};
}
