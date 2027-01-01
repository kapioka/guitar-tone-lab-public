#include "LookAndFeels.h"
#include "ToneLabHardwareSkin.h"
#include "ToneLabRecessedControl.h"
#include "gui/ToneLabUiSupport.h"

//==================================================================
void ByodLNF::drawPopupMenuItem (Graphics& g, const juce::Rectangle<int>& area, const bool isSeparator, const bool isActive, const bool isHighlighted, const bool isTicked, const bool hasSubMenu, const String& text, const String& shortcutKeyText, const Drawable* icon, const Colour* const textColourToUse)
{
    LookAndFeel_V4::drawPopupMenuItem (g, area, isSeparator, isActive, isHighlighted, isTicked, hasSubMenu, text, shortcutKeyText, icon, textColourToUse);
}

void ByodLNF::drawPopupMenuBackground (Graphics& g, int width, int height)
{
    g.fillAll (findColour (PopupMenu::backgroundColourId));
    ignoreUnused (width, height);
}

void ByodLNF::drawButtonBackground (Graphics& g, Button& button, const Colour& backgroundColour, bool hover, bool down)
{
    const auto selected=button.getToggleState();
    // Action buttons are tactile caps; combo fields retain their recessed treatment.
    auto draw=ToneLabSkin::buttonSurface;
    draw(g,button.getLocalBounds().toFloat(),
        ToneLabSkin::accentFor(backgroundColour,selected),button.isEnabled(),hover,down,selected,button.hasKeyboardFocus(true));
    if(button.getComponentID()=="live-mode")
    {
        auto b=button.getLocalBounds().toFloat().reduced(2.f).withTrimmedBottom(2.f);
        g.setColour(ToneLabSkin::amber().withMultipliedAlpha(button.isEnabled()?1.f:.4f));
        g.drawRoundedRectangle(b,juce::jmin(b.getWidth(),b.getHeight())*.5f,1.5f);
    }
}

void ByodLNF::drawButtonText(Graphics& g,TextButton& button,bool,bool)
{
    const auto orig=button.findColour(button.getToggleState()?TextButton::textColourOnId:TextButton::textColourOffId);
    // Previously dark text on a brightly painted face must remain legible on charcoal.
    const auto accent=ToneLabSkin::accentFor(button.findColour(button.getToggleState()?TextButton::buttonOnColourId:TextButton::buttonColourId),button.getToggleState());
    const auto color=button.getToggleState()&&accent==ToneLabSkin::amber()?ToneLabSkin::selectedInk():(orig.getPerceivedBrightness()>.65f?orig:ToneLabSkin::ivory());
    g.setColour(color.withMultipliedAlpha(button.isEnabled()?1.f:.48f));
    g.setFont(getTextButtonFont(button,button.getHeight()));
    g.drawFittedText(button.getButtonText(),button.getLocalBounds().reduced(5,1),Justification::centred,1,.65f);
}
void ByodLNF::drawToggleButton(Graphics& g,ToggleButton& button,bool hover,bool down)
{
    auto area=button.getLocalBounds();
    const auto size=juce::jmin(24,juce::jmin(area.getHeight(),area.getWidth())-2);
    if(size<5)return;
    auto led=juce::Rectangle<float>(float(size),float(size)).withCentre({float(area.getX())+float(size)*.5f+1.f,float(area.getCentreY())});
    ToneLabSkin::toggle(g,led,button.getToggleState(),button.isEnabled(),hover,down,button.hasKeyboardFocus(true));
    g.setColour(ToneLabSkin::ivory().withMultipliedAlpha(button.isEnabled()?1.f:.48f));
    g.setFont(ToneLabUi::font(juce::jmin(15.f,float(area.getHeight())*.62f),true));
    area.removeFromLeft(size+6);
    g.drawFittedText(button.getButtonText(),area.reduced(1,0),Justification::centredLeft,1,.60f);
}
void ByodLNF::drawComboBox(Graphics& g,int width,int height,bool down,int,int,int,int,ComboBox& box)
{
    auto bounds=juce::Rectangle<float>(float(width),float(height)).reduced(.5f);
    ToneLabSkin::recessedSurface(g,bounds,ToneLabSkin::neutral(),box.isEnabled(),false,down,false,false);
    if(box.hasKeyboardFocus(true)||down)
    {
        g.setColour(ToneLabSkin::amber().withMultipliedAlpha(box.isEnabled()?1.f:.42f));
        g.drawRoundedRectangle(bounds.reduced(3.f),4.f,1.f);
    }
    const auto cx=float(width)-11.f,cy=float(height)*.5f;
    juce::Path arrow;arrow.startNewSubPath(cx-4.f,cy-2.f);arrow.lineTo(cx,cy+2.f);arrow.lineTo(cx+4.f,cy-2.f);
    g.setColour(ToneLabSkin::amber().withMultipliedAlpha(box.isEnabled()?1.f:.42f));
    g.strokePath(arrow,juce::PathStrokeType(1.55f));
}
void ByodLNF::drawLinearSlider(Graphics& g,int x,int y,int w,int h,float pos,float min,float max,const Slider::SliderStyle style,Slider& slider)
{
    if(style==Slider::LinearHorizontal||style==Slider::LinearVertical)
        ToneLabSkin::linear(g,x,y,w,h,style==Slider::LinearHorizontal,pos,pos,slider.isEnabled());
    else chowdsp::ChowLNF::drawLinearSlider(g,x,y,w,h,pos,min,max,style,slider);
}
void ByodLNF::drawProgressBar(Graphics& g,ProgressBar& bar,int w,int h,double progress,const String& label)
{
    if(progress<0.0||progress>1.0){chowdsp::ChowLNF::drawProgressBar(g,bar,w,h,progress,label);return;}
    ToneLabSkin::gauge(g,juce::Rectangle<float>(float(w),float(h)).reduced(1.f),float(progress),false);
    if(label.isNotEmpty()){g.setColour(ToneLabSkin::ivory());g.setFont(ToneLabUi::font(juce::jmin(13.f,float(h)*.68f),true));g.drawFittedText(label,0,0,w,h,Justification::centred,1);}
}

