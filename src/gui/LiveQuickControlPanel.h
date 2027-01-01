// Native controls for the actual active graph. The editor never owns a processor pointer.
#pragma once
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/LookAndFeels.h"
#include "gui/utils/ToneLabRecessedControl.h"
#include "BYOD.h"
#include "gui/RoutingMiniMap.h"

namespace ToneLabHardware
{
inline juce::Colour ivory(){return juce::Colour(0xFFF2E6D2);}
inline juce::Colour amber(){return juce::Colour(0xFFD8B77F);}
inline juce::Colour body(const juce::String& name)
{
    using C=ToneLabText::Category;
    switch(ToneLabUi::category(name))
    {
        case C::Drive:return juce::Colour(0xFF322B27);
        case C::Amp:return juce::Colour(0xFF352F25);
        case C::EQ:return juce::Colour(0xFF2C2D2D);
        case C::Mod:return juce::Colour(0xFF2A302C);
        case C::Space:return juce::Colour(0xFF282D30);
        case C::Pitch:return juce::Colour(0xFF312D32);
        case C::Basic:return juce::Colour(0xFF34312C);
        default:return juce::Colour(0xFF2C2B29);
    }
}
class Look final : public ByodLNF
{
public:
    juce::Font getTextButtonFont(juce::TextButton&,int height)override
    {return ToneLabUi::font(juce::jlimit(13.f,17.f,float(height)*0.78f),true);}
    juce::Font getLabelFont(juce::Label& label)override
    {
        if(dynamic_cast<juce::Slider*>(label.getParentComponent())==nullptr)return ByodLNF::getLabelFont(label);
        auto font=ToneLabUi::font(17.f);
        const int available=juce::jmax(1,label.getWidth()-4);
        while(font.getStringWidth(label.getText())>available&&font.getHeight()>13.f)
            font=ToneLabUi::font(font.getHeight()-0.5f);
        return font;
    }
    juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider)override
    {
        if(!slider.isHorizontal())return ByodLNF::getSliderLayout(slider);
        auto a=slider.getLocalBounds();
        juce::Slider::SliderLayout layout;
        layout.textBoxBounds=a.removeFromRight(juce::jmin(93,a.getWidth()/2)).withSizeKeepingCentre(juce::jmin(93,slider.getWidth()/2),25);
        layout.sliderBounds=a.reduced(6,2);
        return layout;
    }
    void drawLinearSlider(juce::Graphics& g,int x,int y,int w,int h,float position,float min,float max,
                         const juce::Slider::SliderStyle style,juce::Slider& slider)override
    {
        ByodLNF::drawLinearSlider(g,x,y,w,h,position,min,max,style,slider);
    }
    void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float startAngle,
                          float endAngle,juce::Slider& slider) override
    {
        const auto diameter=float(juce::jmax(10,juce::jmin(w,h)-8));
        auto ring=juce::Rectangle<float>(diameter,diameter).withCentre({float(x)+w*0.5f,float(y)+h*0.5f});
        auto disc=ring.reduced(diameter*0.08f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));g.fillEllipse(disc.translated(1.5f,2.5f));
        auto centre=disc.getCentre();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF5F5748),disc.getX(),disc.getY(),
            juce::Colour(0xFF11110F),disc.getRight(),disc.getBottom(),false));g.fillEllipse(disc);
        g.setColour(juce::Colour(0xFFA89572));g.drawEllipse(disc,1.2f);
        auto inner=disc.reduced(diameter*0.10f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF3E3930),inner.getX(),inner.getY(),
            juce::Colour(0xFF171613),inner.getRight(),inner.getBottom(),false));g.fillEllipse(inner);
        const auto angle=startAngle+pos*(endAngle-startAngle);
        juce::Path arc;arc.addCentredArc(centre.x,centre.y,ring.getWidth()*0.48f,ring.getHeight()*0.48f,0.f,startAngle,angle,true);
        g.setColour(amber().withAlpha(slider.isEnabled()?1.0f:0.4f));
        g.strokePath(arc,juce::PathStrokeType(2.2f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        auto pointer=juce::Rectangle<float>(2.8f,diameter*0.22f).withCentre(centre.translated(0.f,-diameter*0.25f));
        juce::Path p;p.addRoundedRectangle(pointer,1.2f);
        g.setColour(ivory());g.fillPath(p,juce::AffineTransform::rotation(angle,centre.x,centre.y));
    }
};
}

