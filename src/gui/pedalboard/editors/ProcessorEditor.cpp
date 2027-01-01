#include "ProcessorEditor.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/EffectPresetMenu.h"
#include "gui/InternalRoutingModel.h"
#include "../BoardComponent.h"
#include "processors/chain/ProcessorChainActionHelper.h"
#include "processors/netlist_helpers/CircuitQuantity.h"

namespace EditorDims
{
constexpr float cornerSize = 5.0f;
}

ProcessorEditor::ProcessorEditor (BaseProcessor& baseProc,
                                  ProcessorChain& procs,
                                  chowdsp::HostContextProvider& hostContextProvider) : proc (baseProc),
                                                                                       procChain (procs),
                                                                                       procUI (proc.getUIOptions()),
                                                                                       contrastColour (juce::Colour(0xFFF2E6D2)),
                                                                                       knobs (baseProc,
                                                                                              proc.getVTS(),
                                                                                              contrastColour,
                                                                                              juce::Colour(0xFFD8B77F),
                                                                                              hostContextProvider),
                                                                                       details (baseProc, hostContextProvider),
                                                                                       powerButton (procUI.powerColour)
{
    addAndMakeVisible (knobs);
    knobs.setCompactLayout (details.hasOptions());
    if (details.hasOptions())
    {
        details.setColours (contrastColour);
        addAndMakeVisible (details);
    }
    setBroughtToFrontOnMouseClick (true);

    addAndMakeVisible (powerButton);
    powerButton.setEnableDisableComps ({ &knobs, &details });
    powerButton.attachButton (proc.getVTS(), "on_off");

    auto xSvg = Drawable::createFromImageData (BinaryData::xsolid_svg, BinaryData::xsolid_svgSize);
    xSvg->replaceColour (Colours::white, contrastColour);
    xButton.setImages (xSvg.get());
    xButton.setTooltip (juce::String::fromUTF8("エフェクトを外す"));
    addAndMakeVisible (xButton);

    if (&proc != &procs.getInputProcessor() && &proc != &procs.getOutputProcessor())
    {
        settingsButton.setTooltip (juce::String::fromUTF8("設定保存・読込・初期化・置換・複製・回路・情報"));
        settingsButton.setColour (TextButton::buttonColourId, Colour (0xFF273039));
        settingsButton.setColour (TextButton::textColourOffId, Colours::white);
        addAndMakeVisible (settingsButton);

        settingsButton.onClick = [&]
        {
            PopupMenu menu;
            PopupMenu::Options options;
            processorSettingsCallback (menu, options);
            menu.showMenuAsync (options);
        };
    }

    if (auto* lnf = proc.getCustomLookAndFeel())
        setLookAndFeel (lnf);
    else
        setLookAndFeel (lnfAllocator->getLookAndFeel<ProcessorLNF>());

    for (int i = 0; i < baseProc.getNumInputs(); ++i)
    {
        const auto portType = baseProc.getInputPortType (i);
        auto newPort = inputPorts.add (std::make_unique<Port> (procUI.backgroundColour, portType));
        newPort->setInputOutput (true);
        newPort->setTooltip (baseProc.getTooltipForPort (i, true));
        addAndMakeVisible (newPort);
    }

    for (int i = 0; i < baseProc.getNumOutputs(); ++i)
    {
        const auto portType = baseProc.getOutputPortType (i);
        auto newPort = outputPorts.add (std::make_unique<Port> (procUI.backgroundColour, portType));
        newPort->setInputOutput (false);
        newPort->setTooltip (baseProc.getTooltipForPort (i, false));
        addAndMakeVisible (newPort);
    }

    for (int i = 0; i < proc.getNumInputs(); ++i)
        toggleParamsEnabledOnInputConnectionChange (i, false);

    uiOptionsChangedCallback = proc.uiOptionsChanged.connect (
        [this]
        {
            contrastColour = juce::Colour(0xFFF2E6D2);
            knobs.setColours (contrastColour, juce::Colour(0xFFD8B77F));
            details.setColours (contrastColour);
            powerButton.setupPowerButton (procUI.powerColour);
        });

    baseProc.setEditor (this);
}

