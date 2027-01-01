#include "GlobalParamControls.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/GUIConstants.h"
#include "processors/chain/ChainIOProcessor.h"

namespace GUIColours = GUIConstants::Colours;

GlobalParamControls::GlobalParamControls (AudioProcessorValueTreeState& vts,
                                          chowdsp::HostContextProvider& hostContextProvider,
                                          chowdsp::VariableOversampling<float>& oversampling)
    : osMenu (oversampling, vts)
{
    auto addComboBox = [this, &vts, &hostContextProvider] (const String& paramTag)
    {
        auto newBox = std::make_unique<BoxWithAttachment>();
        addAndMakeVisible (newBox.get());

        auto* param = dynamic_cast<AudioParameterChoice*> (vts.getParameter (paramTag));
        if (param == nullptr)
        {
            jassertfalse;
            return;
        }

        hostContextProvider.registerParameterComponent (*newBox, *param);

        newBox->setName (ToneLabUi::label (param->name));
        newBox->addItemList (ToneLabUi::choices (param->choices), 1);
        newBox->setSelectedItemIndex (0);
        newBox->setColour (ComboBox::backgroundColourId, Colours::transparentBlack);
        newBox->setColour (ComboBox::outlineColourId, Colours::white);
        newBox->setColour (ComboBox::textColourId, GUIColours::controlTextColour);
        newBox->setColour (ComboBox::arrowColourId, Colours::white);

        newBox->attachment = std::make_unique<ComboBoxAttachment> (vts, param->paramID, *newBox);

        boxes.add (std::move (newBox));
    };

    addComboBox (GlobalParamTags::monoModeTag);

    auto addSlider = [this, &vts, &hostContextProvider] (const String& paramTag, const String& name)
    {
        const auto* param = chowdsp::ParamUtils::getParameterPointer<chowdsp::FloatParameter*> (vts, paramTag);
        auto newSlide = std::make_unique<SliderWithAttachment> (param, hostContextProvider);
        hostContextProvider.registerParameterComponent (*newSlide, *param);
        addAndMakeVisible (newSlide.get());
        newSlide->attachment = std::make_unique<SliderAttachment> (vts, paramTag, *newSlide);
        newSlide->setName (ToneLabUi::label (name));

        newSlide->setColour (Slider::backgroundColourId, Colours::transparentBlack);
        newSlide->setColour (Slider::textBoxTextColourId, GUIColours::controlTextColour);

        sliders.add (std::move (newSlide));
    };

    addSlider (GlobalParamTags::inGainTag, "Input");
    addSlider (GlobalParamTags::outGainTag, "Output");
    addSlider (GlobalParamTags::dryWetTag, "Dry/Wet");
    sliders[0]->setComponentID("tone-input-gain");sliders[1]->setComponentID("tone-output-gain");
    sliders[0]->setTooltip(juce::String::fromUTF8("入力ゲインを変更（実測値とは別）"));
    sliders[1]->setTooltip(juce::String::fromUTF8("出力ゲインを変更（実測値とは別）"));

    addAndMakeVisible (osMenu);
    osMenu.setColour (OSMenu::backgroundColourID, Colours::transparentBlack);
    osMenu.setColour (OSMenu::outlineColourID, Colours::white);
    osMenu.setColour (OSMenu::textColourID, GUIColours::controlTextColour);
    osMenu.setColour (OSMenu::accentColourID, GUIColours::osMenuAccentColour);
    osMenu.updateColours();
}

void GlobalParamControls::IOGainLook::drawRotarySlider(Graphics& g,int x,int y,int w,int h,float,float,float,Slider& slider)
{
    g.setColour(juce::Colour(0xffeee7d9));
    g.setFont(ToneLabUi::font(juce::jlimit(12.f,15.f,h*.78f),true));
    g.drawFittedText(slider.getName(),x,y,w,h,juce::Justification::centredLeft,1,.75f);
}
Label* GlobalParamControls::IOGainLook::createSliderTextBox(Slider& slider)
{
    auto* label=BottomBarLNF::createSliderTextBox(slider);
    label->setFont(ToneLabUi::font(juce::jlimit(12.f,15.f,slider.getHeight()*.78f),true));
    label->setColour(Label::textColourId,juce::Colour(0xffd8b77f));
    label->setJustificationType(juce::Justification::centredRight);
    return label;
}

void GlobalParamControls::setLevelMeters(Component* input,Component* output)
{
    inLevel=input;outLevel=output;
    if(input&&output){
        addAndMakeVisible(*input);addAndMakeVisible(*output);
        sliders[0]->setLookAndFeel(&ioLook);sliders[1]->setLookAndFeel(&ioLook);
        sliders[0]->setName(juce::String::fromUTF8("入力調整"));sliders[1]->setName(juce::String::fromUTF8("出力調整"));
    }else{
        sliders[0]->setName(ToneLabUi::label("Input"));sliders[1]->setName(ToneLabUi::label("Output"));
    }
    resized();repaint();
}

void GlobalParamControls::paint(Graphics& g)
{
    if(inLevel&&outLevel){
        for(const auto& group:ioGroups){
            auto r=group.toFloat().reduced(.5f);
            g.setColour(juce::Colour(0xff21201d));g.fillRoundedRectangle(r,6.f);
            g.setColour(juce::Colour(0xff49423a));g.drawRoundedRectangle(r,6.f,1.f);
        }
    }
}

void GlobalParamControls::resized()
{
    if(inLevel&&outLevel){
        auto bounds=getLocalBounds();const int w=bounds.getWidth();
        boxes[0]->setBounds(bounds.removeFromLeft(w*16/100).reduced(3,5));
        auto group=[&](int i,Component& meter){
            auto area=bounds.removeFromLeft(w*25/100).reduced(3,2);
            ioGroups[size_t(i)]=area;
            area=area.reduced(4,2);
            const auto gainHeight=area.getHeight()/2+2;
            sliders[i]->setBounds(area.removeFromTop(gainHeight));
            meter.setBounds(area.reduced(0,1));
        };
        group(0,*inLevel);group(1,*outLevel);
        sliders[2]->setBounds(bounds.removeFromLeft(w*18/100).reduced(2,3));
        osMenu.setBounds(bounds.reduced(2,5));
        return;
    }
    const auto numComponents = boxes.size() + sliders.size() + 1;
    const auto compProportion = 1.0f / (float) numComponents;

    auto bounds = getLocalBounds();

    for (auto& box : boxes)
        box->setBounds (bounds.removeFromLeft (proportionOfWidth (compProportion)).reduced (3, 5));

    for (auto& slider : sliders)
        slider->setBounds (bounds.removeFromLeft (proportionOfWidth (compProportion)).reduced (2, 3));

    osMenu.setBounds (bounds.removeFromLeft (proportionOfWidth (compProportion)).reduced (2, 5));
}