Font ByodLNF::getTextButtonFont (TextButton& button, int buttonHeight)
{
    const auto id=button.getComponentID();
    const bool footer=id.startsWith("live-")||id=="tone-reset";
    return ToneLabUi::font(jmin(footer?17.0f:15.0f,(float)buttonHeight*.68f),true);
}

Font ByodLNF::getPopupMenuFont() { return ToneLabUi::font (15.0f); }
Typeface::Ptr ByodLNF::getTypefaceForFont (const Font& requested)
{
    auto native = requested;
    if (requested.getTypefaceName() == Font::getDefaultSansSerifFontName())
        native.setTypefaceName(ToneLabUi::font(requested.getHeight(), requested.isBold()).getTypefaceName());
    return Font::getDefaultTypefaceForFont(native);
}
ByodLNF::ByodLNF()
{
    setColour(AlertWindow::backgroundColourId,juce::Colour(0xff282622));
    setColour(AlertWindow::outlineColourId,juce::Colour(0xff625649));
    setColour(AlertWindow::textColourId,juce::Colour(0xffefe8dc));
    // The standalone Audio/MIDI settings dialog reads this window colour.
    setColour(ResizableWindow::backgroundColourId,juce::Colour(0xff282622));
}
AlertWindow* ByodLNF::createAlertWindow(const String& title,const String& message,
    const String& button1,const String& button2,const String& button3,MessageBoxIconType,
    int numButtons,Component* associated)
{
    // Use JUCE's established button/result/keyboard mappings. Strip only
    // the oversized decorative icon and V4's extra window padding.
    auto* w=LookAndFeel_V2::createAlertWindow(title,message,button1,button2,button3,
        MessageBoxIconType::NoIcon,numButtons,associated);
    w->setColour(AlertWindow::backgroundColourId,findColour(AlertWindow::backgroundColourId));
    w->setColour(AlertWindow::outlineColourId,findColour(AlertWindow::outlineColourId));
    w->setColour(AlertWindow::textColourId,findColour(AlertWindow::textColourId));
    return w;
}
void ByodLNF::drawAlertBox(Graphics& g,AlertWindow& alert,const juce::Rectangle<int>& textArea,TextLayout& layout)
{
    g.fillAll(alert.findColour(AlertWindow::backgroundColourId));
    g.setColour(alert.findColour(AlertWindow::outlineColourId));
    g.drawRoundedRectangle(alert.getLocalBounds().toFloat().reduced(.5f),4.f,1.f);
    g.setColour(alert.findColour(AlertWindow::textColourId));
    layout.draw(g,textArea.toFloat().reduced(5.f,2.f));
}
Font ByodLNF::getAlertWindowTitleFont() { return ToneLabUi::font(18.f,true); }
Font ByodLNF::getAlertWindowMessageFont() { return ToneLabUi::font(16.f); }
Font ByodLNF::getAlertWindowFont() { return ToneLabUi::font(14.f); }
Font ByodLNF::getComboBoxFont (ComboBox& box)
{
    return ToneLabUi::font (juce::jmin (15.0f, float (box.getHeight()) * 0.58f), true);
}

