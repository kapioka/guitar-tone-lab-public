#pragma once

#include "ModulatableSlider.h"

class ByodLNF : public chowdsp::ChowLNF
{
public:
    ByodLNF();
    ~ByodLNF() override = default;

    void drawPopupMenuItem (Graphics& g, const juce::Rectangle<int>& area, const bool isSeparator, const bool isActive, const bool isHighlighted, const bool /*isTicked*/, const bool hasSubMenu, const String& text, const String& shortcutKeyText, const Drawable* icon, const Colour* const textColourToUse) override;
    void drawPopupMenuBackground (Graphics& g, int width, int height) override;

    void drawButtonBackground (Graphics& g, Button& button, const Colour& backgroundColour, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawButtonText (Graphics&, TextButton&, bool, bool) override;
    void drawToggleButton (Graphics&, ToggleButton&, bool, bool) override;
    void drawComboBox (Graphics&, int, int, bool, int, int, int, int, ComboBox&) override;
    void drawLinearSlider (Graphics&, int, int, int, int, float, float, float, const Slider::SliderStyle, Slider&) override;
    void drawProgressBar (Graphics&, ProgressBar&, int, int, double, const String&) override;
    Font getTextButtonFont (TextButton&, int buttonHeight) override;
    Font getPopupMenuFont() override;
    Font getComboBoxFont (ComboBox& box) override;
    Typeface::Ptr getTypefaceForFont (const Font& font) override;
    AlertWindow* createAlertWindow(const String&,const String&,const String&,const String&,const String&,MessageBoxIconType,int,Component*) override;
    void drawAlertBox(Graphics&,AlertWindow&,const juce::Rectangle<int>&,TextLayout&) override;
    Font getAlertWindowTitleFont() override;
    Font getAlertWindowMessageFont() override;
    Font getAlertWindowFont() override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ByodLNF)
};

class ProcessorLNF : public ByodLNF
{
public:
    ProcessorLNF();
    ~ProcessorLNF() override = default;

    void positionComboBoxText (ComboBox& box, Label& label) override;
    void drawComboBox (Graphics& g, int width, int height, bool, int, int, int, int, ComboBox& box) override;
    Font getComboBoxFont (ComboBox& box) override;

    Slider::SliderLayout getSliderLayout (Slider& slider) override;
    Label* createSliderTextBox (Slider& slider) override;

    void drawLabel (Graphics& g, Label& label) override;
    Font getLabelFont (Label& label) override;

    virtual std::unique_ptr<ModulatableSlider> createSlider (const chowdsp::FloatParameter& param,
                                                             const chowdsp::HostContextProvider& hostContextProvider) const;

private:
    static constexpr float labelWidthPct = 0.65f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProcessorLNF)
};

/** Look and feel for the bottom bar section */
class BottomBarLNF : public chowdsp::ChowLNF
{
public:
    BottomBarLNF() = default;
    ~BottomBarLNF() override = default;

protected:
    void drawRotarySlider (Graphics& g, int, int, int, int height, float, const float, const float, Slider& slider) override;
    Slider::SliderLayout getSliderLayout (Slider& slider) override;
    Label* createSliderTextBox (Slider& slider) override;

private:
    static int getNameWidth (int height, const String& text);
    static Font getFontForSliderHeight (int height);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BottomBarLNF)
};
