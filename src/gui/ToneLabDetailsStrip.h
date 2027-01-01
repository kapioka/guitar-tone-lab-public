// Explicitly visible controls for the original popup-only parameters. No DSP changes.
#pragma once
#include "gui/ToneLabUiSupport.h"
#include "processors/BaseProcessor.h"
class ToneLabDetailsStrip : public juce::Component
{
    using VTS = juce::AudioProcessorValueTreeState;
    struct Control : public juce::Component
    {
        juce::Label caption;
        juce::ComboBox choice;
        juce::ToggleButton toggle;
        std::unique_ptr<VTS::ComboBoxAttachment> choiceAttachment;
        std::unique_ptr<VTS::ButtonAttachment> boolAttachment;
        bool isChoice = false;
        Control (VTS& vts, juce::RangedAudioParameter& param,
                 chowdsp::HostContextProvider& hostContext)
        {
            setComponentID (param.paramID);
            const auto text = ToneLabUi::label (param.name);
            setName (text);
            caption.setText (text, juce::dontSendNotification);
            caption.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (caption);
            if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (&param))
            {
                isChoice = true;
                choice.setName (text);
                choice.setTooltip (text);
                choice.addItemList (ToneLabUi::choices (p->choices), 1);
                choice.setScrollWheelEnabled (false);
                addAndMakeVisible (choice);
                hostContext.registerParameterComponent (choice, param);
                choiceAttachment = std::make_unique<VTS::ComboBoxAttachment> (vts, param.paramID, choice);
            }
            else if (dynamic_cast<juce::AudioParameterBool*> (&param) != nullptr)
            {
                toggle.setName (text);
                toggle.setButtonText (ToneLabUi::label ("On"));
                toggle.setTooltip (text);
                addAndMakeVisible (toggle);
                hostContext.registerParameterComponent (toggle, param);
                boolAttachment = std::make_unique<VTS::ButtonAttachment> (vts, param.paramID, toggle);
            }
        }
        void setColours (juce::Colour fg)
        {
            caption.setColour (juce::Label::textColourId, fg);
            choice.setColour (juce::ComboBox::outlineColourId, fg);
            choice.setColour (juce::ComboBox::textColourId, fg);
            choice.setColour (juce::ComboBox::arrowColourId, fg);
            toggle.setColour (juce::ToggleButton::textColourId, fg);
            toggle.setColour (juce::ToggleButton::tickColourId, ToneLabUi::powerOn());
            toggle.setColour (juce::ToggleButton::tickDisabledColourId, ToneLabUi::powerOff());
        }
        void resized() override
        {
            auto b = getLocalBounds().reduced (2, 0);
            const auto labelHeight = juce::jmax (10, juce::jmin (18, b.getHeight() / 2));
            caption.setFont (ToneLabUi::font (float (labelHeight) * 0.94f));
            caption.setBounds (b.removeFromTop (labelHeight));
            if (isChoice) choice.setBounds (b.reduced (0, 1));
            else toggle.setBounds (b.reduced (2, 0));
        }
    };
    juce::OwnedArray<Control> controls;
public:
    ToneLabDetailsStrip (BaseProcessor& proc, chowdsp::HostContextProvider& context)
    {
        for (const auto& id : proc.getVisiblePopupParameterIDs())
        {
            auto* parameter = proc.getVTS().getParameter (id);
            if (parameter == nullptr || (dynamic_cast<juce::AudioParameterChoice*> (parameter) == nullptr
                 && dynamic_cast<juce::AudioParameterBool*> (parameter) == nullptr)) continue;
            auto* control = controls.add (std::make_unique<Control> (proc.getVTS(), *parameter, context));
            addAndMakeVisible (control);
        }
    }
    bool hasOptions() const noexcept { return ! controls.isEmpty(); }
    void setColours (juce::Colour colour) { for (auto* control : controls) control->setColours (colour); }
    void toggleParamsEnabled (const std::vector<juce::String>& ids, bool enable)
    {
        for (auto* control : controls)
            if (std::find (ids.begin(), ids.end(), control->getComponentID()) != ids.end()) control->setEnabled (enable);
    }
    void resized() override
    {
        auto b = getLocalBounds();
        for (int i = 0; i < controls.size(); ++i)
            controls[i]->setBounds (b.removeFromLeft (b.getWidth() / (controls.size() - i)));
    }
};
