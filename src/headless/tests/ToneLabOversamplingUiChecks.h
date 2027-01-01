// Native GUI / APVTS checks, no audio device open.
#pragma once
#include "BYOD.h"
#include "gui/toolbar/ToneLabOversamplingMenu.h"

namespace ToneLabOversamplingUiChecks
{
inline juce::String jp (const char* s) { return juce::String::fromUTF8 (s); }

inline std::function<void()> findAction (const juce::PopupMenu& menu, const char* text, bool recurse = false)
{
    juce::PopupMenu::MenuItemIterator it (menu, recurse);
    while (it.next())
        if (it.getItem().text == jp (text))
            return it.getItem().action;
    return {};
}

inline juce::PopupMenu* findSubMenu (const juce::PopupMenu& menu, const char* text)
{
    juce::PopupMenu::MenuItemIterator it (menu);
    while (it.next())
        if (it.getItem().text == jp (text))
            return it.getItem().subMenu.get();
    return nullptr;
}

inline void run (juce::UnitTest& test)
{
    test.beginTest ("Japanese oversampling menu preserves APVTS IDs, choices and selection actions");
    BYOD plugin;
    plugin.prepareToPlay (48000, 128);
    auto& vts = plugin.getVTS();
    constexpr const char* ids[] { "os_factor", "os_mode", "os_render_factor", "os_render_mode", "os_render_like_realtime" };
    std::array<juce::RangedAudioParameter*, 5> params {};
    std::array<float, 5> before {};
    for (size_t i = 0; i < params.size(); ++i)
    {
        params[i] = vts.getParameter (ids[i]);
        test.expect (params[i] != nullptr, ids[i]);
        if (params[i] == nullptr) return;
        before[i] = params[i]->getValue();
    }
    test.expect (params[0]->getAllValueStrings() == juce::StringArray {"1x","2x","4x","8x","16x"});
    test.expect (params[1]->getAllValueStrings() == juce::StringArray {"Min. Phase","Linear Phase"});
    test.expect (params[0]->getAllValueStrings() == params[2]->getAllValueStrings());
    test.expect (params[1]->getAllValueStrings() == params[3]->getAllValueStrings());

    ToneLabOversamplingMenu menu (plugin.getOversampling(), vts);
    for (size_t i = 0; i < params.size(); ++i)
        test.expectEquals (params[i]->getValue(), before[i], ids[i]);
    test.expectEquals (menu.getText(), jp ("処理 2倍"));
    test.expect (menu.getTooltip().contains (jp ("CPU負荷")));
    test.expect (menu.getTooltip().contains (jp ("低遅延")));

    // Comparing the real generated menu to the original verifies IDs, enabled
    // state and callback presence are preserved, including nested render options.
    using Original = chowdsp::OversamplingMenu<chowdsp::VariableOversampling<float>>;
    Original original (plugin.getOversampling(), vts);
    original.setColour (Original::accentColourID, juce::Colours::orange);
    original.updateColours();
    menu.setColour (Original::accentColourID, juce::Colours::orange);
    menu.updateColours();
    auto* actual = menu.getRootMenu();
    juce::PopupMenu::MenuItemIterator oldItems (*original.getRootMenu(), true);
    juce::PopupMenu::MenuItemIterator newItems (*actual, true);
    int total = 0;
    while (oldItems.next())
    {
        test.expect (newItems.next());
        const auto& oldItem = oldItems.getItem();
        const auto& newItem = newItems.getItem();
        test.expectEquals (newItem.itemID, oldItem.itemID, oldItem.text);
        test.expect (bool(newItem.action) == bool(oldItem.action), oldItem.text);
        test.expect (newItem.isEnabled == oldItem.isEnabled, oldItem.text);
        test.expect (newItem.isTicked == oldItem.isTicked, oldItem.text);
        test.expect (newItem.colour == oldItem.colour, oldItem.text);
        test.expect (!newItem.text.startsWith ("OS Factor") && !newItem.text.startsWith ("Oversampling Latency:"));
        if (oldItem.text.isNotEmpty())
            test.expect (oldItem.text != newItem.text, "Untranslated menu item: " + oldItem.text);
        ++total;
    }
    test.expect (!newItems.next());
    test.expect (total > 15);

    constexpr const char* multipliers[] {"処理 1倍","処理 2倍","処理 4倍","処理 8倍","処理 16倍"};
    auto invoke = [&](std::function<void()> action) {
        test.expect (bool(action));
        if (action) action(); // copy first: the callback rebuilds this menu
    };

    for (int i = 0; i < 5; ++i)
    {
        invoke (findAction (*actual, multipliers[i]));
        test.expectEquals (int(params[0]->convertFrom0to1 (params[0]->getValue())), i);
        test.expectEquals (menu.getText(), jp (multipliers[i]));
        for (size_t j = 1; j < params.size(); ++j)
            test.expectEquals (params[j]->getValue(), before[j], ids[j]);
    }

    invoke (findAction (*actual, "直線位相（遅延が増える）"));
    test.expectEquals (int(params[1]->convertFrom0to1 (params[1]->getValue())), 1);
    invoke (findAction (*actual, "最小位相（低遅延・演奏向け）"));
    test.expectEquals (int(params[1]->convertFrom0to1 (params[1]->getValue())), 0);

    auto* renderMenu = findSubMenu (*actual, "書き出し時の設定");
    test.expect (renderMenu != nullptr);
    if (renderMenu == nullptr) return;
    invoke (findAction (*renderMenu, "処理 4倍"));
    test.expectEquals (int(params[2]->convertFrom0to1 (params[2]->getValue())), 2);
    test.expectEquals (params[4]->getValue(), 0.0f);
    test.expectEquals (int(params[0]->convertFrom0to1 (params[0]->getValue())), 4);
    test.expectEquals (menu.getText(), jp ("16倍 / 4倍"));

    renderMenu = findSubMenu (*actual, "書き出し時の設定");
    if (renderMenu == nullptr) { test.expect (false); return; }
    invoke (findAction (*renderMenu, "直線位相（遅延が増える）"));
    test.expectEquals (int(params[3]->convertFrom0to1 (params[3]->getValue())), 1);
    test.expectEquals (int(params[1]->convertFrom0to1 (params[1]->getValue())), 0);
    renderMenu = findSubMenu (*actual, "書き出し時の設定");
    if (renderMenu == nullptr) { test.expect (false); return; }
    invoke (findAction (*renderMenu, "演奏時と同じ設定"));
    test.expectEquals (params[4]->getValue(), 1.0f);
    test.expectEquals (menu.getText(), jp ("処理 16倍"));
}
}