ProcessorEditor::~ProcessorEditor() = default;

void ProcessorEditor::addToBoard (BoardComponent* boardComp)
{
    broadcasterCallbacks += {
        showInfoCompBroadcaster.connect<&BoardComponent::showInfoComp> (boardComp),
        editorDraggedBroadcaster.connect<&BoardComponent::editorDragged> (boardComp),
        duplicateProcessorBroadcaster.connect<&BoardComponent::duplicateProcessor> (boardComp),
    };

    xButton.onClick = [this, boardComp]
    { boardComp->editorDeleteRequested (*this); };
}

void ProcessorEditor::processorSettingsCallback (PopupMenu& menu, PopupMenu::Options& options)
{
    proc.addToPopupMenu (menu);
    ToneLabEffectMenu::append(menu,*this,procChain);

    menu.addItem (juce::String::fromUTF8("設定を初期化"), [&]
                  { resetProcParameters(); });

    PopupMenu replaceProcMenu;
    createReplaceProcMenu (replaceProcMenu);
    if (replaceProcMenu.containsAnyActiveItems())
        menu.addSubMenu (juce::String::fromUTF8("エフェクトを置換"), replaceProcMenu);

    menu.addItem (juce::String::fromUTF8("複製"), [&]
                  { duplicateProcessorBroadcaster (*this); });

    menu.addItem (juce::String::fromUTF8("エフェクトの説明"), [this]
                  { showInfoCompBroadcaster (proc); });

    menu.setLookAndFeel (lnfAllocator->getLookAndFeel<ProcessorLNF>());
    options = options
                  .withParentComponent (getParentComponent())
                  .withStandardItemHeight (27);
}

void ProcessorEditor::resetProcParameters()
{
    auto& vts = proc.getVTS();
    if (auto* um = vts.undoManager)
        um->beginNewTransaction();

    for (auto* param : proc.getVTS().processor.getParameters())
    {
        if (auto* rangedParam = dynamic_cast<RangedAudioParameter*> (param))
        {
            if (rangedParam->paramID == "on_off")
                continue;

            rangedParam->setValueNotifyingHost (rangedParam->getDefaultValue());
        }
    }

    if (auto* netlistQuantities = proc.getNetlistCircuitQuantities())
    {
        for (auto& element : *netlistQuantities)
        {
            element.value = element.defaultValue;
            element.needsUpdate = true;
        }
    }
}

void ProcessorEditor::createReplaceProcMenu (PopupMenu& menu)
{
    int menuID = 100;
    procChain.getProcStore().createProcReplaceList (menu, menuID, &proc);
}

