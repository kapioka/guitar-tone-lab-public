#include "CableView.h"
#include "../BoardComponent.h"
#include "CableDrawingHelpers.h"
#include "CableViewConnectionHelper.h"
#include "CableViewPortLocationHelper.h"
#include "processors/chain/ProcessorChainActionHelper.h"

CableView::CableView (BoardComponent& comp) : board (comp), pathTask (*this)
{
    setInterceptsMouseClicks (false, true);
    startTimerHz (36);

    connectionHelper = std::make_unique<CableViewConnectionHelper> (*this, comp);
    portLocationHelper = std::make_unique<CableViewPortLocationHelper> (*this);
}

CableView::~CableView() = default;

ProcessorEditor* CableView::dormantSendAt(const juce::Point<int>& point,const Component* underMouse)const
{
    for(auto* editor:board.getEditors())
        if(editor->isVisible()&&editor->hasDormantPorts())
            if(auto* p=editor->getDormantPort(false);p!=nullptr&&
                p->getBounds().translated(editor->getX(),editor->getY()).expanded(5).contains(point)&&
                (underMouse==nullptr||underMouse==p||underMouse==editor||underMouse==&board))return editor;
    return nullptr;
}
bool CableView::beginDormantSend(ProcessorEditor* editor)
{
    if(editor==nullptr||!editor->hasDormantPorts())return false;
    if(!board.mayEditRouting()){board.showRoutingNotice(juce::String::fromUTF8("配線を変更するには出力OFFにしてください"));return false;}
    if(!ToneLabRouting::canCreateSourcePorts(board.procChain,editor->getProcPtr()))
    {board.showRoutingNotice(juce::String::fromUTF8("現在の分岐が複数です。配線一覧から対象を選択してください"));return false;}
    if(board.onEditSelection)board.onEditSelection(editor);
    pendingDormantSend=editor;repaint();return true;
}
bool CableView::finishDormantSend(const juce::Point<int>& point)
{
    auto* editor=pendingDormantSend.getComponent();pendingDormantSend=nullptr;repaint();
    if(editor==nullptr||!board.mayEditRouting())return false;
    auto* source=editor->getProcPtr();
    auto target=portLocationHelper->getNearestInputPort(point,source);
    if(target.editor==nullptr){board.showRoutingNotice(juce::String::fromUTF8("接続されませんでした。空き音声入力へドラッグしてください"));return false;}
    auto result=board.procChain.getActionHelper().createParallelPorts(source,target.editor->getProcPtr(),target.portIndex,false);
    if(!result){board.showRoutingNotice(juce::String::fromUTF8("空き音声入力または配線を確認してください"));return false;}
    board.arrangeNewParallelLoop(source,result->send,result->mixer);
    board.showRoutingNotice(juce::String::fromUTF8("SEND接続完了。戻りはRETURNへ。"));
    return true;
}
ProcessorEditor* CableView::dormantReturnAt(const juce::Point<int>& point,const BaseProcessor* wet,int wetPort)const
{
    for(auto* editor:board.getEditors())
        if(editor->isVisible()&&editor->hasDormantPorts())
            if(auto* p=editor->getDormantPort(true);p!=nullptr&&
               p->getBounds().translated(editor->getX(),editor->getY()).expanded(5).contains(point)&&
               (ToneLabRouting::validInitialPortConnection(board.procChain,editor->getProcPtr(),const_cast<BaseProcessor*>(wet),wetPort,true)||
                ToneLabRouting::canRepairLegacyReturn(board.procChain,editor->getProcPtr(),const_cast<BaseProcessor*>(wet),wetPort)))return editor;
    return nullptr;
}
bool CableView::completeDormantReturn(ProcessorEditor* source,BaseProcessor* wet,int wetPort)
{
    if(source==nullptr||!board.mayEditRouting())return false;
    auto& helper=board.procChain.getActionHelper();
    auto result=ToneLabRouting::canRepairLegacyReturn(board.procChain,source->getProcPtr(),wet,wetPort)?
        helper.createParallelLoop(wet,true):helper.createParallelPorts(source->getProcPtr(),wet,wetPort,true);
    if(!result)return false;
    board.arrangeNewParallelLoop(source->getProcPtr(),result->send,result->mixer);
    if(board.onEditSelection)board.onEditSelection(source);
    board.showRoutingNotice(juce::String::fromUTF8("RETURN接続完了。SENDから分岐音を送れます。"));
    return true;
}
bool CableView::mouseOverClickablePort()
{
    if (! mousePosition.has_value() || board.isDraggingEditor() || pendingDormantSend!=nullptr)
        return false;

#if ! JUCE_IOS
    if (isDraggingCable)
        return false;
#endif

    if(auto* e=dormantSendAt(*mousePosition,&board);e!=nullptr&&board.mayEditRouting()&&ToneLabRouting::canCreateSourcePorts(board.procChain,e->getProcPtr()))
    {portToPaint=e->getDormantPort(false)->getBounds().getCentre()+e->getPosition();return true;}
    const auto nearestPort = portLocationHelper->getNearestPort (*mousePosition, &board);
    if (nearestPort.editor == nullptr)
        return false;

#if JUCE_IOS
    if (isDraggingCable && nearestPort.isInput)
        return false;

    if (const auto* lastCable = cables.getLast())
    {
        const auto& lastCableInfo = lastCable->connectionInfo;
        if (isDraggingCable && (lastCableInfo.startProc != nearestPort.editor->getProcPtr() || lastCableInfo.startPort != nearestPort.portIndex))
            return false;
    }
#endif

    const auto hoveringNearConnectedInput = nearestPort.isInput && portLocationHelper->isInputPortConnected (nearestPort);
    const auto hoveringNearOutput = ! nearestPort.isInput;
    if (hoveringNearConnectedInput || hoveringNearOutput)
    {
        portToPaint = CableViewPortLocationHelper::getPortLocation (nearestPort);
        return true;
    }

    return false;
}

