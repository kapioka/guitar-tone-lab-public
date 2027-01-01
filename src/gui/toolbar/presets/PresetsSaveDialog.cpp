#include "PresetsSaveDialog.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/ErrorMessageView.h"
#include "state/presets/PresetInfoHelpers.h"

namespace PresetSaveDims
{
constexpr int headerHeight = 40;
constexpr int footerHeight = 50;
constexpr int labelsWidth = 80;
constexpr int itemHeight = 50;
} // namespace PresetSaveDims

PresetsSaveDialog::PresetsSaveDialog()
{
    auto setupLabel = [&] (auto& label)
    {
        label.setColour (Label::backgroundColourId, Colours::transparentBlack);
        label.setColour (Label::outlineColourId, Colours::white);

        label.setJustificationType (Justification::centred);
        label.setFont (ToneLabUi::font (16.0f));
        label.setEditable (true);

        addAndMakeVisible (label);
    };

    setupLabel (nameLabel);
    setupLabel (categoryLabel);

    addAndMakeVisible (publicSwitch);

    okButton.setButtonText (juce::String::fromUTF8("保存"));
    addAndMakeVisible (okButton);

    cancelButton.setButtonText (juce::String::fromUTF8("キャンセル"));
    addAndMakeVisible (cancelButton);
    cancelButton.onClick = [&]
    { getParentComponent()->setVisible (false); };

#if BYOD_BUILD_PRESET_SERVER
    setSize (400, 240);
#else
    setSize (400, 190);
#endif
}

void PresetsSaveDialog::prepareToShow (const chowdsp::Preset* presetToEdit, const File& presetFile)
{
    isSaveMode = presetToEdit == nullptr;
    getParentComponent()->setName (isSaveMode ? juce::String::fromUTF8("セット保存") : juce::String::fromUTF8("セット編集"));

    if (isSaveMode)
    {
        nameLabel.setText (juce::String::fromUTF8("マイセット"), dontSendNotification);
        categoryLabel.setText ("", dontSendNotification);
        publicSwitch.setToggleState (false, dontSendNotification);
        presetID = {};
    }
    else
    {
        nameLabel.setText (presetToEdit->getName(), dontSendNotification);
        categoryLabel.setText (presetToEdit->getCategory(), dontSendNotification);

#if BYOD_BUILD_PRESET_SERVER
        publicSwitch.setToggleState (PresetInfoHelpers::getIsPublic (*presetToEdit), dontSendNotification);
        presetID = PresetInfoHelpers::getPresetID (*presetToEdit);
#else
        publicSwitch.setToggleState (false, dontSendNotification);
        presetID = {};
#endif
    }

    juce::ignoreUnused (presetFile);
    okButton.onClick = [&]
    {
        const auto nameText = nameLabel.getText (true).trim();
        const auto categoryText = categoryLabel.getText (true).trim();
        const auto safeSegment = [] (const juce::String& value, bool allowEmpty)
        {
            if (value.isEmpty()) return allowEmpty;
            if (value == "." || value == ".." || value.endsWithChar ('.')
                || value.containsAnyOf ("/\\:*?\"<>|")) return false;
            const auto base = value.upToFirstOccurrenceOf (".", false, false).toUpperCase();
            const juce::StringArray reserved { "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9" };
            return ! reserved.contains (base);
        };
        if (! safeSegment (nameText, false) || ! safeSegment (categoryText, true))
        {
            ErrorMessageView::showErrorMessage (juce::String::fromUTF8 ("セット保存エラー"), juce::String::fromUTF8 ("セット名と分類に使用できない文字があります。"), "OK", getParentComponent());
            return;
        }
        if (nameText.isEmpty())
        {
            ErrorMessageView::showErrorMessage (juce::String::fromUTF8("セット保存エラー"), juce::String::fromUTF8("セット名を入力してください"), "OK", getParentComponent());
            return;
        }

        presetSaveCallback ({ nameText, categoryText, publicSwitch.getToggleState(), presetID });
        getParentComponent()->setVisible (false);
    };
}

void PresetsSaveDialog::paint (Graphics& g)
{
    g.fillAll (Colours::black);

    g.setColour (Colours::white);
    g.setFont (ToneLabUi::font (float (PresetSaveDims::headerHeight) * 0.5f));
    const auto headerBounds = getLocalBounds().removeFromTop (PresetSaveDims::headerHeight);
    const auto headerText = isSaveMode ? juce::String::fromUTF8("セットを保存") : juce::String::fromUTF8("セットを再保存");
    g.drawFittedText (headerText, headerBounds, Justification::centred, 1);

    g.setFont (ToneLabUi::font (float (PresetSaveDims::itemHeight) * 0.35f));
    auto drawItemLabel = [&] (const Component& comp, const String& label)
    {
        auto textBounds = juce::Rectangle { PresetSaveDims::labelsWidth, comp.getHeight() }.withY (comp.getY());
        g.drawFittedText (label, textBounds, Justification::centredRight, 1);
    };

    drawItemLabel (nameLabel, juce::String::fromUTF8("セット名："));
    drawItemLabel (categoryLabel, juce::String::fromUTF8("分類："));
}

void PresetsSaveDialog::resized()
{
    auto bounds = getLocalBounds();
    bounds.removeFromTop (PresetSaveDims::headerHeight);
    auto footerBounds = bounds.removeFromBottom (PresetSaveDims::footerHeight);

    bounds.removeFromLeft (PresetSaveDims::labelsWidth);
    nameLabel.setBounds (bounds.removeFromTop (PresetSaveDims::itemHeight).reduced (10, 5));
    categoryLabel.setBounds (bounds.removeFromTop (PresetSaveDims::itemHeight).reduced (10, 5));

#if BYOD_BUILD_PRESET_SERVER
    publicSwitch.setBounds (bounds.removeFromTop (PresetSaveDims::itemHeight).reduced (10, 5).withWidth (100));
#endif

    okButton.setBounds (footerBounds.removeFromLeft (proportionOfWidth (0.5f)).reduced (5));
    cancelButton.setBounds (footerBounds.removeFromLeft (proportionOfWidth (0.5f)).reduced (5));
}
