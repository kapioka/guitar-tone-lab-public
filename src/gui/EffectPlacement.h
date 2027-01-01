// Presentation-only tile placement: existing preset coordinates are not moved.
#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
#include <span>
namespace EffectPlacement {
struct Rect { int x=0,y=0,w=0,h=0; };
constexpr int64_t overlap(Rect a,Rect b) noexcept
{
    const auto w=std::max(0,std::min(a.x+a.w,b.x+b.w)-std::max(a.x,b.x));
    const auto h=std::max(0,std::min(a.y+a.h,b.y+b.h)-std::max(a.y,b.y));
    return int64_t(w)*h;
}
inline Rect choose(int boardW,int boardH,int tileW,int tileH,int desiredCentreX,int desiredCentreY,std::span<const Rect> occupied) noexcept
{
    tileW=std::max(1,tileW);tileH=std::max(1,tileH);
    const int maxX=std::max(0,boardW-tileW),maxY=std::max(0,boardH-tileH);
    const int prefX=std::clamp(desiredCentreX-tileW/2,0,maxX),prefY=std::clamp(desiredCentreY-tileH/2,0,maxY);
    Rect best{prefX,prefY,tileW,tileH};int64_t bestOverlap=std::numeric_limits<int64_t>::max(),bestDist=bestOverlap;
    auto consider=[&](int x,int y){
        x=std::clamp(x,0,maxX);y=std::clamp(y,0,maxY);Rect r{x,y,tileW,tileH};int64_t sum=0;
        for(auto other:occupied)sum+=overlap(r,other);
        const auto dx=int64_t(x)-prefX,dy=int64_t(y)-prefY,dist=dx*dx+dy*dy;
        if(sum<bestOverlap||(sum==bestOverlap&&dist<bestDist)){best=r;bestOverlap=sum;bestDist=dist;}
    };
    consider(prefX,prefY);if(bestOverlap==0)return best;
    for(auto other:occupied){consider(other.x-tileW-8,other.y);consider(other.x+other.w+8,other.y);consider(other.x,other.y-tileH-8);consider(other.x,other.y+other.h+8);}
    const int sx=std::max(20,tileW/2),sy=std::max(20,tileH/2);
    for(int y=0;;y=std::min(maxY,y+sy)){
        for(int x=0;;x=std::min(maxX,x+sx)){consider(x,y);if(x==maxX)break;}
        if(y==maxY)break;
    }
    return best;
}
}
