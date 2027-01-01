#pragma once

#include "gui/utils/TextSlider.h"
#include "gui/toolbar/ToneLabOversamplingMenu.h"

class GlobalParamControls : public Component
{
public:
    GlobalParamControls (AudioProcessorValueTreeState& vts,
                         chowdsp::HostContextProvider& hostContextProvider,
                         chowdsp::VariableOversampling<float>& oversampling);

    void resized() override;
    void paint(Graphics& g) override;
    void setLevelMeters(Component* input,Component* output);

private:
    using SliderAttachment = AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = AudioProcessorValueTreeState::ComboBoxAttachment;

    struct SliderWithAttachment : public TextSlider
    {
        SliderWithAttachment (const chowdsp::FloatParameter* param, const chowdsp::HostContextProvider& hcp) : TextSlider (param, hcp) {}
        std::unique_ptr<SliderAttachment> attachment;
    };

    struct BoxWithAttachment : public ComboBox
    {
        std::unique_ptr<ComboBoxAttachment> attachment;
    };

    class IOGainLook final : public BottomBarLNF
    {
    public:
        Slider::SliderLayout getSliderLayout(Slider& slider)override{
            auto row=slider.getLocalBounds().reduced(3,0);
            Slider::SliderLayout result;
            result.sliderBounds=row.removeFromLeft(row.getWidth()*53/100);
            result.textBoxBounds=row;
            return result;
        }
        void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float,float,float,Slider& slider)override;
        Label* createSliderTextBox(Slider& slider)override;
    };
    IOGainLook ioLook;
    OwnedArray<ComboBox> boxes;
    OwnedArray<Slider> sliders;
    Component* inLevel=nullptr;Component* outLevel=nullptr;
    std::array<juce::Rectangle<int>,2> ioGroups{};

    using OSMenu = ToneLabOversamplingMenu;
    OSMenu osMenu;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlobalParamControls)
};