bool CableView::mouseDraggingOverOutputPort()
{
    if(!mousePosition.has_value())return false;
    if(pendingDormantSend!=nullptr)
    {
        auto target=portLocationHelper->getNearestInputPort(*mousePosition,pendingDormantSend->getProcPtr());
        if(target.editor!=nullptr&&target.editor->getProcPtr()!=&board.procChain.getOutputProcessor()&&
            ToneLabRouting::validInitialPortConnection(board.procChain,pendingDormantSend->getProcPtr(),target.editor->getProcPtr(),target.portIndex,false))
        {portToPaint=CableViewPortLocationHelper::getPortLocation(target);return true;}
        return false;
    }
    if(!isDraggingCable)return false;
    if(board.mayEditRouting())
        if(auto* e=dormantReturnAt(*mousePosition,cables.getLast()->connectionInfo.startProc,cables.getLast()->connectionInfo.startPort))
        {portToPaint=e->getDormantPort(true)->getBounds().getCentre()+e->getPosition();return true;}

    const auto nearestInputPort = portLocationHelper->getNearestInputPort (*mousePosition, cables.getLast()->connectionInfo.startProc);
    if (nearestInputPort.editor != nullptr && nearestInputPort.isInput && ! portLocationHelper->isInputPortConnected (nearestInputPort))
    {
        portToPaint = CableViewPortLocationHelper::getPortLocation (nearestInputPort);
        return true;
    }

    return false;
}

void CableView::paint (Graphics& g)
{
    TRACE_COMPONENT();

    using namespace CableDrawingHelpers;

    if(auto* editor=pendingDormantSend.getComponent();editor!=nullptr&&mousePosition.has_value())
    {
        auto start=(editor->getDormantPort(false)->getBounds().getCentre()+editor->getPosition()).toFloat();
        auto end=mousePosition->toFloat();juce::Path path;path.startNewSubPath(start);
        path.cubicTo(start.translated(65.f,0.f),end.translated(-65.f,0.f),end);
        g.setColour(ToneLabRouting::colour(ToneLabRouting::Role::Send));g.strokePath(path,juce::PathStrokeType(3.f));
    }
    if (portGlow)
    {
        drawCablePortGlow (g, portToPaint, scaleFactor);
    }
}

void CableView::resized()
{
    for (auto* cable : cables)
        cable->setBounds (getLocalBounds());
}

void CableView::mouseMove (const MouseEvent& e)
{
    mousePosition = e.getEventRelativeTo (this).getPosition();
}

void CableView::mouseExit (const MouseEvent&)
{
    mousePosition = std::nullopt;
}

void CableView::mouseDown (const MouseEvent& e)
{
    TRACE_COMPONENT();

    if (e.mods.isAnyModifierKeyDown() || e.mods.isPopupMenu() || e.eventComponent == nullptr)
        return; // not a valid mouse event

    const auto pos=e.getEventRelativeTo(this).getMouseDownPosition();
    if(auto* dormant=dormantSendAt(pos,e.source.getComponentUnderMouse()))
    {if(beginDormantSend(dormant))mousePosition=pos;return;}
    const auto nearestPort = portLocationHelper->getNearestPort (pos, e.source.getComponentUnderMouse());
    if (nearestPort.editor == nullptr)
        return; // no nearest port
    if(!board.mayEditRouting()){board.showRoutingNotice(juce::String::fromUTF8("配線を変更するには出力OFFにしてください"));return;}

    if (nearestPort.isInput)
    {
        connectionHelper->destroyCable (nearestPort.editor->getProcPtr(), nearestPort.portIndex);
    }
    else
    {
        connectionHelper->createCable ({ nearestPort.editor->getProcPtr(), nearestPort.portIndex, nullptr, 0 });
        isDraggingCable = true;
    }
}

