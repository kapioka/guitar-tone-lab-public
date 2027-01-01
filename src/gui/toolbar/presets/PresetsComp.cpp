#include "PresetsComp.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/ErrorMessageView.h"

PresetsComp::PresetsComp (PresetManager& presetMgr) : chowdsp::PresetsComp (presetMgr),
                                                      presetManager (presetMgr),
                                                      saveWindow (*this),
                                                      searchWindow (*this, presetMgr)
#if BYOD_BUILD_PRESET_SERVER
                                                      ,
                                                      loginWindow (*this),
                                                      syncWindow (*this)
#endif
{
    setNextPrevButton (Drawable::createFromImageData (BinaryData::RightArrow_svg, BinaryData::RightArrow_svgSize).get(), true);
    setNextPrevButton (Drawable::createFromImageData (BinaryData::LeftArrow_svg, BinaryData::LeftArrow_svgSize).get(), false);
    prevPresetButton.onClick = [this] { stepVisiblePreset (false); };
    nextPresetButton.onClick = [this] { stepVisiblePreset (true); };

    presetBox.setComponentID("tone-list-caption");
    presetBox.setTextWhenNothingSelected (juce::String::fromUTF8("音色一覧"));
    presetBox.setTooltip (juce::String::fromUTF8("音色一覧を開き、音色を選択・保存・ファイルから読込"));
    presetNameEditor.setFont (ToneLabUi::font (16.0f,true));
    presetBox.setColour(juce::ComboBox::backgroundColourId,juce::Colour(0xFF282526));
    presetBox.setColour(juce::ComboBox::textColourId,juce::Colour(0xFFF2E6D2));
    presetBox.setColour(juce::ComboBox::outlineColourId,juce::Colour(0xFF78664D));
    presetListUpdated();

#if BYOD_BUILD_PRESET_SERVER
    loginWindow.getViewComponent().loginChangeCallback = [&]
    { presetListUpdated(); };

    syncWindow.getViewComponent().runUpdateCallback = [&] (PresetManager::PresetUpdateList& presetUpdateList)
    { updatePresetsToUpdate (presetUpdateList); };
#endif

    saveWindow.getViewComponent().presetSaveCallback = [&] (const PresetSaveInfo& saveInfo)
    { savePreset (saveInfo); };
}

void PresetsComp::resized()
{
    if(footerCaption.isEmpty()){chowdsp::PresetsComp::resized();return;}
    auto b=getLocalBounds();
    const int side=juce::jmin(b.getHeight(),b.getWidth()/4);
    prevPresetButton.setBounds(b.removeFromLeft(side).reduced(1));
    nextPresetButton.setBounds(b.removeFromRight(side).reduced(1));
    presetBox.setBounds(b.reduced(2,0));presetNameEditor.setBounds(presetBox.getBounds());
}
void PresetsComp::setFooterCaption(const juce::String& caption)
{
    if(footerCaption==caption&&presetBox.getText()==caption)return;
    const bool first=footerCaption.isEmpty();footerCaption=caption;updatePresetBoxText();if(first){setColour(backgroundColourID,juce::Colours::transparentBlack);resized();}
}
void PresetsComp::updatePresetBoxText()
{
    auto caption=footerCaption.isNotEmpty()?footerCaption:juce::String::fromUTF8("音色一覧");
    if(presetBox.getText()!=caption)presetBox.setText(caption,juce::dontSendNotification);
}
void PresetsComp::handleAsyncUpdate()
{
    updatePresetBoxText();
}

void PresetsComp::presetListUpdated()
{
    auto* menu = presetBox.getRootMenu();
    menu->clear();

    int optionID = 0;
    optionID = createPresetsMenu (optionID);
    // Build the arrow order from the same visual tree, before command items are added.
    visiblePresetIDs.clear();
    const auto collect = [this] (const auto& self, const juce::PopupMenu& group) -> void
    {
        juce::PopupMenu::MenuItemIterator it (group);
        while (it.next())
        {
            const auto& item = it.getItem();
            if (item.subMenu != nullptr) self (self, *item.subMenu);
            else if (item.itemID > 0) visiblePresetIDs.push_back (item.itemID - 1);
        }
    };
    collect (collect, *menu);
    menu->addSeparator();

    optionID = addBasicPresetOptions (menu, optionID);
    menu->addSeparator();

    optionID = addPresetShareOptions (menu, optionID);
    menu->addSeparator();

#if ! JUCE_IOS
    optionID = addCustomPresetFolderOptions (menu, optionID);
#endif

#if BYOD_BUILD_PRESET_SERVER
    addPresetServerMenuOptions (optionID);
#endif

    updatePresetBoxText();
}

