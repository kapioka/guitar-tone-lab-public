#pragma once

#include "BYOD.h"
#include "BoardComponent.h"

class BoardViewport : public Viewport,
                      public chowdsp::TrackedByBroadcasters
{
public:
    using SettingID = chowdsp::GlobalPluginSettings::SettingID;

    BoardViewport (AudioProcessorValueTreeState& vts, ProcessorChain& procChain, chowdsp::HostContextProvider& hostContextProvider);

    void resized() override;
    void arrangeNewParallelLoop(BaseProcessor* effect,BaseProcessor* send,BaseProcessor* mixer)
    {
        comp.arrangeNewParallelLoop(effect,send,mixer);
        // Bring the actual new return socket into view, rather than placing it
        // outside the visible portion of the board with no indication.
        // Collapsed group jacks live on the selected source, not the hidden Mixer.
        auto* displayed=comp.findEditorForProcessor(mixer);
        for(auto* e:comp.getEditors())if(e->hasProjectedLoopPorts()&&e->getProcPtr()!=nullptr)
            if(mixer->getEditor()!=nullptr&&mixer->getEditor()->getPort(0,false)->getParentComponent()==e)displayed=e;
        if(auto* editor=displayed)
        {
            auto area=editor->getBoundsInParent();
            auto whole=area;
            if(auto* e=comp.findEditorForProcessor(effect))whole=whole.getUnion(e->getBoundsInParent());
            if(auto* e=comp.findEditorForProcessor(send);e!=nullptr&&e->isVisible())whole=whole.getUnion(e->getBoundsInParent());
            if(whole.getWidth()<=getViewWidth()&&whole.getHeight()<=getViewHeight())area=whole;
            auto x=getViewPositionX(),y=getViewPositionY();
            if(area.getX()<x||area.getRight()>x+getViewWidth())x=area.getCentreX()-getViewWidth()/2;
            if(area.getY()<y||area.getBottom()>y+getViewHeight())y=area.getCentreY()-getViewHeight()/2;
            setViewPosition(juce::jmax(0,x),juce::jmax(0,y));
        }
    }
    void setLoopInternalsVisible(bool visible){comp.setLoopInternalsVisible(visible);}
    void setRoutingCallbacks(std::function<bool()> allowed,std::function<void(const juce::String&)> note){comp.routingAllowed=std::move(allowed);comp.routingNotice=std::move(note);}
    void setEditSelectionCallback(std::function<void(ProcessorEditor*)> callback){comp.onEditSelection=std::move(callback);}

    void globalSettingChanged (SettingID settingID);

    static constexpr SettingID defaultZoomSettingID = "default_zoom";
    static constexpr SettingID portTooltipsSettingID = "port_tooltips";

private:
    void setScaleFactor (float newScaleFactor);
    void toggleTooltips (bool shouldShow);

    BoardComponent comp;

    DrawableButton plusButton { "", DrawableButton::ImageOnButtonBackground };
    DrawableButton minusButton { "", DrawableButton::ImageOnButtonBackground };

    Label scaleLabel;
    TextButton addEffect;
    Value scaleFactor { 1.0f };

    std::optional<TooltipWindow> tooltips;

    chowdsp::SharedPluginSettings pluginSettings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BoardViewport)
};