void ProcessorEditor::paint (Graphics& g)
{
    TRACE_COMPONENT();

    auto procColour=juce::Colour(0xFF2C2A26);
    using Category=ToneLabText::Category;
    switch(ToneLabUi::category(proc.getName()))
    {
        case Category::Drive:procColour=juce::Colour(0xFF322B27);break;
        case Category::Amp:procColour=juce::Colour(0xFF352F25);break;
        case Category::EQ:procColour=juce::Colour(0xFF2C2D2D);break;
        case Category::Mod:procColour=juce::Colour(0xFF2A302C);break;
        case Category::Space:procColour=juce::Colour(0xFF282D30);break;
        case Category::Pitch:procColour=juce::Colour(0xFF312D32);break;
        case Category::Basic:procColour=juce::Colour(0xFF34312C);break;
        default:break;
    }
    ColourGradient grad { procColour,
                          0.0f,
                          0.0f,
                          procColour.darker (0.25f),
                          (float) getWidth(),
                          (float) getWidth(),
                          false };
    g.setGradientFill (grad);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), EditorDims::cornerSize);
    g.setColour(juce::Colour(0xFF74634B).withAlpha(0.8f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.75f),EditorDims::cornerSize,1.2f);
    g.setColour(juce::Colour(0xFF9C8C6E).withAlpha(.25f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.5f),3.f,.8f);

    if (procUI.backgroundImage != nullptr)
    {
        auto backgroundBounds = getLocalBounds().reduced ((int) EditorDims::cornerSize);
        procUI.backgroundImage->drawWithin (g, backgroundBounds.toFloat(), RectanglePlacement::stretchToFit, 0.38f);
    }

    auto fontHeight = proportionOfHeight (0.139f);
    auto nameHeight = proportionOfHeight (0.167f);

    g.setColour (contrastColour);
    g.setFont (ToneLabUi::font (float (fontHeight), true));
    const bool io = typeid (proc) == typeid (InputProcessor) || typeid (proc) == typeid (OutputProcessor);
    const int titleWidth = io ? getWidth() - 10 : getWidth() - 4 * proportionOfWidth (0.1f) - 5;
    auto display=ToneLabUi::processor(proc.getName());
    bool returnMixer=false;
    if(proc.getName()=="Mixer"||proc.getName()=="Clean Gain")
    {
        const auto graph=ToneLabRouting::inspect(procChain);
        const auto index=ToneLabRouting::id(procChain,&proc);
        for(const auto& l:graph.loops)
        {
            if(l.mixer==index){display=juce::String::fromUTF8("RETURN 合流");returnMixer=true;}
            if(l.send==index&&proc.getName()=="Clean Gain")display=juce::String::fromUTF8("SEND レベル");
        }
    }
    g.drawFittedText(display,5,0,jmax(titleWidth,1),nameHeight,Justification::centredLeft,1);
    if(hasDormantPorts())
    {
        g.setFont(ToneLabUi::font(juce::jlimit(9.f,12.f,getHeight()*.072f),true));
        for(bool ret:{false,true})
        {
            auto bounds=getDormantPort(ret)->getBounds();const int w=juce::jmin(70,getWidth()/3);
            bounds=ret?bounds.withX(bounds.getRight()+2).withWidth(w):bounds.withX(bounds.getX()-w-2).withWidth(w);
            g.setColour(juce::Colour(0xFFB1B0A9));
            g.drawFittedText(ret?"RETURN":"SEND",bounds,ret?juce::Justification::centredLeft:juce::Justification::centredRight,1,.7f);
        }
    }
    if(projectedLoop)
    {
        const auto r=getLocalBounds();g.setFont(ToneLabUi::font(juce::jlimit(10.f,14.f,getHeight()*.08f),true));
        for(int i=1;i<3;++i)if(auto* port=projectedPorts[size_t(i)].getComponent())
        {
            auto bounds=port->getBounds();const auto caption=i==0?"OUT":i==1?"SEND":"RETURN";
            g.setColour(i==0?ToneLabSkin::ivory():i==1?ToneLabRouting::colour(ToneLabRouting::Role::Send):ToneLabRouting::colour(ToneLabRouting::Role::Return));
            const int width=juce::jmin(80,r.getWidth()/3);
            bounds=i==2?bounds.withX(bounds.getRight()+2).withWidth(width):bounds.withX(bounds.getX()-width-2).withWidth(width);
            g.drawFittedText(caption,bounds, i==2?juce::Justification::centredLeft:juce::Justification::centredRight,1,.7f);
        }
    }
    if(proc.getName()=="Mixer")
    {
        // Label the real sockets, keeping a clear gutter beside the knobs.
        for(int i=0;i<inputPorts.size();++i)
        {
            const auto socket=inputPorts[i]->getBounds();
            auto caption=juce::String(i+1);
            if(returnMixer&&i==0)caption=juce::String::fromUTF8("1 原音");
            if(returnMixer&&i==1)caption=juce::String::fromUTF8("2 戻り");
            g.setFont(ToneLabUi::font(juce::jlimit(9.f,14.f,getHeight()*.072f),true));
            g.setColour(returnMixer&&i==0?ToneLabRouting::colour(ToneLabRouting::Role::Dry):returnMixer&&i==1?ToneLabRouting::colour(ToneLabRouting::Role::Return):contrastColour);
            g.drawFittedText(caption,socket.getRight()+2,socket.getY(),juce::jmax(16,int(getWidth()*.17f)),socket.getHeight(),Justification::centredLeft,1);
        }
    }
}