#if BYOD_BUILD_PRESET_SERVER
void PresetsComp::syncServerPresetsToLocal()
{
    // user must have selected a preset path before trying to sync server presets
    if (presetManager.getUserPresetPath() == File())
    {
        chooseUserPresetFolder (
            [&]
            {
                if (presetManager.getUserPresetPath() != File())
                    syncServerPresetsToLocal();
            });
        return;
    }

    jobPool->addJob (
        [safeComp = Component::SafePointer (this)]
        {
            if (safeComp->presetManager.syncServerPresetsToLocal())
            {
                PresetsServerJobPool::callSafeOnMessageThread (safeComp,
                                                               [] (auto& c)
                                                               {
                                                                   c.syncWindow.getViewComponent().updatePresetsList (c.presetManager.getServerPresetUpdateList());
                                                                   c.syncWindow.show();
                                                               });
            }
        });
}

void PresetsComp::updatePresetsToUpdate (PresetManager::PresetUpdateList& presetUpdateList)
{
    const auto& userPresetPath = presetManager.getUserPresetPath();
    if (userPresetPath == File())
    {
        jassertfalse;
        return;
    }

    for (auto& [preset, _] : presetUpdateList)
        preset.toFile (presetManager.getPresetFile (preset));

    presetManager.loadUserPresetsFromFolder (userPresetPath);
}
#endif // BYOD_BUILD_PRESET_SERVER

int PresetsComp::createPresetsMenu (int optionID)
{
    struct VendorPresetCollection
    {
        std::map<juce::String, PopupMenu> categoryPresetMenus;
        std::vector<PopupMenu::Item> nonCategoryItems;
    };

    std::map<juce::String, VendorPresetCollection> presetMapItems;
    const auto& presets = manager.getPresetMap();
    std::vector<int> sortedIDs;
    sortedIDs.reserve (presets.size());
    for (const auto& [id, preset] : presets) sortedIDs.push_back (id);
    std::stable_sort (sortedIDs.begin(), sortedIDs.end(), [&presets] (int a, int b)
    {
        return presets.at(a).getName().compareNatural (presets.at(b).getName()) < 0;
    });
    // Sorting across IDs before grouping maintains natural order inside every displayed category.
    for (const auto presetID : sortedIDs)
    {
        const auto& preset = presets.at (presetID);

        juce::PopupMenu::Item presetItem { preset.getName() };
        presetItem.itemID = presetID + 1;
        presetItem.action = [this, &preset]
        {
            updatePresetBoxText();
            manager.loadPreset (preset);
        };

        const auto presetCategory=preset.getCategory();
        if (presetCategory.isEmpty()) // || presetCategory == "None")
            presetMapItems[preset.getVendor()].nonCategoryItems.push_back (presetItem);
        else
            presetMapItems[preset.getVendor()].categoryPresetMenus[presetCategory].addItem (presetItem);

        optionID = juce::jmax (optionID, presetItem.itemID);
    }

    // Exactly one top-level collection for tone-character browsing.
    // Preserve upstream CHOW Players identities and sounds, expose them under
    // an explicitly attributed subsection instead of showing two Players trees.
    PopupMenu tones;
    if(auto it=presetMapItems.find("Tone Lab");it!=presetMapItems.end())
    {
        for(auto& [category,categoryMenu]:it->second.categoryPresetMenus)
            tones.addSubMenu(category,categoryMenu);
        for(auto& item:it->second.nonCategoryItems)tones.addItem(item);
    }
    if(auto it=presetMapItems.find("CHOW");it!=presetMapItems.end())
        if(auto players=it->second.categoryPresetMenus.find("Players");players!=it->second.categoryPresetMenus.end())
            tones.addSubMenu(juce::String::fromUTF8("CHOW純正・プレイヤー"),players->second);
    if(tones.getNumItems()>0)
        presetBox.getRootMenu()->addSubMenu(juce::String::fromUTF8("音色セット"),tones);

    std::optional<juce::PopupMenu> userPresetsMenu {};
    for (auto& [vendorName, vendorCollection] : presetMapItems)
    {
        if(vendorName=="Tone Lab")continue;
        PopupMenu vendorMenu;
        for(auto& [category,categoryMenu]:vendorCollection.categoryPresetMenus)
        {
            if(vendorName=="CHOW"&&category=="Players")continue;
            vendorMenu.addSubMenu(category,categoryMenu);
        }
        for(auto& item:vendorCollection.nonCategoryItems)vendorMenu.addItem(item);
        if(vendorName=="User"){userPresetsMenu=vendorMenu;continue;}
        if(vendorMenu.getNumItems()>0)presetBox.getRootMenu()->addSubMenu(vendorName,vendorMenu);
    }

    // the user presets always go last
    if (userPresetsMenu.has_value())
        presetBox.getRootMenu()->addSubMenu (juce::String::fromUTF8("自分のセット"), *userPresetsMenu);

    return optionID;
}

