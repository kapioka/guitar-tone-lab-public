#pragma once

#include <pch.h>
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/ToneLabHardwareSkin.h"

using ButtonAttachment = AudioProcessorValueTreeState::ButtonAttachment;

class PowerButton : public Component
{
public:
    explicit PowerButton (const Colour& powerColour) : button ("", DrawableButton::ImageStretched)
    {
        button.setColour (DrawableButton::backgroundColourId, Colour (0xFF273039));
        button.setColour (DrawableButton::backgroundOnColourId, Colour (0xFF273039));

        addAndMakeVisible (button);
        button.setClickingTogglesState (true);

        button.onStateChange = [this]
        { enableDisable(); };

        setupPowerButton (powerColour);
    }

    void setupPowerButton (const Colour& powerColour)
    {
        auto onImage = Drawable::createFromImageData (BinaryData::PowerButton_svg, BinaryData::PowerButton_svgSize);
        auto offImage = onImage->createCopy();

        juce::ignoreUnused (powerColour);
        onImage->replaceColour (Colours::black, ToneLabUi::powerOn());
        offImage->replaceColour (Colours::black, ToneLabUi::powerOff());
        button.setImages (offImage.get(), offImage.get(), onImage.get(), offImage.get(), onImage.get(), onImage.get(), offImage.get());
    }

    void resized() override
    {
        auto dim = int ((float) jmin (getWidth(), getHeight()) * 0.6f);
        auto centre = getLocalBounds().getCentre();
        auto topLeft = centre.translated (-dim / 2, -dim / 2);

        button.setBounds (topLeft.x, topLeft.y, dim, dim);
    }

    void attachButton (AudioProcessorValueTreeState& vts, const String& paramID)
    {
        powerAttach = std::make_unique<ButtonAttachment> (vts, paramID, button);
    }

    void setEnableDisableComps (const std::initializer_list<Component*>& comps)
    {
        enableDisableComps = Array<Component*> (comps);
        enableDisable();
    }

    void enableDisable()
    {
        bool shouldBeEnabled = button.getToggleState();
        button.setTitle (shouldBeEnabled ? juce::String::fromUTF8("電源オン") : juce::String::fromUTF8("電源オフ"));
        button.setTooltip (shouldBeEnabled ? juce::String::fromUTF8("電源オン（押すとオフ）") : juce::String::fromUTF8("電源オフ（押すとオン）"));

        for (auto* c : enableDisableComps)
            c->setEnabled (shouldBeEnabled);
    }

private:
    class HardwarePowerButton final : public DrawableButton
    {
    public:
        using DrawableButton::DrawableButton;
        void paintButton(juce::Graphics& g,bool hover,bool down) override
        {
            const auto on=getToggleState();
            ToneLabSkin::buttonSurface(g,getLocalBounds().toFloat(),
                on?ToneLabSkin::amber():ToneLabSkin::neutral(),isEnabled(),hover,down,on,hasKeyboardFocus(true));
            auto r=getLocalBounds().toFloat();
            const auto d=juce::jmin(r.getWidth(),r.getHeight())*.50f;
            const auto c=r.getCentre();
            juce::Path glyph;
            glyph.addCentredArc(c.x,c.y,d*.42f,d*.42f,0.f,.6f,juce::MathConstants<float>::twoPi-.6f,true);
            glyph.startNewSubPath(c.x,c.y-d*.53f);
            glyph.lineTo(c.x,c.y-d*.04f);
            g.setColour((on?ToneLabSkin::selectedInk():juce::Colour(0xffa5a39d)).withMultipliedAlpha(isEnabled()?1.f:.42f));
            g.strokePath(glyph,juce::PathStrokeType(1.5f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        }
    };
    HardwarePowerButton button;
    std::unique_ptr<ButtonAttachment> powerAttach;

    Array<Component*> enableDisableComps;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PowerButton)
};