//==================================================================
ProcessorLNF::ProcessorLNF()
{
    setColour (ComboBox::backgroundColourId, Colours::transparentBlack);
    setColour (ComboBox::outlineColourId, Colours::darkgrey);
}

void ProcessorLNF::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (1, 1, juce::jmax(1,box.getWidth() - 21), box.getHeight() - 2);
    label.setFont (getComboBoxFont (box).boldened());
    label.setJustificationType (Justification::centred);
}

void ProcessorLNF::drawComboBox (Graphics& g, int width, int height, bool down, int bx, int by, int bw, int bh, ComboBox& box)
{
    ByodLNF::drawComboBox(g,width,height,down,bx,by,bw,bh,box);
}

Font ProcessorLNF::getComboBoxFont (ComboBox& box)
{
    const auto textWidth = juce::jmax(1,box.getWidth() - 22);
    auto font = ToneLabUi::font (float (box.getHeight()) * 0.55f);
    while (font.getStringWidth (box.getText()) > textWidth && font.getHeight() > 8.0f)
        font = ToneLabUi::font (font.getHeight() - 0.5f);

    return font;
}

Slider::SliderLayout ProcessorLNF::getSliderLayout (Slider& slider)
{
    auto layout = ByodLNF::getSliderLayout (slider);

    auto labelWidth = slider.isVertical() ? slider.getWidth() : slider.proportionOfWidth (labelWidthPct);
    auto centre = layout.textBoxBounds.getCentre();
    layout.textBoxBounds = layout.textBoxBounds.withWidth (labelWidth)
                               .withCentre (centre);

    return layout;
}

class LabelWithCustomEditor : public Label
{
public:
    LabelWithCustomEditor() : Label ({}, {}) {}

    std::function<void (TextEditor&)> customiseEditor = [] (TextEditor&) {};

    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override {}

    TextEditor* createEditorComponent() override
    {
        auto* editor = Label::createEditorComponent();

        if (editor != nullptr)
            customiseEditor (*editor);

        return editor;
    }
};

Label* ProcessorLNF::createSliderTextBox (Slider& slider)
{
    auto l = new LabelWithCustomEditor();

    l->setFont(ToneLabUi::font(float(slider.getTextBoxHeight())*0.85f));
    l->setJustificationType (Justification::centred);
    l->setKeyboardType (TextInputTarget::decimalKeyboard);

    l->setColour (Label::textColourId, slider.findColour (Slider::textBoxTextColourId));
    l->setColour (Label::textWhenEditingColourId, slider.findColour (Slider::textBoxTextColourId));
    l->setColour (Label::backgroundColourId, slider.findColour (Slider::textBoxBackgroundColourId));
    l->setColour (Label::outlineColourId, slider.findColour (Slider::textBoxOutlineColourId));
    l->setColour (TextEditor::textColourId, slider.findColour (Slider::textBoxTextColourId));
    l->setColour (TextEditor::backgroundColourId, slider.findColour (Slider::textBoxBackgroundColourId).withAlpha (1.0f));
    l->setColour (TextEditor::outlineColourId, slider.findColour (Slider::textBoxOutlineColourId));
    l->setColour (TextEditor::highlightColourId, slider.findColour (Slider::textBoxHighlightColourId));

    l->customiseEditor = [&] (TextEditor& ed)
    {
        ed.setFont(ToneLabUi::font(float(slider.getTextBoxHeight())*0.85f));
        ed.setJustification (Justification::centred);

        ed.setColour (TextEditor::backgroundColourId, Colours::transparentWhite);
        ed.setColour (TextEditor::focusedOutlineColourId, Colours::transparentWhite);
        ed.setColour (TextEditor::highlightedTextColourId, slider.findColour (Slider::textBoxHighlightColourId).contrasting());
        ed.setColour (CaretComponent::caretColourId, slider.findColour (Slider::textBoxHighlightColourId).withAlpha (0.9f));
    };

    return l;
}