class LiveQuickControlPanel final : public juce::Component,private juce::Timer
{
    using Snapshot=ToneLabLiveControls::Snapshot;
    using Pedal=ToneLabLiveControls::Pedal;
    using Parameter=ToneLabLiveControls::Parameter;
public:
    struct Control : juce::Component
    {
        juce::Label caption;
        juce::Slider slider;
        juce::String id;
        Control(const Parameter& p,bool horizontal):id(p.id)
        {
            caption.setFont(ToneLabUi::font(15.f,true));
            caption.setText(ToneLabUi::label(p.name),juce::dontSendNotification);
            caption.setTooltip(p.display);caption.setColour(juce::Label::textColourId,ToneLabHardware::ivory());
            caption.setJustificationType(horizontal?juce::Justification::centredLeft:juce::Justification::centred);
            addAndMakeVisible(caption);addAndMakeVisible(slider);
            slider.setName(caption.getText());slider.setComponentID(id);
            slider.setSliderStyle(horizontal?juce::Slider::LinearHorizontal:juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(horizontal?juce::Slider::TextBoxRight:juce::Slider::TextBoxBelow,false,76,25);
            slider.setRange(p.minimum,p.maximum,p.interval);
            if(p.skew>0.f)slider.setSkewFactor(p.skew);
            slider.setNumDecimalPlacesToDisplay(2);
            slider.setTextValueSuffix(p.unit.isEmpty()?juce::String{}:" "+p.unit);
            slider.setColour(juce::Slider::thumbColourId,ToneLabHardware::amber());
            slider.setColour(juce::Slider::trackColourId,ToneLabHardware::amber().withAlpha(0.7f));
            slider.setColour(juce::Slider::textBoxTextColourId,ToneLabHardware::ivory());
            slider.setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xFF19191A));
            slider.setColour(juce::Slider::textBoxOutlineColourId,juce::Colour(0xFF655B4E));
            slider.setValue(p.physical,juce::dontSendNotification);
        }
        void resized()override
        {
            auto a=getLocalBounds().reduced(2);caption.setBounds(a.removeFromTop(23));slider.setBounds(a);
            slider.setTextBoxStyle(slider.isHorizontal()?juce::Slider::TextBoxRight:juce::Slider::TextBoxBelow,
                false,juce::jmin(91,juce::jmax(42,a.getWidth()-6)),25);
        }
        void update(const Parameter& p){if(!slider.isMouseButtonDown())slider.setValue(p.physical,juce::dontSendNotification);caption.setTooltip(p.display);}
    };
private:
    struct Card : juce::Component
    {
        Pedal pedal;
        juce::TextButton title,power;
        juce::OwnedArray<Control> knobs;
        bool chosen=false;
        explicit Card(const Pedal& p):pedal(p)
        {
            title.setButtonText(juce::String(p.visualOrder).paddedLeft('0',2)+"  "+ToneLabUi::processor(p.name));
            if(!p.audioPath)title.setTooltip(juce::String::fromUTF8("音声経路外（変調・未接続など）"));
            title.setColour(juce::TextButton::buttonColourId,juce::Colour(0xFF282626));
            title.setColour(juce::TextButton::textColourOffId,ToneLabHardware::ivory());
            title.setMouseClickGrabsKeyboardFocus(false);
            addAndMakeVisible(title);addAndMakeVisible(power);power.setMouseClickGrabsKeyboardFocus(false);
            ToneLabSkin::markRaisedControl(power);
            for(const auto& param:p.parameters)
            {
                if(param.power){setPower(param.normalised>0.5f);continue;}
                if(knobs.size()<3)addAndMakeVisible(knobs.add(new Control(param,false)));
            }
        }
        void setPower(bool on)
        {
            power.setButtonText(on?"ON":"OFF");
            power.setToggleState(on,juce::dontSendNotification);
            power.setColour(juce::TextButton::buttonColourId,juce::Colour(0xFF333336));
            power.setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xFFE9B34C));
            power.setColour(juce::TextButton::textColourOffId,juce::Colour(0xFFD1CAC2));
            power.setColour(juce::TextButton::textColourOnId,juce::Colour(0xFFFFE1A2));
        }
        void paint(juce::Graphics& g)override
        {
            auto a=getLocalBounds().toFloat().reduced(3.f);
            auto tint=ToneLabHardware::body(pedal.name);
            g.setColour(juce::Colours::black.withAlpha(0.65f));g.fillRoundedRectangle(a.translated(1.5f,2.f),8.f);
            g.setGradientFill(juce::ColourGradient(tint.brighter(0.17f),a.getX(),a.getY(),tint.darker(0.48f),a.getRight(),a.getBottom(),false));
            g.fillRoundedRectangle(a,8.f);
            g.setColour(juce::Colour(0xFF9C8C6E).withAlpha(.30f));
            g.drawRoundedRectangle(a.reduced(2.f),6.f,.8f);
            g.setColour(chosen?ToneLabHardware::amber():juce::Colour(0xFF625949));
            g.drawRoundedRectangle(a,8.f,chosen?2.1f:1.f);
            g.setColour(juce::Colour(0xFFB3ADA1).withAlpha(0.33f));
            g.fillEllipse(a.getX()+5,a.getY()+5,3,3);g.fillEllipse(a.getRight()-8,a.getBottom()-8,3,3);
        }
        void resized()override
        {
            auto a=getLocalBounds().reduced(10);auto top=a.removeFromTop(28);power.setBounds(top.removeFromRight(53).reduced(2));
            title.setBounds(top.reduced(1));a.removeFromTop(5);
            for(int i=0;i<knobs.size();++i)knobs[i]->setBounds(a.removeFromLeft(a.getWidth()/(knobs.size()-i)));
        }
    };
