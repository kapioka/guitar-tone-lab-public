#include "CableViewPortLocationHelper.h"
#include "../BoardComponent.h"
#include "CableDrawingHelpers.h"

namespace CableViewHelperMethods
{
static bool wouldConnectingCreateFeedbackLoop (const BaseProcessor* sourceProc, const BaseProcessor* destProc, const OwnedArray<Cable>& cables)
{
    if (sourceProc->getNumInputs() == 0)
        return false;

    if (sourceProc == destProc)
        return true;

    bool result = false;
    for (auto* cable : cables)
    {
        if (cable->connectionInfo.endProc == sourceProc)
            result |= wouldConnectingCreateFeedbackLoop (cable->connectionInfo.startProc, destProc, cables);
    }

    return result;
}

static void getClosestPort (const juce::Point<int>& pos, const ProcessorEditor* editor, int& minDistance, CableView::EditorPort& closestPort, bool wantsInputPort, float scaleFactor, std::function<bool(int)> acceptPort={})
{
    int numPorts = wantsInputPort ? editor->getProcPtr()->getNumInputs() : editor->getProcPtr()->getNumOutputs();
    const auto portDistanceLimit = CableConstants::getPortDistanceLimit (scaleFactor);
    for (int i = 0; i < numPorts; ++i)
    {
        if(acceptPort&&!acceptPort(i))continue;
        auto* actual=editor->getPort(i,wantsInputPort);
        if(actual==nullptr||!actual->isVisible()||actual->getParentComponent()==nullptr||!actual->getParentComponent()->isVisible())continue;
        auto portLocation = CableViewPortLocationHelper::getPortLocation ({ editor, i, wantsInputPort });
        auto distanceFromPort = pos.getDistanceFrom (portLocation);

        bool isClosest = (distanceFromPort < portDistanceLimit && minDistance < 0) || distanceFromPort < minDistance;
        if (isClosest)
        {
            minDistance = distanceFromPort;
            closestPort = CableView::EditorPort { editor, i, wantsInputPort };
        }
    }
}
} // namespace CableViewHelperMethods

CableViewPortLocationHelper::CableViewPortLocationHelper (CableView& cv) : cableView (cv),
                                                                           board (cableView.board),
                                                                           cables (cableView.cables)
{
}

juce::Point<int> CableViewPortLocationHelper::getPortLocation (const CableView::EditorPort& editorPort)
{
    auto* actual=editorPort.editor->getPort(editorPort.portIndex,editorPort.isInput);
    if(auto* parent=actual->getParentComponent())
        return actual->getBounds().getCentre()+parent->getBounds().getTopLeft();
    return editorPort.editor->getBounds().getCentre();
}

bool CableViewPortLocationHelper::isInputPortConnected (const CableView::EditorPort& editorPort) const
{
    return sst::cpputils::contains_if (cables, [&editorPort] (auto* cable)
                                       { return cable->connectionInfo.endProc == editorPort.editor->getProcPtr() && cable->connectionInfo.endPort == editorPort.portIndex; });
}

CableView::EditorPort CableViewPortLocationHelper::getNearestInputPort (const juce::Point<int>& pos, const BaseProcessor* sourceProc) const
{
    auto result = CableView::EditorPort {};
    int minDistance = -1;

    for (const auto* editor : board.processorEditors)
    {
        if (CableViewHelperMethods::wouldConnectingCreateFeedbackLoop (sourceProc, editor->getProcPtr(), cables))
            continue; // no feedback loops allowed

        CableViewHelperMethods::getClosestPort (pos, editor, minDistance, result, true, cableView.scaleFactor,
            [this,editor](int i){return !isInputPortConnected({editor,i,true});});
    }

    CableViewHelperMethods::getClosestPort (pos, board.outputEditor.get(), minDistance, result, true, cableView.scaleFactor,
        [this](int i){return !isInputPortConnected({board.outputEditor.get(),i,true});});

    if (result.editor == nullptr || isInputPortConnected (result))
        return {};

    return result;
}

CableView::EditorPort CableViewPortLocationHelper::getNearestPort (const juce::Point<int>& pos, const Component* compUnderMouse) const
{
    auto result = CableView::EditorPort {};
    int minDistance = -1;

    for (auto* editor : board.processorEditors)
    {
        CableViewHelperMethods::getClosestPort (pos, editor, minDistance, result, false, cableView.scaleFactor);
        CableViewHelperMethods::getClosestPort (pos, editor, minDistance, result, true, cableView.scaleFactor);
    }

    CableViewHelperMethods::getClosestPort (pos, board.inputEditor.get(), minDistance, result, false, cableView.scaleFactor);
    CableViewHelperMethods::getClosestPort (pos, board.outputEditor.get(), minDistance, result, true, cableView.scaleFactor);

    if (result.editor == nullptr)
        return {};

    if (compUnderMouse != nullptr)
    {
        const auto* port = result.editor->getPort (result.portIndex, result.isInput);

        const auto isCableUnderMouse = compUnderMouse->getName() == Cable::componentName.data();
        if (! (isCableUnderMouse || sst::cpputils::contains (std::array<const Component*, 4> { &board, result.editor, port, port->getParentComponent() }, compUnderMouse)))
            return {}; // wrong component under the mouse!
    }

    return result;
}