void PresetsComp::stepVisiblePreset (bool forward)
{
    if (visiblePresetIDs.empty()) return;
    const auto& presets = manager.getPresetMap();
    const auto* current = manager.getCurrentPreset();
    auto pos = std::find_if (visiblePresetIDs.begin(), visiblePresetIDs.end(), [&] (int id)
    {
        const auto it = presets.find (id);
        return it != presets.end() && current != nullptr && (&it->second == current || it->second == *current);
    });
    const auto n = static_cast<int> (visiblePresetIDs.size());
    const auto index = pos == visiblePresetIDs.end() ? (forward ? 0 : n - 1)
        : (static_cast<int> (std::distance (visiblePresetIDs.begin(), pos)) + (forward ? 1 : n - 1)) % n;
    const auto target = presets.find (visiblePresetIDs[static_cast<size_t> (index)]);
    if (target != presets.end()) manager.loadPreset (target->second);
}

int PresetsComp::addBasicPresetOptions (PopupMenu* menu, int optionID)
{
    optionID = addPresetMenuItem (menu,
                                  optionID,
                                  juce::String::fromUTF8("現在のセットを読み直す"),
                                  [&]
                                  {
                                      if (auto* currentPreset = manager.getCurrentPreset())
                                          manager.loadPreset (*currentPreset);
                                  });

    optionID = addPresetMenuItem (menu,
                                  optionID,
                                  juce::String::fromUTF8("セットを名前を付けて保存"),
                                  [&]
                                  {
                                      saveWindow.getViewComponent().prepareToShow();
                                      saveWindow.show();
                                  });

    // editing should only be allowed for user presets!
    if (presetManager.getCurrentPreset()->getVendor() == presetManager.getUserPresetName())
    {
        optionID = addPresetMenuItem (menu,
                                      optionID,
                                      juce::String::fromUTF8("セットを再保存"),
                                      [&]
                                      {
                                          if (auto* currentPreset = manager.getCurrentPreset())
                                          {
                                              auto presetFile = currentPreset->getPresetFile();
                                              if (presetFile == File())
                                                  presetFile = presetManager.getPresetFile (*currentPreset);

                                              saveWindow.getViewComponent().prepareToShow (currentPreset, presetFile);
                                              saveWindow.show();
                                          }
                                      });
    }

    if (presetManager.getCurrentPreset()->getPresetFile() != File())
    {
        optionID = addPresetMenuItem (menu,
                                      optionID,
                                      juce::String::fromUTF8("セットを削除"),
                                      [&, safeParent = SafePointer { getParentComponent() }]
                                      {
                                          if (auto* currentPreset = manager.getCurrentPreset())
                                          {
                                              auto presetFile = currentPreset->getPresetFile();
                                              if (! (presetFile.existsAsFile() && presetFile.hasFileExtension (PresetConstants::presetExt)))
                                              {
                                                  ErrorMessageView::showErrorMessage ("Preset Deletion Error!", "Unable to find preset file!", "OK", safeParent.getComponent());
                                                  return;
                                              }

                                              if (ErrorMessageView::showYesNoBox (juce::String::fromUTF8("セット削除"), juce::String::fromUTF8("このセットを削除しますか？ 元に戻せません。"), safeParent.getComponent()))
                                              {
                                                  presetFile.deleteFile();
                                                  manager.loadDefaultPreset();
                                                  manager.loadUserPresetsFromFolder (manager.getUserPresetPath());
                                              }
                                          }
                                      });
    }

    return addPresetMenuItem (menu,
                              optionID,
                              juce::String::fromUTF8("セットを検索"),
                              [this]
                              {
                                  searchWindow.getViewComponent().updatePresetSearchDatabase();
                                  searchWindow.show();
                              });
}

int PresetsComp::addPresetShareOptions (PopupMenu* menu, int optionID)
{
    optionID = addPresetMenuItem (menu,
                                  optionID,
                                  juce::String::fromUTF8("現在のセットをコピー"),
                                  [&]
                                  {
                                      if (auto* currentPreset = manager.getCurrentPreset())
                                          SystemClipboard::copyTextToClipboard (currentPreset->toXml()->toString());
                                  });

    optionID = addPresetMenuItem (menu,
                                  optionID,
                                  juce::String::fromUTF8("セットを貼り付け"),
                                  [&]
                                  {
                                      const auto presetText = SystemClipboard::getTextFromClipboard();
                                      if (presetText.isEmpty())
                                          return;

                                      if (auto presetXml = XmlDocument::parse (presetText))
                                          presetManager.loadPresetSafe (std::make_unique<chowdsp::Preset> (presetXml.get()),
                                                                        getParentComponent());
                                  });

#if ! JUCE_IOS
    return addPresetMenuItem (menu, optionID, juce::String::fromUTF8("ファイルからセットを開く"), [&]
                              { loadFromFileBrowser(); });
#else
    return optionID;
#endif
}

