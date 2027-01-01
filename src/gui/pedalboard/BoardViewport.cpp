#include "BoardViewport.h"
#include "gui/ToneLabUiSupport.h"

namespace ViewportTags
{
const juce::Identifier zoomLevelTag { "zoom_level" };
}

BoardViewport::BoardViewport (AudioProcessorValueTreeState& vts,
                              ProcessorChain& procChain,
                              chowdsp::HostContextProvider& hostContextProvider)
    : comp (procChain, hostContextProvider)
{
    pluginSettings->addProperties<&BoardViewport::globalSettingChanged> ({ { defaultZoomSettingID, 1.0 },
                                                                           { portTooltipsSettingID, true } },
                                                                         *this);
    if (! vts.state.hasProperty (ViewportTags::zoomLevelTag))
        vts.state.setProperty (ViewportTags::zoomLevelTag, pluginSettings->getProperty<double> (defaultZoomSettingID), nullptr);
    scaleFactor = vts.state.getPropertyAsValue (ViewportTags::zoomLevelTag, nullptr, true);
    setScaleFactor ((float) scaleFactor.getValue());

    toggleTooltips (pluginSettings->getProperty<bool> (portTooltipsSettingID));

    setViewedComponent (&comp, false);
    comp.hideCanvasAddButton();
    addEffect.setButtonText(juce::String::fromUTF8("＋ エフェクト追加"));
    addEffect.setColour(juce::TextButton::buttonColourId,juce::Colour(0xFF594626));
    addEffect.onClick=[this]{comp.showAddEffectMenu();};
    addAndMakeVisible(addEffect);

    getHorizontalScrollBar().setColour (ScrollBar::thumbColourId, Colour (0xFFE9AF64));
    getVerticalScrollBar().setColour (ScrollBar::thumbColourId, Colour (0xFFE9AF64));
    setScrollBarsShown (true, true);

    const auto buttonColour = Colours::azure.darker (0.8f).withAlpha (0.75f);
    auto plusImage = Drawable::createFromImageData (BinaryData::magnifyingglassplussolid_svg, BinaryData::magnifyingglassplussolid_svgSize);
    plusButton.setImages (plusImage.get());
    plusButton.setColour (TextButton::buttonColourId, buttonColour);
    plusButton.setTooltip(juce::String::fromUTF8("エフェクターを拡大"));
    addAndMakeVisible (plusButton);
    plusButton.onClick = [this]
    {
        setScaleFactor ((float) scaleFactor.getValue() * 1.1f);
        resized();
    };

    auto minusImage = Drawable::createFromImageData (BinaryData::magnifyingglassminussolid_svg, BinaryData::magnifyingglassminussolid_svgSize);
    minusButton.setImages (minusImage.get());
    minusButton.setColour (TextButton::buttonColourId, buttonColour);
    minusButton.setTooltip(juce::String::fromUTF8("エフェクターを縮小"));
    addAndMakeVisible (minusButton);
    minusButton.onClick = [this]
    {
        setScaleFactor ((float) scaleFactor.getValue() / 1.1f);
        resized();
    };

    scaleLabel.setFont(ToneLabUi::font(14.f,true));
    addAndMakeVisible (scaleLabel);
}

void BoardViewport::globalSettingChanged (SettingID settingID)
{
    if (settingID == defaultZoomSettingID)
    {
        setScaleFactor ((float) pluginSettings->getProperty<double> (settingID));
        resized();
        Logger::writeToLog ("Default zoom level set to: " + scaleLabel.getText());
    }
    else if (settingID == portTooltipsSettingID)
    {
        const auto shouldShowTooltips = pluginSettings->getProperty<bool> (portTooltipsSettingID);
        Logger::writeToLog ("Showing port tooltips: " + String (shouldShowTooltips ? "TRUE" : "FALSE"));
        toggleTooltips (shouldShowTooltips);
    }
}

void BoardViewport::setScaleFactor (float newScaleFactor)
{
    if (newScaleFactor < 0.45f || newScaleFactor > 1.8f)
        return; // limits for zoom level

    scaleFactor = newScaleFactor;
    scaleLabel.setText (juce::String::fromUTF8("表示 ") + String (int ((float) scaleFactor.getValue() * 100.0f)) + "%", dontSendNotification);
}

void BoardViewport::toggleTooltips (bool shouldShow)
{
    if (shouldShow && ! tooltips.has_value())
        tooltips.emplace (this, 1000);
    else if (! shouldShow && tooltips.has_value())
        tooltips.reset();
}

void BoardViewport::resized()
{
    TRACE_COMPONENT();

    const auto width = getWidth();
    const auto height = getHeight();

    comp.setScaleFactor ((float) scaleFactor.getValue());
    const auto zoom=(float)scaleFactor.getValue();
    comp.setSize(juce::jmax(width,int(1720*zoom)),juce::jmax(height,int(720*zoom)));
    addEffect.setBounds(juce::Rectangle<int>(juce::jmax(0,width-180),3,159,34));
    // The Viewport base updates its internal holder and scrollbars after a resize.
    // Without this call the visible region remained at the first window size.
    juce::Viewport::resized();
    addEffect.toFront(false);

    constexpr int buttonDim = 34;
    auto buttonRect = juce::Rectangle { 0, height - buttonDim, buttonDim, buttonDim };
    plusButton.setBounds (buttonRect.reduced (1));
    minusButton.setBounds (buttonRect.withX (buttonDim).reduced (1));
    scaleLabel.setBounds (2 * buttonDim, height - buttonDim, 100, buttonDim);
}
