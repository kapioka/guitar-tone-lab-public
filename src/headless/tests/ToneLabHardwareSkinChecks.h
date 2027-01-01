#pragma once
#include "gui/utils/ToneLabHardwareSkin.h"
#include "gui/utils/ToneLabRecessedControl.h"
#include "gui/utils/LookAndFeels.h"
namespace ToneLabHardwareSkinChecks {
inline void run(juce::UnitTest& t)
{
    t.beginTest("Native hardware skin: enabled, selected, pressed, gold range and red clip");
    auto sample=[](const juce::Image& im,int x,int y){return im.getPixelAt(x,y);};
    auto render=[](auto fn){juce::Image image(juce::Image::RGB,120,36,true);juce::Graphics g(image);fn(g);return image;};
    auto face=[&](bool selected,bool down,bool enabled){return render([&](auto& g){
        ToneLabSkin::buttonSurface(g,{0,0,120,36},selected?ToneLabSkin::amber():ToneLabSkin::neutral(),enabled,false,down,selected);});};
    const auto off=face(false,false,true),on=face(true,false,true),press=face(false,true,true),disabled=face(true,false,false);
    t.expect(sample(off,60,10).getPerceivedBrightness()<.45f);
    t.expect(std::abs(int(sample(off,60,10).getRed())-int(sample(off,60,10).getBlue()))<=12);
    t.expect(sample(on,60,10).getRed()>sample(off,60,10).getRed());
    t.expect(sample(on,60,10).getPerceivedBrightness()>.40f);
    t.expect(sample(on,60,10).getPerceivedBrightness()<.88f);
    t.expect(sample(off,3,3).getPerceivedBrightness()<.08f);
    t.expect(sample(off,60,10).getPerceivedBrightness()>sample(off,3,3).getPerceivedBrightness());
    t.expect(ToneLabSkin::selectedInk().getPerceivedBrightness()<.20f);
    t.expect(sample(off,60,10)!=sample(press,60,10));
    t.expect(sample(on,60,10).getRed()>sample(off,60,10).getRed());
    t.expect(sample(on,60,10).getRed()>sample(disabled,60,10).getRed());
    const auto gauge=render([](auto& g){ToneLabSkin::gauge(g,{5,10,110,14},.45f,false);});
    const auto clip=render([](auto& g){ToneLabSkin::gauge(g,{5,10,110,14},.95f,true);});
    const auto gold=sample(gauge,20,16),red=sample(clip,20,16),unfilled=sample(gauge,100,16);
    t.expect(gold.getRed()>gold.getBlue()&&gold.getGreen()>gold.getBlue());
    t.expect(red.getRed()>1.6f*red.getGreen());
    t.expect(unfilled.getPerceivedBrightness()<gold.getPerceivedBrightness());
    const auto mod=render([](auto& g){ToneLabSkin::linear(g,5,5,110,26,true,34,84,true);});
    t.expect(sample(mod,34,11).getRed()>sample(mod,100,11).getRed());
    const auto toggleOff=render([](auto& g){ToneLabSkin::toggle(g,{5,4,28,28},false,true,false,false,false);});
    const auto toggleOn=render([](auto& g){ToneLabSkin::toggle(g,{5,4,28,28},true,true,false,false,false);});
    t.expect(sample(toggleOn,19,7)!=sample(toggleOff,19,7));
    t.beginTest("Power state amber and explicit warning red");
    t.expect(ToneLabSkin::accentFor(ToneLabSkin::amber(),true)==ToneLabSkin::amber());
    t.expect(ToneLabSkin::accentFor(ToneLabSkin::amber(),false)==ToneLabSkin::amber());
    t.expect(ToneLabSkin::accentFor(ToneLabSkin::warning(),true)==ToneLabSkin::warning());
    t.expect(ToneLabSkin::accentFor(juce::Colour(0xFF333336),false)==ToneLabSkin::neutral());
    t.beginTest("Differentiate recessed settings and raised performance controls");
    auto inset=[&](bool selected,bool down,bool enabled,bool focused=false,bool hover=false){
        return render([&](auto& g){ToneLabSkin::recessedSurface(g,{0,0,120,36},selected?ToneLabSkin::amber():ToneLabSkin::neutral(),enabled,hover,down,selected,focused);});};
    const auto concave=inset(false,false,true), concaveOn=inset(true,false,true), concaveDown=inset(false,true,true),
        concaveDisabled=inset(true,false,false), concaveFocus=inset(false,false,true,true), concaveHover=inset(false,false,true,false,true);
    t.expect(sample(concave,60,5).getPerceivedBrightness()<sample(concave,60,30).getPerceivedBrightness());
    t.expect(sample(off,60,5).getPerceivedBrightness()>sample(off,60,30).getPerceivedBrightness());
    t.expect(sample(concave,60,18)!=sample(off,60,18));
    t.expect(sample(concaveDown,60,26)!=sample(concave,60,26));
    t.expect(sample(concaveOn,60,3).getRed()>sample(concave,60,3).getRed());
    t.expect(sample(concaveOn,60,3).getRed()>sample(concaveDisabled,60,3).getRed());
    t.expect(sample(concaveFocus,60,3)!=sample(concave,60,3));
    t.expect(sample(concaveHover,60,26)!=sample(concave,60,26));
}
}