int PresetsComp::addCustomPresetFolderOptions (PopupMenu* menu, int optionID)
{
    if (manager.getUserPresetPath().isDirectory())
    {
        optionID = addPresetMenuItem (menu, optionID, juce::String::fromUTF8("保存フォルダを開く"), [&]
                                      { manager.getUserPresetPath().startAsProcess(); });
    }

    return addPresetMenuItem (menu, optionID, juce::String::fromUTF8("保存フォルダを選ぶ"), [&]
                              { chooseUserPresetFolder ({}); });
}

void PresetsComp::loadFromFileBrowser()
{
    constexpr auto flags = FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles;
    fileChooser = std::make_shared<FileChooser> ("Load Preset", manager.getUserPresetPath(), "*" + PresetConstants::presetExt, true, false, getTopLevelComponent());
    fileChooser->launchAsync (flags,
                              [&, safeParent = SafePointer { getParentComponent() }] (const FileChooser& fc)
                              {
                                  if (fc.getResults().isEmpty())
                                      return;

                                  presetManager.loadPresetSafe (std::make_unique<chowdsp::Preset> (fc.getResult()),
                                                                safeParent.getComponent());
                              });
}

#if BYOD_BUILD_PRESET_SERVER
int PresetsComp::addPresetServerMenuOptions (int optionID)
{
    auto menu = presetBox.getRootMenu();
    menu->addSeparator();

    if (userManager->getIsLoggedIn())
    {
        menu->addSectionHeader ("Logged in as: " + userManager->getUsername());

        PopupMenu::Item syncLocalToServerItem { "Sync Local -> Server" };
        syncLocalToServerItem.itemID = ++optionID;
        syncLocalToServerItem.action = [=]
        {
            updatePresetBoxText();
            presetManager.syncLocalPresetsToServer();
        };
        menu->addItem (syncLocalToServerItem);

        PopupMenu::Item syncServerToLocalItem { "Sync Server -> Local" };
        syncServerToLocalItem.itemID = ++optionID;
        syncServerToLocalItem.action = [=]
        {
            updatePresetBoxText();
            syncServerPresetsToLocal();
        };
        menu->addItem (syncServerToLocalItem);

        PopupMenu::Item loginItem { "Log Out" };
        loginItem.itemID = ++optionID;
        loginItem.action = [=]
        {
            updatePresetBoxText();
            userManager->logOut();
            presetListUpdated();
        };
        menu->addItem (loginItem);
    }
    else
    {
        PopupMenu::Item loginItem { "Login" };
        loginItem.itemID = ++optionID;
        loginItem.action = [=]
        {
            updatePresetBoxText();
            loginWindow.show();
        };
        menu->addItem (loginItem);
    }

    return optionID;
}
#endif // BYOD_BUILD_PRESET_SERVER

void PresetsComp::savePreset (const PresetSaveInfo& saveInfo)
{
    auto savePresetLambda = [safeParent = SafePointer { getParentComponent() }] (PresetManager& presetMgr, const PresetSaveInfo& sInfo)
    {
        if (presetMgr.getPresetFile (presetMgr.getUserPresetName(), sInfo.category, sInfo.name).existsAsFile())
        {
            const String warningBoxTitle = juce::String::fromUTF8("セットの上書き確認");
            const String warningBoxMessage = juce::String::fromUTF8("同じ名前のセットがあります。上書きしてもよいですか？");
            if (! ErrorMessageView::showYesNoBox (warningBoxTitle, warningBoxMessage, safeParent.getComponent()))
                return;
        }

        presetMgr.saveUserPreset (sInfo.name, sInfo.category, sInfo.isPublic, sInfo.presetID);
    };

    auto presetPath = manager.getUserPresetPath();
    if (presetPath == juce::File() || ! presetPath.isDirectory())
    {
        chooseUserPresetFolder ([&, saveInfo = saveInfo]
                                { savePresetLambda (presetManager, saveInfo); });
    }
    else
    {
        savePresetLambda (presetManager, saveInfo);
    }
}

void PresetsComp::selectedPresetChanged()
{
    const juce::MessageManagerLock mml;
    presetListUpdated();
}
