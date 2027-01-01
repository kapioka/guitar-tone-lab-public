#include "ModulatableSlider.h"
#include "ToneLabHardwareSkin.h"
#include "LookAndFeels.h"

ModulatableSlider::ModulatableSlider (const chowdsp::FloatParameter& p, const chowdsp::HostContextProvider& hcp) : param (p),
                                                                                                                   hostContextProvider (hcp)
{
    if (hostContextProvider.supportsParameterModulation())
        startTimerHz (32);
}

void ModulatableSlider::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float modSliderPos)
{
    int diameter = (width > height) ? height : width;
    if (diameter < 16)
        return;

    juce::Point<float> centre ((float) x + std::floor ((float) width * 0.5f + 0.5f), (float) y + std::floor ((float) height * 0.5f + 0.5f));
    diameter -= (diameter % 2 == 1) ? 3 : 2;
    float radius = (float) diameter * 0.5f;
    x = int (centre.x - radius);
    y = int (centre.y - radius);

    const auto bounds = juce::Rectangle<int> (x, y, diameter, diameter).toFloat();

    auto b = sharedAssets->pointer->getBounds().toFloat();
    sharedAssets->pointer->setTransform (AffineTransform::rotation (MathConstants<float>::twoPi * ((sliderPos - 0.5f) * 300.0f / 360.0f),
                                                                    b.getCentreX(),
                                                                    b.getCentreY()));

    const auto alpha = isEnabled() ? 1.0f : 0.4f;
    auto knobBounds = (bounds * 0.86f).withCentre (centre);
    const auto disc=knobBounds.reduced(1.f);
    g.setColour(juce::Colours::black.withAlpha(.5f*alpha));
    g.fillEllipse(disc.translated(1.f,1.5f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF665B47).withAlpha(alpha),disc.getX(),disc.getY(),
        juce::Colour(0xFF15130F).withAlpha(alpha),disc.getRight(),disc.getBottom(),false));
    g.fillEllipse(disc);
    g.setColour(juce::Colour(0xFFB7A07C).withAlpha(.8f*alpha));g.drawEllipse(disc,.9f);
    const auto face=disc.reduced(juce::jmax(1.f,disc.getWidth()*.09f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF3C372D).withAlpha(alpha),face.getX(),face.getY(),
        juce::Colour(0xFF15130F).withAlpha(alpha),face.getRight(),face.getBottom(),false));
    g.fillEllipse(face);
    sharedAssets->pointer->drawWithin (g, knobBounds, RectanglePlacement::stretchToFit, alpha);

    static constexpr auto rotaryStartAngle = MathConstants<float>::pi * 1.2f;
    static constexpr auto rotaryEndAngle = MathConstants<float>::pi * 2.8f;
    const auto toAngle = rotaryStartAngle + modSliderPos * (rotaryEndAngle - rotaryStartAngle);
    constexpr float arcFactor = 0.9f;

    juce::Path valueArc;
    valueArc.addPieSegment (bounds, rotaryStartAngle, rotaryEndAngle, arcFactor);
    g.setColour (findColour (juce::Slider::trackColourId).withMultipliedAlpha (alpha));
    g.fillPath (valueArc);
    valueArc.clear();

    valueArc.addPieSegment (bounds, rotaryStartAngle, toAngle, arcFactor);
    g.setColour (findColour (juce::Slider::thumbColourId).withMultipliedAlpha (alpha));
    g.fillPath (valueArc);
}

void ModulatableSlider::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float modSliderPos)
{
    ToneLabSkin::linear(g,x,y,width,height,isHorizontal(),sliderPos,modSliderPos,isEnabled());
}

void ModulatableSlider::paint (Graphics& g)
{
    auto& lf = getLookAndFeel();
    auto layout = lf.getSliderLayout (*this);
    const auto sliderRect = layout.sliderBounds;

    modulatedValue = param.getCurrentValue();
    if (isRotary())
    {
        const auto sliderPos = (float) valueToProportionOfLength (getValue());
        const auto modSliderPos = (float) jlimit (0.0, 1.0, valueToProportionOfLength (modulatedValue));
        drawRotarySlider (g,
                          sliderRect.getX(),
                          sliderRect.getY(),
                          sliderRect.getWidth(),
                          sliderRect.getHeight(),
                          sliderPos,
                          modSliderPos);
    }
    else
    {
        const auto normRange = NormalisableRange { getRange() };
        const auto sliderPos = getPositionOfValue (getValue());
        const auto modSliderPos = getPositionOfValue (modulatedValue);
        drawLinearSlider (g,
                          sliderRect.getX(),
                          sliderRect.getY(),
                          sliderRect.getWidth(),
                          sliderRect.getHeight(),
                          sliderPos,
                          modSliderPos);
    }
}

void ModulatableSlider::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        hostContextProvider.showParameterContextPopupMenu (
            param,
            PopupMenu::Options(),
            chowdsp::SharedLNFAllocator {} -> getLookAndFeel<ByodLNF>());
        return;
    }

    Slider::mouseDown (e);
}

void ModulatableSlider::timerCallback()
{
    const auto newModulatedValue = param.getCurrentValue();
    if (std::abs (modulatedValue - newModulatedValue) < 0.01)
        return;

    repaint();
}