void ProcessorEditor::resized()
{
    TRACE_COMPONENT();

    const auto width = getWidth();
    const auto height = getHeight();

    const auto knobsPad = proportionOfWidth (0.015f);
    auto nameHeight = proportionOfHeight (0.167f);
    const int detailsHeight = details.hasOptions() ? jlimit (16, 42, proportionOfHeight (0.235f)) : 0;
    const int groupFooter=(projectedLoop||hasDormantPorts())?juce::jmax(20,int(height*.20f)):0;
    const int portAreaHeight=height-groupFooter;
    const int socketGutter=juce::jmax(int(knobsPad),int(height*.10f));
    const int gutter=proc.getName()=="Mixer"?juce::jmin(width/3,int(height*.17f)+int(width*.17f)+5):socketGutter;
    knobs.setBounds (gutter, nameHeight, juce::jmax(0,width-gutter-socketGutter), jmax (0, height - nameHeight - knobsPad - detailsHeight - groupFooter));
    if (details.hasOptions())
        details.setBounds (knobsPad, height - detailsHeight - knobsPad - groupFooter, width - 2 * knobsPad, detailsHeight);

    bool isIOProcessor = typeid (proc) == typeid (InputProcessor) || typeid (proc) == typeid (OutputProcessor);
    if (! isIOProcessor)
    {
        const auto xButtonSize = proportionOfWidth (0.1f);
        settingsButton.setBounds (juce::Rectangle { width - 4 * xButtonSize, 0, 2 * xButtonSize, xButtonSize }.reduced (proportionOfWidth (0.01f)));
        powerButton.setBounds (width - 2 * xButtonSize, 0, xButtonSize, xButtonSize);
        xButton.setBounds (juce::Rectangle { width - xButtonSize, 0, xButtonSize, xButtonSize }.reduced (proportionOfWidth (0.015f)));
    }

    const int portDim = proportionOfHeight (0.17f);
    auto placePorts = [=] (int x, auto& ports)
    {
        const auto nPorts = ports.size();
        if (nPorts == 0)
            return;

        // On a mixer the four inputs need their own space below the title.
        // The old first jack was placed at 12.5% height, inside the name strip.
        const int top = proc.getName()=="Mixer" && x==1 ? nameHeight : 0;
        const auto yPad = (portAreaHeight-top) / nPorts;
        int y = top + yPad / 2;
        for (auto* port : ports)
        {
            if(port->getParentComponent()!=this){y+=yPad;continue;}
            port->setBounds (x, juce::jlimit(0,juce::jmax(0,height-portDim),y-portDim/2), portDim, portDim);
            y += yPad;
        }
    };

    placePorts (1, inputPorts);
    placePorts (juce::jmax(1,width-portDim-1), outputPorts);
    updateProjectedPortLayout();
    if(hasDormantPorts())
    {
        const int size=juce::jmax(12,int(getHeight()*.17f));const int y=getHeight()-size-4;
        dormantSend->setBounds(getWidth()-size-1,y,size,size);
        dormantReturn->setBounds(1,y,size,size);
    }
}
void ProcessorEditor::setDormantPortsVisible(bool visible)
{
    if(visible&&dormantSend==nullptr)
    {
        dormantSend=std::make_unique<Port>(procUI.backgroundColour,PortType::audio);
        dormantReturn=std::make_unique<Port>(procUI.backgroundColour,PortType::audio);
        dormantSend->setInputOutput(false);dormantReturn->setInputOutput(true);
        dormantSend->setComponentID("dormant-send");dormantReturn->setComponentID("dormant-return");
        addChildComponent(dormantSend.get());addChildComponent(dormantReturn.get());
    }
    if(dormantSend!=nullptr)
    {
        const bool can=visible&&ToneLabRouting::canCreateSourcePorts(procChain,&proc);
        dormantSend->setTooltip(juce::String::fromUTF8(can?"SEND：出力OFFで空き入力へドラッグ":"SEND：この経路は複数分岐または既存ループです"));
        dormantReturn->setTooltip(juce::String::fromUTF8(can?"RETURN：別エフェクトの出力をここへ接続":"RETURN：この経路は複数分岐または既存ループです"));
        dormantSend->setVisible(visible);dormantReturn->setVisible(visible);
    }
    resized();repaint();
}
void ProcessorEditor::restoreNativePorts()
{
    projectedLoop=false;projectedPorts={};
    for(auto* p:inputPorts){if(p->getParentComponent()!=this)addAndMakeVisible(p);p->setVisible(true);}
    for(auto* p:outputPorts){if(p->getParentComponent()!=this)addAndMakeVisible(p);p->setVisible(true);}
    setVisible(true);resized();repaint();
}
void ProcessorEditor::projectLoopPorts(ProcessorEditor& send,ProcessorEditor& mixer)
{
    if(outputPorts.size()<1||send.outputPorts.size()!=1||mixer.inputPorts.size()!=4||mixer.outputPorts.size()!=1)return;
    setDormantPortsVisible(false);projectedLoop=true;outputPorts[0]->setVisible(false);send.setVisible(false);mixer.setVisible(false);
    for(auto* p:send.inputPorts)p->setVisible(false);
    for(auto* p:mixer.inputPorts)p->setVisible(false);
    projectedPorts={mixer.outputPorts[0],send.outputPorts[0],mixer.inputPorts[1]};
    for(auto& p:projectedPorts)if(p!=nullptr)addAndMakeVisible(p.getComponent());
    resized();repaint();
}
void ProcessorEditor::updateProjectedPortLayout()
{
    if(!projectedLoop)return;
    const int size=juce::jmax(12,int(getHeight()*.17f));
    const int mainY=outputPorts[0]->getBounds().getCentreY()-size/2;
    const int lowerY=getHeight()-size-4;
    if(projectedPorts[0]!=nullptr)projectedPorts[0]->setBounds(getWidth()-size-1,mainY,size,size);
    if(projectedPorts[1]!=nullptr)projectedPorts[1]->setBounds(getWidth()-size-1,lowerY,size,size);
    if(projectedPorts[2]!=nullptr)projectedPorts[2]->setBounds(1,lowerY,size,size);
}