public:
    explicit LiveQuickControlPanel(BYOD& p):plugin(p)
    {
        setLookAndFeel(&look);
        addAndMakeVisible(board);board.setViewedComponent(&cards,false);board.setScrollBarsShown(true,false);
        addChildComponent(routeViewport);routeViewport.setComponentID("live-routing-map");routeViewport.setViewedComponent(&routeMap,false);routeViewport.setScrollBarsShown(false,true);
        routeToggle.setButtonText(juce::String::fromUTF8("配線表示"));routeToggle.setComponentID("live-routing-toggle");routeToggle.setClickingTogglesState(true);
        addAndMakeVisible(routeToggle);
        routeToggle.onClick=[this]{routeViewport.setVisible(routeToggle.getToggleState());resized();};
        routeMap.onSelect=[this](int id){for(size_t i=0;i<snapshot.pedals.size();++i)if(snapshot.pedals[i].index==id){selected=int(i);rebuildInspector();syncValues();return;}};
        addAndMakeVisible(details);details.setViewedComponent(&inspector,false);details.setScrollBarsShown(true,false);
        info.setColour(juce::Label::textColourId,ToneLabHardware::ivory());info.setFont(ToneLabUi::font(14.f,true));
        addAndMakeVisible(info);inspectorName.setColour(juce::Label::textColourId,ToneLabHardware::ivory());inspectorName.setFont(ToneLabUi::font(17.f,true));
        inspector.addAndMakeVisible(inspectorName);
        inspectorTitle.setText(juce::String::fromUTF8("選択中のエフェクト"),juce::dontSendNotification);
        inspectorTitle.setColour(juce::Label::textColourId,ToneLabHardware::ivory());inspectorTitle.setFont(ToneLabUi::font(14.f,true));
        inspector.addAndMakeVisible(inspectorTitle);inspector.addAndMakeVisible(inspectorPower);
        inspectorPower.setMouseClickGrabsKeyboardFocus(false);
        ToneLabSkin::markRaisedControl(inspectorPower);
        inspectorPower.onClick=[this]
        {
            if(selected<0||size_t(selected)>=snapshot.pedals.size())return;
            const auto& effect=snapshot.pedals[size_t(selected)];
            for(const auto& p:effect.parameters)if(p.power)
                plugin.setLiveControlValue(snapshot.generation,snapshot.slot,effect.index,effect.name,p.id,p.normalised>0.5f?0.f:1.f);
        };
        setComponentID("live-quick-board");
    }
    ~LiveQuickControlPanel()override{stopTimer();routeViewport.setViewedComponent(nullptr);board.setViewedComponent(nullptr);details.setViewedComponent(nullptr);setLookAndFeel(nullptr);}
    void setPerformanceVisible(bool enable)
    {
        stopTimer();setVisible(enable);
        if(enable){refresh(true);startTimerHz(12);}
        else{buttons.clear();controls.clear();snapshot={};selected=-1;}
    }
    void paint(juce::Graphics& g)override
    {
        g.fillAll(juce::Colour(0xFF11110F));
        auto a=details.getBounds().toFloat().reduced(1.f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF28251F),a.getX(),a.getY(),juce::Colour(0xFF151410),a.getRight(),a.getBottom(),false));
        g.fillRoundedRectangle(a,8.f);g.setColour(juce::Colour(0xFF7A6A4D));g.drawRoundedRectangle(a,8.f,1.f);
    }
    void resized()override
    {
        auto a=getLocalBounds().reduced(7);auto bar=a.removeFromTop(28);routeToggle.setBounds(bar.removeFromRight(110).reduced(1));info.setBounds(bar);a.removeFromTop(3);
        if(routeViewport.isVisible())
        {
            routeViewport.setBounds(a.removeFromTop(routeMap.diagramHeight()+17));
            routeMap.setSize(juce::jmax(routeViewport.getWidth()-4,routeMap.minimumWidth()),routeMap.diagramHeight());
            a.removeFromTop(5);
        }
        auto b=a.removeFromRight(juce::jlimit(195,300,a.getWidth()/3));details.setBounds(b);
        a.removeFromRight(5);board.setBounds(a);layoutCards();layoutInspector();
    }
    void refresh(bool force=false)
    {
        auto next=plugin.getLiveControlSnapshot();
        if(force||next.generation!=snapshot.generation||next.slot!=snapshot.slot)
        {
            snapshot=std::move(next);selected=snapshot.pedals.empty()?-1:0;rebuild();return;
        }
        snapshot=std::move(next);syncValues();
    }