Font ProcessorLNF::getLabelFont (Label& label)
{
    auto* labelParent = dynamic_cast<Slider*> (label.getParentComponent());
    if (labelParent == nullptr)
        return ByodLNF::getLabelFont (label);

    const auto textWidth = label.getWidth() - 2;
    auto font = ToneLabUi::font (float (label.getHeight()) * 0.90f);
    while (font.getStringWidth (label.getText()) > textWidth && font.getHeight() > 8.0f)
        font = ToneLabUi::font (font.getHeight() - 0.5f);

    return font;
}

void ProcessorLNF::drawLabel (Graphics& g, Label& label)
{
    g.fillAll (label.findColour (Label::backgroundColourId));

    if (! label.isBeingEdited())
    {
        auto alpha = label.isEnabled() ? 1.0f : 0.5f;
        const Font font (getLabelFont (label));

        g.setColour (label.findColour (Label::textColourId).withMultipliedAlpha (alpha));
        g.setFont (font);

        auto textArea = getLabelBorderSize (label).subtractedFrom (label.getLocalBounds());

        g.drawFittedText (label.getText(), textArea, label.getJustificationType(), jmax (1, (int) ((float) textArea.getHeight() / font.getHeight())), label.getMinimumHorizontalScale());

        g.setColour (label.findColour (Label::outlineColourId).withMultipliedAlpha (alpha));
    }
    else if (label.isEnabled())
    {
        g.setColour (label.findColour (Label::outlineColourId));
    }

    g.drawRoundedRectangle (label.getLocalBounds().toFloat().reduced (0.5f), 3.0f, 1.0f);
}

std::unique_ptr<ModulatableSlider> ProcessorLNF::createSlider (const chowdsp::FloatParameter& param,
                                                               const chowdsp::HostContextProvider& hostContextProvider) const
{
    return std::make_unique<ModulatableSlider> (param, hostContextProvider);
}

//==================================================================
int BottomBarLNF::getNameWidth (int height, const String& text)
{
    Font f = getFontForSliderHeight (height);
    return f.getStringWidth (text);
}

Font BottomBarLNF::getFontForSliderHeight (int height)
{
    return ToneLabUi::font (jmin (float (height) * 0.5f, 17.0f));
}

void BottomBarLNF::drawRotarySlider (Graphics& g, int x, int y, int, int height, float, const float, const float, Slider& slider)
{
    g.setColour (Colours::white); // @TODO: make colour selectable
    g.setFont (getFontForSliderHeight (height).boldened());

    String text = slider.getName() + ": ";
    int width = getNameWidth (height, text);
    g.drawFittedText (text, x, y, width, height, Justification::right, 1);
}

Slider::SliderLayout BottomBarLNF::getSliderLayout (Slider& slider)
{
    const auto fullWidth = slider.getWidth();
    const auto nameTextWidth = getNameWidth (slider.getHeight(), slider.getName() + ":_");
    const auto labelTextWidth = getNameWidth (slider.getHeight(), "_______");
    static constexpr int middlePadding = 5;
    const auto sidePadding = (fullWidth - (nameTextWidth + middlePadding + labelTextWidth)) / 2;

    auto layout = LookAndFeel_V4::getSliderLayout (slider);
    auto centeredSliderBounds = slider.getLocalBounds().withSizeKeepingCentre (fullWidth - 2 * sidePadding, slider.getHeight());
    layout.sliderBounds = centeredSliderBounds.removeFromLeft (nameTextWidth);
    layout.textBoxBounds = centeredSliderBounds;

    return layout;
}

Label* BottomBarLNF::createSliderTextBox (Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setInterceptsMouseClicks (false, false);
    label->setColour (Label::outlineColourId, Colours::transparentBlack);
    label->setColour (Label::outlineWhenEditingColourId, Colours::transparentBlack);
    label->setColour (TextEditor::backgroundColourId, Colours::red);
    label->setJustificationType (Justification::left);
    label->setFont (getFontForSliderHeight (slider.getHeight()).boldened());

    label->onEditorShow = [label]
    {
        if (auto* editor = label->getCurrentTextEditor())
        {
            editor->setBounds (label->getLocalBounds().withHeight (label->getHeight() - 3));
            editor->setColour (CaretComponent::caretColourId, Colour (0xFFC954D4));
            editor->setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
            editor->setJustification (Justification::left);
            editor->applyFontToAllText (getFontForSliderHeight (editor->getHeight()).boldened());
        }
    };

    return label;
}
