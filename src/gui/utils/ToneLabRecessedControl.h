#pragma once
#include "ToneLabHardwareSkin.h"

namespace ToneLabSkin {
// Opt-in for physical performance/transport switches. The property has no other consumer;
// it never changes a Button's toggle policy, parameter attachments, storage or callbacks.
inline void markRaisedControl(juce::Button& b)
{
    b.getProperties().set("toneLabRaisedControl",true);
}
inline bool isRaisedControl(const juce::Button& b)
{
    return bool(b.getProperties().getWithDefault("toneLabRaisedControl",false));
}
inline void recessedSurface(juce::Graphics& g,juce::Rectangle<float> r,juce::Colour accent,
                            bool enabled,bool hover,bool down,bool selected,bool focused=false)
{
    if(r.getWidth()<6.f||r.getHeight()<6.f)return;
    const auto a=enabled?1.f:.42f;
    auto outer=r.reduced(1.0f);
    const auto rd=juce::jmin(10.f,outer.getHeight()*.40f);
    // Invert the exposed bevel: dark at top/left, lighter at bottom/right.
    // The cavity stays physically recessed even on hover and while activated.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff090806).withMultipliedAlpha(a),outer.getX(),outer.getY(),
        juce::Colour(0xff464643).withMultipliedAlpha(a),outer.getRight(),outer.getBottom(),false));
    g.fillRoundedRectangle(outer,rd);
    auto cavity=outer.reduced(1.65f);
    const auto innerRd=juce::jmax(1.f,rd-1.6f);
    auto top=juce::Colour(down?0xff141412:0xff21211f);
    auto bottom=juce::Colour(down?0xff252523:0xff30302d);
    if(hover&&enabled&&!down)bottom=bottom.brighter(.16f);
    if(selected){top=top.interpolatedWith(accent,.17f);bottom=bottom.interpolatedWith(accent,.23f);}
    g.setGradientFill(juce::ColourGradient(top.withMultipliedAlpha(a),cavity.getX(),cavity.getY(),
        bottom.withMultipliedAlpha(a),cavity.getX(),cavity.getBottom(),false));
    g.fillRoundedRectangle(cavity,innerRd);
    // Top and left inner shadows are clipped to the cavity; no faux raised top highlight.
    {
        juce::Graphics::ScopedSaveState ss(g);juce::Path mask;mask.addRoundedRectangle(cavity,innerRd);
        g.reduceClipRegion(mask);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withMultipliedAlpha(.75f*a),cavity.getX(),cavity.getY(),
             juce::Colours::transparentBlack,cavity.getX(),cavity.getY()+juce::jmin(6.f,cavity.getHeight()*.28f),false));
        g.fillRect(cavity);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withMultipliedAlpha(.52f*a),cavity.getX(),cavity.getY(),
             juce::Colours::transparentBlack,cavity.getX()+juce::jmin(5.f,cavity.getWidth()*.15f),cavity.getY(),false));
        g.fillRect(cavity);
    }
    if(selected||focused||accent==warning())
    {
        g.setColour(accent.withMultipliedAlpha((focused?1.f:selected?.57f:.80f)*a));
        g.drawRoundedRectangle(cavity.reduced(.4f),innerRd,focused?1.4f:1.f);
    }
}
}
