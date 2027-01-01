// Compact patch diagram. Uses the real audio connection snapshot and stable IDs.
#pragma once
#include "gui/ToneLabUiSupport.h"
#include "live/LiveControlAccess.h"
#include <map>

class RoutingMiniMap final : public juce::Component
{
public:
    std::function<void(int)> onSelect;
    int minimumWidth()const{return juce::jmax(320,int(nodes.size())*118+12);}
    int diagramHeight()const{return graph.loops.empty()?66:114;}
    void update(const ToneLabLiveControls::Snapshot& snapshot)
    {
        graph=snapshot.routing;nodes.clear();
        nodes.push_back({ToneLabRouting::input,juce::String::fromUTF8("入力"),false});
        for(const auto& p:snapshot.pedals)
        {
            bool wet=false;juce::String name=ToneLabUi::processor(p.name);
            for(const auto& loop:graph.loops)
            {
                if(std::find(loop.wetNodes.begin(),loop.wetNodes.end(),p.index)!=loop.wetNodes.end())wet=true;
                if(p.index==loop.send&&p.name=="Clean Gain")name="SEND";
                if(p.index==loop.mixer)name="RETURN";
            }
            nodes.push_back({p.index,name,wet});
        }
        nodes.push_back({ToneLabRouting::output,juce::String::fromUTF8("出力"),false});
        // Place dependencies first regardless of the order in which the user
        // dragged cables. In particular the RETURN cannot precede the wet leg.
        std::vector<Node> ordered;
        auto pending=nodes;
        while(!pending.empty())
        {
            auto ready=std::find_if(pending.begin(),pending.end(),[&](const Node& node)
            {
                if(node.id==ToneLabRouting::output&&pending.size()>1)return false;
                return std::none_of(graph.edges.begin(),graph.edges.end(),[&](const ToneLabRouting::Edge& edge)
                {
                    return edge.to==node.id&&std::any_of(pending.begin(),pending.end(),[&](const Node& other){return other.id==edge.from;});
                });
            });
            if(ready==pending.end()){ordered.insert(ordered.end(),pending.begin(),pending.end());break;}
            ordered.push_back(*ready);pending.erase(ready);
        }
        nodes=std::move(ordered);
        repaint();
    }
    void setSelected(int id){if(selected!=id){selected=id;repaint();}}
    void paint(juce::Graphics& g)override
    {
        g.fillAll(juce::Colour(0xFF151416));
        g.setColour(juce::Colour(0xFF665D51));g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1),5.f,1.f);
        if(nodes.empty())return;
        std::map<int,juce::Rectangle<float>> boxes;
        const float width=float(getWidth()-12)/float(nodes.size());
        for(size_t i=0;i<nodes.size();++i)
        {
            auto& node=nodes[i];const float y=node.wet?68.f:21.f;
            boxes[node.id]={6.f+float(i)*width,y,juce::jmax(20.f,width-14.f),30.f};
        }
        for(const auto& e:graph.edges)
        {
            if(boxes.find(e.from)==boxes.end()||boxes.find(e.to)==boxes.end())continue;
            const auto a=boxes[e.from],b=boxes[e.to];
            auto start=juce::Point<float>{a.getRight(),a.getCentreY()},end=juce::Point<float>{b.getX(),b.getCentreY()};
            juce::Path p;p.startNewSubPath(start);
            const float gap=end.x-start.x;
            if(e.role==ToneLabRouting::Role::Dry&&gap>30.f)
            {
                p.lineTo(start.x+5.f,12.f);p.lineTo(end.x-5.f,12.f);p.lineTo(end);
            }
            else if(gap>=0.f)
                p.cubicTo(start.translated(gap*0.45f,0),end.translated(-gap*0.45f,0),end);
            else
            {
                const float y=juce::jmin(start.y,end.y)-14.f;
                p.lineTo(start.x+5.f,y);p.lineTo(end.x-5.f,y);p.lineTo(end);
            }
            auto c=ToneLabRouting::colour(e.role);g.setColour(c);
            g.strokePath(p,juce::PathStrokeType(e.role==ToneLabRouting::Role::Normal?1.8f:3.1f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
            juce::Path arrow;arrow.addTriangle(end,end.translated(-5.f,-3.f),end.translated(-5.f,3.f));g.fillPath(arrow);
            if(e.role==ToneLabRouting::Role::Dry)
            {
                g.setFont(12.f);g.drawFittedText("DRY",int((start.x+end.x)*0.5f)-23,1,46,12,juce::Justification::centred,1);
            }
        }
        for(const auto& node:nodes)
        {
            auto b=boxes[node.id];const bool on=node.id==selected;
            g.setColour(node.wet?juce::Colour(0xFF263C49):juce::Colour(0xFF343033));g.fillRoundedRectangle(b,5.f);
            g.setColour(on?juce::Colour(0xFFE9AF64):node.wet?juce::Colour(0xFF69CBE7):juce::Colour(0xFF867B6D));
            g.drawRoundedRectangle(b,5.f,on?2.f:1.f);
            g.setFont(ToneLabUi::font(13.f,true));g.setColour(juce::Colour(0xFFF2E6D2));
            g.drawFittedText(node.label,b.toNearestInt().reduced(3,1),juce::Justification::centred,2);
        }
    }
    void mouseDown(const juce::MouseEvent& e)override
    {
        if(nodes.empty()||!onSelect)return;
        const float width=float(getWidth()-12)/float(nodes.size());
        for(size_t i=0;i<nodes.size();++i)
        {
            const auto& n=nodes[i];juce::Rectangle<float> b(6.f+float(i)*width,n.wet?68.f:21.f,juce::jmax(20.f,width-14.f),30.f);
            if(n.id>=0&&b.contains(e.position)){onSelect(n.id);return;}
        }
    }
private:
    struct Node{int id;juce::String label;bool wet;};
    std::vector<Node> nodes;ToneLabRouting::Snapshot graph;int selected=ToneLabRouting::invalid;
};