void CableView::mouseDrag (const MouseEvent& e)
{
    TRACE_COMPONENT();

    if (e.eventComponent == nullptr)
        return;
    if(pendingDormantSend!=nullptr){mousePosition=e.getEventRelativeTo(this).getPosition();repaint();return;}

    const auto eventCompName = e.eventComponent->getName();
    if (sst::cpputils::contains (std::initializer_list<std::string_view> { "Port", "Board", Cable::componentName },
                                 std::string_view { eventCompName.getCharPointer(), (size_t) eventCompName.length() }))
    {
        mousePosition = e.getEventRelativeTo (this).getPosition();
    }
}

bool CableView::cableBeingDragged() const
{
    return isDraggingCable||pendingDormantSend!=nullptr;
}

juce::Point<float> CableView::getCableMousePosition() const
{
    return mousePosition.value_or (juce::Point<int> {}).toFloat();
}

void CableView::mouseUp (const MouseEvent& e)
{
    if(pendingDormantSend!=nullptr){finishDormantSend(e.getEventRelativeTo(this).getPosition());return;}
    if (isDraggingCable)
    {
        if (connectionHelper->releaseCable (e))
            cables.getLast()->updateEndPoint();
        isDraggingCable = false;
    }
}

void CableView::timerCallback()
{
    TRACE_COMPONENT();

    using namespace CableDrawingHelpers;

    // repaint port glow
    if (mouseDraggingOverOutputPort() || mouseOverClickablePort())
    {
        portGlow = true;
        repaint (getPortGlowBounds (portToPaint, scaleFactor).toNearestInt());
    }
    else if (portGlow)
    {
        portGlow = false;
        repaint (getPortGlowBounds (portToPaint, scaleFactor).toNearestInt());
    }

    if (isDraggingCable)
        updateCablePositions();
}

void CableView::processorBeingAdded (BaseProcessor* newProc)
{
    connectionHelper->processorBeingAdded (newProc);
}

void CableView::processorBeingRemoved (const BaseProcessor* proc)
{
    connectionHelper->processorBeingRemoved (proc);
}

//================================================================
CableView::PathGeneratorTask::PathGeneratorTask (CableView& cv) : cableView (cv)
{
    sharedTimeSliceThread->addTimeSliceClient (this);

    if (! sharedTimeSliceThread->isThreadRunning())
        sharedTimeSliceThread->startThread();
}

CableView::PathGeneratorTask::~PathGeneratorTask()
{
    sharedTimeSliceThread->removeTimeSliceClient (this);
}

void CableView::updateProjectedCableVisibility()
{
    for(auto* cable:cables)
    {
        const auto& c=cable->connectionInfo;
        auto* start=board.findEditorForProcessor(c.startProc);
        auto* end=c.endProc!=nullptr?board.findEditorForProcessor(c.endProc):nullptr;
        const auto jackVisible=[](const ProcessorEditor* editor,int index,bool input)
        {
            if(editor==nullptr)return false;
            auto* port=editor->getPort(index,input);
            return port!=nullptr&&port->isVisible()&&port->getParentComponent()!=nullptr&&port->getParentComponent()->isVisible();
        };
        cable->setVisible(jackVisible(start,c.startPort,false)&&(end==nullptr||jackVisible(end,c.endPort,true)));
    }
}
void CableView::updateCablePositions()
{
    for (auto* cable : cables)
    {
        cable->updateStartPoint();
        cable->updateEndPoint();
    }
}

int CableView::PathGeneratorTask::useTimeSlice()
{
    if (cableView.isDraggingCable)
    {
        MessageManager::callAsync (
            [safeCableView = Component::SafePointer (&cableView)]
            {
                if (auto* cv = safeCableView.getComponent())
                {
                    ScopedLock sl (cv->cableMutex);
                    if (! cv->cables.isEmpty())
                        cv->cables.getLast()->repaint();
                }
            });
    }

    ScopedLock sl (cableView.cableMutex);
    for (auto* cable : cableView.cables)
        cable->repaintIfNeeded();

    return 18; // a little less than 60 frames / second
}