void ProcessorEditor::mouseDown (const MouseEvent& e)
{
    if(onSelected)onSelected(this);
    mouseDownOffset = e.getEventRelativeTo (this).getPosition();
}

void ProcessorEditor::mouseDrag (const MouseEvent& e)
{
    editorDraggedBroadcaster (*this, e, mouseDownOffset, false);
}

void ProcessorEditor::mouseUp (const MouseEvent& e)
{
    editorDraggedBroadcaster (*this, e, mouseDownOffset, true);
}

Port* ProcessorEditor::getPortPrivate (int portIndex, bool isInput) const
{
    if (isInput)
    {
        jassert (portIndex < inputPorts.size());
        return inputPorts[portIndex];
    }

    jassert (portIndex < outputPorts.size());
    return outputPorts[portIndex];
}

Port* ProcessorEditor::getPort (int portIndex, bool isInput)
{
    return getPortPrivate (portIndex, isInput);
}

const Port* ProcessorEditor::getPort (int portIndex, bool isInput) const
{
    return getPortPrivate (portIndex, isInput);
}

juce::Point<int> ProcessorEditor::getPortLocation (int portIndex, bool isInput) const
{
    return getPortPrivate (portIndex, isInput)->getBounds().getCentre();
}

void ProcessorEditor::setConnectionStatus (bool isConnected, int portIndex, bool isInput)
{
    if (isInput)
    {
        inputPorts[portIndex]->setConnectionStatus (isConnected);
        toggleParamsEnabledOnInputConnectionChange (portIndex, isConnected);
    }
    else
    {
        outputPorts[portIndex]->setConnectionStatus (isConnected);
    }
    repaint();
}

void ProcessorEditor::toggleParamsEnabledOnInputConnectionChange (int inputPortIndex, bool isConnected)
{
    if (auto* toggleParamIDs = proc.getParametersToDisableWhenInputIsConnected (inputPortIndex))
    {
        knobs.toggleParamsEnabled (*toggleParamIDs, ! isConnected);
        details.toggleParamsEnabled (*toggleParamIDs, ! isConnected);
    }
    if (auto* toggleParamIDs = proc.getParametersToEnableWhenInputIsConnected (inputPortIndex))
    {
        knobs.toggleParamsEnabled (*toggleParamIDs, isConnected);
        details.toggleParamsEnabled (*toggleParamIDs, isConnected);
    }
}
