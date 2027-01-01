#pragma once
#include <pch.h>

// Native vector drawing only. These helpers never mutate control values or DSP state.
namespace ToneLabSkin {
inline juce::Colour amber(){return juce::Colour(0xffd8b77f);}
inline juce::Colour ivory(){return juce::Colour(0xfff1e8d8);}
inline juce::Colour warning(){return juce::Colour(0xffed6658);}
inline juce::Colour neutral(){return juce::Colour(0xff8d806b);}
inline juce::Colour selectedInk(){return juce::Colour(0xff22180e);}
inline juce::Colour accentFor(juce::Colour c,bool selected)
{
    // Preserve explicit record/warning reds. An ordinary selected control uses gold.
    const auto red=c.getRed(),green=c.getGreen(),blue=c.getBlue();
    if(red>green*1.45f && red>blue*1.25f && red>100 && c.getSaturation()>0.30f)
        return warning();
    if(selected) return amber();
    // Deliberate gold-colored action (save); green/blue neutral action colors are not selection.
    if(red>green && green>blue*1.24f && red>100 && c.getSaturation()>0.25f)
        return amber();
    return neutral();
}
inline void buttonSurface(juce::Graphics& g,juce::Rectangle<float> r,juce::Colour accent,
                          bool enabled,bool hover,bool down,bool selected,bool focused=false)
{
    if(r.getWidth()<6.f || r.getHeight()<6.f) return;
    const float a=enabled?1.f:.42f;
    // The supplied PAGINATION crop: fully rounded charcoal caps, soft lifted shadow,
    // one restrained champagne-gold selected cap. No continuous gold border.
    auto face=r.reduced(1.7f).withTrimmedBottom(2.f);
    if(down)face=face.translated(0.f,1.f);
    const auto radius=juce::jmin(face.getWidth(),face.getHeight())*.50f;
    g.setColour(juce::Colours::black.withAlpha(.33f*a));
    g.fillRoundedRectangle(face.expanded(1.f).translated(0.f,2.f),radius+1.f);
    g.setColour(juce::Colours::black.withAlpha(.67f*a));
    g.fillRoundedRectangle(face.translated(0.f,1.7f),radius);
    const bool champagne=selected&&accent==amber();
    auto top=juce::Colour(down?0xff282827:0xff424241);
    auto bottom=juce::Colour(down?0xff292928:0xff292928);
    if(champagne){top=juce::Colour(down?0xffb49a71:0xffcdb58b);bottom=juce::Colour(0xffae9064);}
    else if(selected){top=top.interpolatedWith(accent,.42f);bottom=bottom.interpolatedWith(accent,.30f);}
    else if(accent==warning()){top=top.interpolatedWith(accent,.32f);bottom=bottom.interpolatedWith(accent,.19f);}
    if(hover&&enabled&&!down)top=top.brighter(.07f);
    g.setGradientFill(juce::ColourGradient(top.withMultipliedAlpha(a),face.getX(),face.getY(),
        bottom.withMultipliedAlpha(a),face.getX(),face.getBottom(),false));
    g.fillRoundedRectangle(face,radius);
    auto rimTop=champagne?juce::Colour(0xffecd7ad):juce::Colour(0xff6b6a68);
    auto rimBottom=champagne?juce::Colour(0xff80694b):juce::Colour(0xff191918);
    if(down)std::swap(rimTop,rimBottom);
    g.setGradientFill(juce::ColourGradient(rimTop.withMultipliedAlpha(.70f*a),face.getX(),face.getY(),
         rimBottom.withMultipliedAlpha(a),face.getX(),face.getBottom(),false));
    g.drawRoundedRectangle(face,radius,1.f);
    if(focused){g.setColour(accent.withMultipliedAlpha(a));g.drawRoundedRectangle(face.reduced(1.5f),juce::jmax(1.f,radius-1.5f),1.2f);}
}
inline void well(juce::Graphics& g,juce::Rectangle<float> r,float radius=3.f)
{
    if(r.isEmpty())return;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0b0a08),r.getX(),r.getY(),
        juce::Colour(0xff1c1914),r.getX(),r.getBottom(),false));
    g.fillRoundedRectangle(r,radius);
    g.setColour(juce::Colour(0xff4b4235));g.drawRoundedRectangle(r.reduced(.5f),radius,.8f);
}
inline void gauge(juce::Graphics& g,juce::Rectangle<float> r,float fraction,bool clipping,bool horizontal=true,
                  bool enabled=true)
{
    if(r.getWidth()<3.f || r.getHeight()<3.f)return;
    const auto rad=juce::jmin(3.f,juce::jmin(r.getWidth(),r.getHeight())*.45f);
    well(g,r,rad);
    auto fill=r.reduced(1.5f);
    fraction=std::isfinite(fraction)?juce::jlimit(0.f,1.f,fraction):0.f;
    if(horizontal) fill=fill.withWidth(fill.getWidth()*fraction);
    else fill=fill.withTop(fill.getBottom()-fill.getHeight()*fraction);
    if(fill.isEmpty())return;
    auto c=(clipping?warning():amber()).withMultipliedAlpha(enabled?1.f:.42f);
    g.setGradientFill(juce::ColourGradient(c.brighter(.18f),fill.getX(),fill.getY(),
        c.darker(.15f),fill.getX(),fill.getBottom(),false));
    g.fillRoundedRectangle(fill,juce::jmin(2.f,juce::jmin(fill.getWidth(),fill.getHeight())*.45f));
}
inline void linear(juce::Graphics& g,int x,int y,int w,int h,bool horizontal,float pos,float modPos,bool enabled)
{
    if(w<4 || h<4)return;
    auto r=juce::Rectangle<float>(float(x),float(y),float(w),float(h));
    const auto thickness=juce::jmin(8.f,(horizontal?r.getHeight():r.getWidth())*.55f);
    auto track=horizontal?r.withHeight(thickness).withCentre(r.getCentre()):r.withWidth(thickness).withCentre(r.getCentre());
    const auto origin=horizontal?r.getX():r.getY(), size=horizontal?r.getWidth():r.getHeight();
    pos=std::isfinite(pos)?juce::jlimit(origin,origin+size,pos):origin;
    modPos=std::isfinite(modPos)?juce::jlimit(origin,origin+size,modPos):pos;
    const auto f=(modPos-origin)/size;
    gauge(g,track,horizontal?f:1.f-f,false,horizontal,enabled);
    auto thumb=horizontal?juce::Rectangle<float>(juce::jmin(11.f,r.getWidth()),juce::jmin(18.f,r.getHeight())):
        juce::Rectangle<float>(juce::jmin(18.f,r.getWidth()),juce::jmin(11.f,r.getHeight()));
    const auto cy=r.getCentreY(),cx=r.getCentreX();
    const auto tx=horizontal?juce::jlimit(r.getX()+thumb.getWidth()*.5f,r.getRight()-thumb.getWidth()*.5f,pos):cx;
    const auto ty=horizontal?cy:juce::jlimit(r.getY()+thumb.getHeight()*.5f,r.getBottom()-thumb.getHeight()*.5f,pos);
    thumb=thumb.withCentre({tx,ty});
    const float a=enabled?1.f:.42f;
    g.setColour(juce::Colour(0xff090a0b).withMultipliedAlpha(a));g.fillRoundedRectangle(thumb.translated(0.f,1.f),3.f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffeed7a6).withMultipliedAlpha(a),thumb.getX(),thumb.getY(),
        juce::Colour(0xff887042).withMultipliedAlpha(a),thumb.getX(),thumb.getBottom(),false));
    g.fillRoundedRectangle(thumb,3.f);
    g.setColour(juce::Colour(0xfff3dcb3).withMultipliedAlpha(a));g.drawRoundedRectangle(thumb.reduced(.5f),3.f,.8f);
    // Dark index mark distinguishes the physical thumb from the filled modulation track.
    g.setColour(juce::Colour(0xff523e26).withMultipliedAlpha(a));
    if(horizontal)g.drawVerticalLine(int(tx),thumb.getY()+4.f,thumb.getBottom()-4.f);
    else g.drawHorizontalLine(int(ty),thumb.getX()+4.f,thumb.getRight()-4.f);
}
inline void toggle(juce::Graphics& g,juce::Rectangle<float> r,bool on,bool enabled,bool hover,bool down,bool focused)
{
    well(g,r,3.f);
    auto face=r.reduced(2.f);
    buttonSurface(g,face,on?amber():neutral(),enabled,hover,down,on,focused);
    if(on)
    {
        // A visible check as well as gold lighting communicates ON without relying on colour.
        juce::Path tick;
        tick.startNewSubPath(face.getX()+face.getWidth()*.25f,face.getCentreY());
        tick.lineTo(face.getX()+face.getWidth()*.44f,face.getY()+face.getHeight()*.70f);
        tick.lineTo(face.getX()+face.getWidth()*.77f,face.getY()+face.getHeight()*.27f);
        g.setColour(selectedInk().withMultipliedAlpha(enabled?1.f:.42f));
        g.strokePath(tick,juce::PathStrokeType(1.8f));
    }
}
}