private:
    void timerCallback()override{refresh();}
    juce::String jp(const char* s)const{return juce::String::fromUTF8(s);}
    void apply(const Pedal& effect,const Parameter& param,float value)
    {
        plugin.setLiveControlPhysicalValue(snapshot.generation,snapshot.slot,effect.index,effect.name,param.id,value);
    }
    void labelLoopControl(Control& control,const Pedal& effect)
    {
        for(const auto& l:snapshot.routing.loops)
        {
            juce::String title;
            if(effect.index==l.mixer&&control.id=="gain0")title=jp("DRY 原音");
            if(effect.index==l.mixer&&control.id=="gain1")title=jp("WET / RETURN 戻り");
            if(effect.index==l.send&&effect.name=="Clean Gain"&&control.id=="gain")title=jp("SEND レベル");
            if(title.isNotEmpty()){control.caption.setText(title,juce::dontSendNotification);control.slider.setName(title);}
        }
    }
    void connect(Control& control,const Pedal& effect,const Parameter& param)
    {
        labelLoopControl(control,effect);
        const int index=effect.index;const auto name=effect.name;const auto id=param.id;
        const auto generation=snapshot.generation;const int slot=snapshot.slot;
        control.slider.setTextValueSuffix({});
        control.slider.textFromValueFunction=[this,index,name,id,generation,slot](double value)
        {return plugin.formatLiveControlValue(generation,slot,index,name,id,float(value));};
        control.slider.valueFromTextFunction=[this,&control,index,name,id,generation,slot](const juce::String& text)
        {return double(plugin.parseLiveControlValue(generation,slot,index,name,id,text).value_or(float(control.slider.getValue())));};
        control.slider.updateText();
        control.slider.onValueChange=[this,&control,index,name,id,generation,slot]
        {
            if(plugin.setLiveControlPhysicalValue(generation,slot,index,name,id,float(control.slider.getValue())))
            {
                auto next=plugin.getLiveControlSnapshot();
                if(next.slot==snapshot.slot&&next.generation==snapshot.generation){snapshot=std::move(next);syncValues();}
            }
        };
    }
    void rebuild()
    {
        buttons.clear();controls.clear();
        routeMap.update(snapshot);
        routeToggle.setToggleState(!snapshot.routing.loops.empty(),juce::dontSendNotification);
        routeViewport.setVisible(routeToggle.getToggleState());
        info.setText(snapshot.slot>=0?jp("演奏中の実エフェクト｜音声経路順・分岐や接続変更は音作り画面"):jp("セットの切替を待っています"),juce::dontSendNotification);
        for(size_t i=0;i<snapshot.pedals.size();++i)
        {
            const auto& effect=snapshot.pedals[i];auto* card=buttons.add(new Card(effect));
            card->setComponentID("live-quick-pedal-"+juce::String(effect.index));
            for(const auto& l:snapshot.routing.loops)
            {
                if(effect.index==l.send&&effect.name=="Clean Gain")card->title.setButtonText("SEND  "+jp("レベル"));
                if(effect.index==l.mixer)card->title.setButtonText("RETURN  "+jp("ミキサー"));
            }
            cards.addAndMakeVisible(card);
            card->title.onClick=[this,i]{selected=int(i);rebuildInspector();syncValues();};
            for(const auto& p:effect.parameters)
            {
                if(p.power)
                {
                    const auto ticket=snapshot.generation;const auto slot=snapshot.slot;const auto index=effect.index;const auto name=effect.name;const auto id=p.id;
                    card->power.onClick=[this,ticket,slot,index,name,id]
                    {
                        const auto next=plugin.getLiveControlSnapshot();
                        if(next.generation!=ticket||next.slot!=slot)return;
                        for(const auto& e:next.pedals)if(e.index==index&&e.name==name)
                            for(const auto& param:e.parameters)if(param.id==id)
                                plugin.setLiveControlValue(ticket,slot,index,name,id,param.normalised>0.5f?0.f:1.f);
                        // The timer synchronises both controls after a power change.
                        // Do not rebuild a card while its own button callback is running.
                    };
                    continue;
                }
                for(auto* knob:card->knobs)if(knob->id==p.id)connect(*knob,effect,p);
            }
        }
        rebuildInspector();resized();syncValues();
    }
    void rebuildInspector()
    {
        controls.clear();
        if(selected<0||size_t(selected)>=snapshot.pedals.size()){inspectorName.setText("",juce::dontSendNotification);inspectorPower.setEnabled(false);return;}
        inspectorPower.setEnabled(true);
        const auto& effect=snapshot.pedals[size_t(selected)];
        auto effectName=ToneLabUi::processor(effect.name);
        for(const auto& l:snapshot.routing.loops)
        {
            if(effect.index==l.mixer)effectName=jp("RETURN ミキサー");
            if(effect.index==l.send&&effect.name=="Clean Gain")effectName=jp("SEND レベル");
        }
        inspectorName.setText(effectName,juce::dontSendNotification);
        for(const auto& param:effect.parameters)if(!param.power)
        {
            auto* c=controls.add(new Control(param,true));inspector.addAndMakeVisible(c);connect(*c,effect,param);
        }
        layoutInspector();
    }
    void syncValues()
    {
        routeMap.setSelected(selected>=0&&size_t(selected)<snapshot.pedals.size()?snapshot.pedals[size_t(selected)].index:ToneLabRouting::invalid);
        for(size_t i=0;i<snapshot.pedals.size()&&i<size_t(buttons.size());++i)
        {
            auto* card=buttons[int(i)];const auto& effect=snapshot.pedals[i];
            card->chosen=int(i)==selected;card->repaint();
            for(const auto& param:effect.parameters)
            {
                if(param.power)
                {
                    const bool on=param.normalised>0.5f;card->setPower(on);
                    if(int(i)==selected)
                    {
                        inspectorPower.setButtonText(on?"ON":"OFF");
                        inspectorPower.setToggleState(on,juce::dontSendNotification);
                        inspectorPower.setColour(juce::TextButton::buttonColourId,juce::Colour(0xFF333336));
                        inspectorPower.setColour(juce::TextButton::buttonOnColourId,ToneLabSkin::amber());
                        inspectorPower.setColour(juce::TextButton::textColourOffId,juce::Colour(0xFFD1CAC2));
                        inspectorPower.setColour(juce::TextButton::textColourOnId,juce::Colour(0xFFFFE1A2));
                    }
                }
                for(auto* knob:card->knobs)if(knob->id==param.id)knob->update(param);
                if(int(i)==selected)for(auto* c:controls)if(c->id==param.id)c->update(param);
            }
        }
    }
    void layoutCards()
    {
        const int w=juce::jmax(1,board.getWidth()-17);
        const int cols=juce::jmax(1,w/225),rows=(buttons.size()+cols-1)/cols;
        const int height=juce::jlimit(174,210,board.getHeight()/juce::jmax(1,rows));
        cards.setSize(w,juce::jmax(board.getHeight(),rows*height));
        for(int i=0;i<buttons.size();++i)buttons[i]->setBounds((i%cols)*w/cols,(i/cols)*height,w/cols,height);
    }
    void layoutInspector()
    {
        const int w=juce::jmax(1,details.getWidth()-17);
        inspector.setSize(w,juce::jmax(details.getHeight(),90+controls.size()*66));
        inspectorTitle.setBounds(9,2,juce::jmax(1,w-18),21);
        inspectorName.setBounds(9,23,juce::jmax(1,w-18),29);
        inspectorPower.setBounds(9,53,juce::jmax(1,w-18),27);
        for(int i=0;i<controls.size();++i)controls[i]->setBounds(8,86+66*i,juce::jmax(1,w-16),66);
    }
    BYOD& plugin;
    ToneLabHardware::Look look;
    juce::Viewport board,details,routeViewport;
    RoutingMiniMap routeMap;juce::TextButton routeToggle;
    juce::Component cards,inspector;
    juce::Label info,inspectorName,inspectorTitle;
    juce::TextButton inspectorPower;
    juce::OwnedArray<Card> buttons;
    juce::OwnedArray<Control> controls;
    Snapshot snapshot;
    int selected=-1;
};
