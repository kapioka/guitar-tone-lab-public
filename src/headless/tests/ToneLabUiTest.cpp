// This test exercises actual JUCE attachments without starting any audio device.
#include "UnitTests.h"
#include <set>
#include "ToneLabOversamplingUiChecks.h"
#include "ToneLabHardwareSkinChecks.h"
#include "BYOD.h"
#include "gui/ToneLabDetailsStrip.h"
#include "gui/SignalAnalyzerWindow.h"
#include "gui/utils/LookAndFeels.h"
#include "gui/toolbar/presets/PresetsComp.h"
#include "gui/pedalboard/editors/PowerButton.h"
#include "gui/pedalboard/editors/ProcessorEditor.h"
#include "gui/pedalboard/editors/KnobsComponent.h"
#include "gui/pedalboard/BoardViewport.h"
#include "gui/pedalboard/cables/CableViewPortLocationHelper.h"
#include "gui/EditQuickInspector.h"
#include "gui/BYODPluginEditor.h"
#include "gui/InternalRoutingModel.h"
#include "gui/RoutingMiniMap.h"
#include "processors/chain/ProcessorChainStateHelper.h"
#include "state/StateManager.h"
#include "processors/chain/ProcessorChainActionHelper.h"
#include "processors/ProcessorStore.h"

class ToneLabUiTest : public juce::UnitTest
{
public:
    ToneLabUiTest() : UnitTest ("Tone Lab UI Test") {}
    void runTest() override
    {
        ToneLabOversamplingUiChecks::run (*this);
        ToneLabHardwareSkinChecks::run (*this);
        beginTest("Read-only CPU load capsule fills the entire height from left to right");
        {
            auto draw=[](double level){juce::Image image(juce::Image::ARGB,120,40,true);juce::Graphics g(image);
                ToneLabLoadMeter::drawMeter(g,{0,0,120,40},level);return image;};
            auto empty=draw(0.0),partial=draw(.43),full=draw(1.0);
            expect(partial.getPixelAt(22,9).getRed()>empty.getPixelAt(22,9).getRed()+60);
            expectEquals(partial.getPixelAt(90,9).getARGB(),empty.getPixelAt(90,9).getARGB());
            expect(full.getPixelAt(90,9).getRed()>empty.getPixelAt(90,9).getRed()+60);
            expectEquals(partial.getPixelAt(0,0).getAlpha(),uint8_t(0));
            expectEquals(full.getPixelAt(0,0).getAlpha(),uint8_t(0));
            const auto dir=juce::File(juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{}));
            if(dir.isDirectory())if(auto out=dir.getChildFile("native-load-meter-43.png").createOutputStream())
            {out->setPosition(0);out->truncate();juce::PNGImageFormat encoder;expect(encoder.writeImageToStream(partial,*out));}
        }
        beginTest("Confirmation dialogs share restrained charcoal styling and preserve button semantics");
        {
            ByodLNF style;juce::Component parent;parent.setLookAndFeel(&style);
            using I=juce::MessageBoxIconType;
            for(auto type:{I::WarningIcon,I::QuestionIcon,I::InfoIcon,I::NoIcon}){
                auto title=juce::String::fromUTF8("トラック削除");
                auto message=juce::String::fromUTF8("選択トラックを削除しますか？\n未保存の録音は戻せません。\n保存済みファイルは削除しません。");
                std::unique_ptr<juce::AlertWindow> dialog(style.createAlertWindow(title,message,
                    juce::String::fromUTF8("削除"),juce::String::fromUTF8("取消"),{},type,2,&parent));
                dialog->setLookAndFeel(&style);
                expect(dialog->getAlertType()==I::NoIcon);expectEquals(dialog->getNumButtons(),2);
                expect(dialog->getName()==title);expect(dialog->getWidth()>=300);
                expectEquals(dialog->findColour(juce::AlertWindow::backgroundColourId).getARGB(),juce::Colour(0xff282622).getARGB());
                auto im=dialog->createComponentSnapshot(dialog->getLocalBounds(),true,1.f);
                expect(im.isValid());
                if(im.isValid()){
                    int saturatedRed=0;
                    for(int y=0;y<im.getHeight();++y)for(int x=0;x<im.getWidth();++x){const auto c=im.getPixelAt(x,y);if(c.getRed()>150&&c.getRed()>c.getGreen()*2&&c.getRed()>c.getBlue()*2)++saturatedRed;}
                    expect(saturatedRed==0);
                    if(type==I::WarningIcon){
                        const auto dir=juce::File(juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{}));
                        if(dir.isDirectory())if(auto out=dir.getChildFile("native-simple-confirmation.png").createOutputStream()){
                            out->setPosition(0);out->truncate();juce::PNGImageFormat png;expect(png.writeImageToStream(im,*out));}
                    }
                }
                dialog->setLookAndFeel(nullptr);
            }
            parent.setLookAndFeel(nullptr);
        }
        beginTest ("Presentation identity coverage, no new processor IDs");
        for (const auto& [name, entry] : ProcessorStore::getStoreMap())
        {
            juce::ignoreUnused (entry);
            expect (ToneLabText::findProcessor (name.toStdString()) != nullptr);
        }
        expectEquals ((int) ProcessorStore::getStoreMap().size(), (int) std::size (ToneLabText::processors));
        expect (ToneLabText::categoryFor ("Delay") == ToneLabText::Category::Space);
        expect (ToneLabText::categoryFor ("Compressor") == ToneLabText::Category::Basic);
        expect (ToneLabText::categoryFor ("Gate") == ToneLabText::Category::Basic);
        expect (ToneLabText::categoryFor ("Dirty Tube") == ToneLabText::Category::Amp);
        expect (ToneLabText::categoryFor ("Amp IRs") == ToneLabText::Category::Amp);
        expect (ToneLabText::categoryFor ("Tube Screamer") == ToneLabText::Category::Drive);
        expect (ToneLabUi::powerOn() != ToneLabUi::powerOff());

        beginTest ("Native Japanese glyph coverage in live and preset combo fonts");
        {
            ByodLNF style;juce::ComboBox box;box.setSize(280,32);box.setLookAndFeel(&style);
            auto text=juce::String::fromUTF8("音色一覧 煌めくクリーン 太いリード 直接切替");
            box.addItem(text,1);box.setSelectedId(1,juce::dontSendNotification);
            for(auto f:{style.getComboBoxFont(box),style.getPopupMenuFont(),style.getAlertWindowMessageFont()})
            {
                auto face=style.getTypefaceForFont(f);expect(face!=nullptr);
                if(face!=nullptr)
                {
                    juce::Array<int> glyphs;juce::Array<float> offsets;
                    face->getGlyphPositions(text,glyphs,offsets);
                    expect(glyphs.size()>10);
                    for(auto glyph:glyphs)expect(glyph!=0,"Missing Japanese glyph");
                }
            }
            box.setLookAndFeel(nullptr);
        }
        beginTest ("One tone-character menu: 41 original tones, auto wah and attributed CHOW Players");
        {
            BYOD menuPlugin;
            auto& mgr=reinterpret_cast<PresetManager&>(menuPlugin.getPresetManager());
            PresetsComp menu(mgr);
            auto* root=menu.getPresetMenuBox().getRootMenu();
            const auto child=[](const juce::PopupMenu& m,const juce::String& name)->const juce::PopupMenu*
            {
                juce::PopupMenu::MenuItemIterator it(m);
                while(it.next())if(it.getItem().text==name&&it.getItem().subMenu!=nullptr)return it.getItem().subMenu.get();
                return nullptr;
            };
            const auto* tones=child(*root,juce::String::fromUTF8("音色セット"));
            const auto* chow=child(*root,"CHOW");expect(tones!=nullptr&&chow!=nullptr);
            expect(child(*root,"PLAYERS")==nullptr);if(chow!=nullptr)expect(child(*chow,"Players")==nullptr);
            if(tones!=nullptr)
            {
                expectEquals(tones->getNumItems(),9);
                const char* categories[]{"01 クリーン・きらめき","02 クリーン・メロー","03 クリーン・カッティング",
                    "04 クランチ・往年のOD","05 歪み・甘いリード","06 歪み・ガツンとリズム","07 歪み・個性派"};
                std::vector<juce::String> displayNames;std::vector<int> ids;
                std::function<void()> first;
                auto collect=[&](const juce::PopupMenu& group,bool original)
                {
                    juce::PopupMenu::MenuItemIterator it(group);
                    int index=0;
                    while(it.next())
                    {
                        auto& item=it.getItem();expect(item.subMenu==nullptr&&item.itemID>0);
                        if(item.itemID<=0)continue;
                        if(displayNames.empty())first=item.action;
                        displayNames.push_back(item.text);ids.push_back(item.itemID);
                        if(original)
                        {
                            expect(!item.text.containsIgnoreCase("\x56\x41\x49")&&!item.text.contains(juce::String::fromUTF8("\xe6\x9d\xbe\xe6\x9c\xac"))&&!item.text.contains(juce::String::fromUTF8("\xe3\x83\xb4\xe3\x82\xa1\xe3\x82\xa4")));
                            expectEquals(item.text.substring(0,2).getIntValue(),++index);
                        }
                    }
                    return index;
                };
                int count=0;
                for(auto* name:categories)
                {
                    const auto* category=child(*tones,juce::String::fromUTF8(name));expect(category!=nullptr);
                    if(category!=nullptr)count+=collect(*category,true);
                }
                expectEquals(count,41);
                // The separately authored Auto Wah is also a Tone Lab factory preset.
                const auto* wah=child(*tones,juce::String::fromUTF8("ワウ"));
                expect(wah!=nullptr);
                if(wah!=nullptr)
                {
                    expectEquals(wah->getNumItems(),1);
                    collect(*wah,false);
                    expectEquals(displayNames.back(),juce::String::fromUTF8("オートワウ（入力反応）"));
                }
                auto* originalPlayers=child(*tones,juce::String::fromUTF8("CHOW純正・プレイヤー"));
                expect(originalPlayers!=nullptr);
                if(originalPlayers!=nullptr){expectEquals(originalPlayers->getNumItems(),15);collect(*originalPlayers,false);}
                expectEquals(int(displayNames.size()),57);
                std::set<int> unique(ids.begin(),ids.end());expectEquals(int(unique.size()),57);
                std::set<juce::String> uniqueNames(displayNames.begin(),displayNames.end());expectEquals(int(uniqueNames.size()),57);
                // Verify the visible menu items exactly identify all Tone Lab presets and
                // verbatim CHOW players, with no duplicated entries or omissions.
                int expectedCount=0;
                for(const auto& [id,preset]:mgr.getPresetMap())
                    if(preset.getVendor()=="Tone Lab"||(preset.getVendor()=="CHOW"&&preset.getCategory()=="Players"))
                    {++expectedCount;expect(unique.count(id+1)==1);}
                expectEquals(expectedCount,57);
                juce::DrawableButton* prev=nullptr;juce::DrawableButton* next=nullptr;
                for(auto* c:menu.getChildren())if(auto* b=dynamic_cast<juce::DrawableButton*>(c))
                {
                    if(b->getTitle()=="Go to previous preset")prev=b;
                    if(b->getTitle()=="Go to next preset")next=b;
                }
                expect(prev!=nullptr&&next!=nullptr&&bool(first));
                if(prev&&next&&first&&displayNames.size()==57)
                {
                    first();expectEquals(mgr.getCurrentPreset()->getName(),displayNames[0]);
                    // Check both directions across every category boundary and CHOW subsection.
                    for(size_t i=1;i<displayNames.size();++i){next->onClick();expectEquals(mgr.getCurrentPreset()->getName(),displayNames[i]);}
                    for(int i=int(displayNames.size())-2;i>=0;--i){prev->onClick();expectEquals(mgr.getCurrentPreset()->getName(),displayNames[size_t(i)]);}
                }
            }
        }

        beginTest ("Independent analyzer window size, close lifecycle and capture stop");
        {
            RealtimeAnalyzerTap tap;tap.prepare(48000.0);
            int closed=0;
            {
                SignalAnalyzerWindow window(tap,false);
                expect(window.getMaximiseButton()!=nullptr);
                {
                    juce::Component desktop;desktop.setSize(1920,1080);
                    desktop.addAndMakeVisible(window);
                    window.setBounds(40,50,780,460);
                    window.maximiseButtonPressed();
                    expect(window.isFullScreen());expectEquals(window.getWidth(),1920);expectEquals(window.getHeight(),1080);
                    window.maximiseButtonPressed();expect(!window.isFullScreen());
                    desktop.removeChildComponent(&window);
                    window.setSize(780,460);
                    window.setVisible(false);
                }
                expect(!window.isAnalyzing());expect(tap.source()==RealtimeAnalyzerTap::Off);
                expect(window.getWidth()>=780);expect(window.getHeight()>=430);
                window.onClosed=[&]{++closed;};
                window.setAnalysisVisible(true);expect(window.isVisible());expect(window.isAnalyzing());
                expect(tap.source()==RealtimeAnalyzerTap::Output);
                window.setSize(640,400);auto* content=window.getContentComponent();expect(content!=nullptr);
                if(content){
                    expect(content->getWidth()>=600);expect(content->getHeight()>=300);
                    auto* in=dynamic_cast<juce::TextButton*>(content->findChildWithID("analyzer-input"));
                    auto* out=dynamic_cast<juce::TextButton*>(content->findChildWithID("analyzer-output"));
                    auto* view=dynamic_cast<juce::TextButton*>(content->findChildWithID("analyzer-view"));
                    expect(in!=nullptr&&out!=nullptr&&view!=nullptr);
                    if(in&&out&&view){
                        expect(!in->getToggleState()&&out->getToggleState());
                        in->onClick();expect(tap.source()==RealtimeAnalyzerTap::Input);expect(in->getToggleState()&&!out->getToggleState());
                        out->onClick();expect(tap.source()==RealtimeAnalyzerTap::Output);expect(!in->getToggleState()&&out->getToggleState());
                        view->onClick();expect(view->getToggleState());view->onClick();expect(!view->getToggleState());
                        const auto dir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
                        if(dir.isNotEmpty()&&juce::File(dir).isDirectory()){
                            const auto im=content->createComponentSnapshot(content->getLocalBounds(),true,1.f);
                            auto path=juce::File(dir).getChildFile("native-analyzer-window.png");
                            if(auto file=path.createOutputStream()){file->setPosition(0);file->truncate();juce::PNGImageFormat png;expect(png.writeImageToStream(im,*file));}
                        }
                    }
                }
                window.closeButtonPressed();expect(!window.isVisible());expect(!window.isAnalyzing());
                expect(tap.source()==RealtimeAnalyzerTap::Off);expectEquals(closed,1);
                window.setAnalysisVisible(true);expect(window.isAnalyzing());
            }
            expect(tap.source()==RealtimeAnalyzerTap::Off);expectEquals(closed,1);
        }
        beginTest ("Delay popup parameters visible with original VTS attachments");
        BYOD plugin;
        struct ProbeEditor final : juce::AudioProcessorEditor
        {
            explicit ProbeEditor (BYOD& p) : AudioProcessorEditor (p) {}
        } editor (plugin);
        chowdsp::HostContextProvider context (plugin, editor);
        auto delay = plugin.getProcChain().getProcStore().createProcByName ("Delay");
        expect (delay != nullptr);
        if (delay == nullptr) return;
        ToneLabDetailsStrip strip (*delay, context);
        strip.setVisible (true);
        strip.setSize (270, 40);
        expectEquals (strip.getNumChildComponents(), 3);
        int choiceCount = 0, toggleCount = 0;
        for (auto* holder : strip.getChildren())
        {
            const auto id = holder->getComponentID();
            expect (holder->getWidth() > 0 && holder->getHeight() > 0);
            auto* param = delay->getVTS().getParameter (id);
            expect (param != nullptr);
            if (param == nullptr) continue;
            for (auto* control : holder->getChildren())
            {
                if (auto* box = dynamic_cast<juce::ComboBox*> (control))
                {
                    ++choiceCount;
                    auto* p = dynamic_cast<juce::AudioParameterChoice*> (param);
                    expect (p != nullptr);
                    if (p == nullptr) continue;
                    expectEquals (box->getNumItems(), p->choices.size());
                    box->setSelectedId (2, juce::sendNotificationSync);
                    expectEquals (p->getIndex(), 1);
                }
                if (auto* button = dynamic_cast<juce::ToggleButton*> (control))
                {
                    ++toggleCount;
                    auto* p = dynamic_cast<juce::AudioParameterBool*> (param);
                    expect (p != nullptr);
                    if (p == nullptr) continue;
                    const auto before = p->get();
                    button->setToggleState (! before, juce::sendNotificationSync);
                    expect (p->get() == ! before);
                }
            }
            strip.toggleParamsEnabled ({ id }, false);
            expect (! holder->isEnabled());
            strip.toggleParamsEnabled ({ id }, true);
            expect (holder->isEnabled());
        }
        expectEquals (choiceCount, 1);
        expectEquals (toggleCount, 2);

        beginTest ("Four Delay knobs remain legible at the original pedal size and zoom");
        {
            KnobsComponent knobs(*delay,delay->getVTS(),juce::Colours::black,juce::Colours::cyan,context);
            ProcessorLNF style;knobs.setLookAndFeel(&style);
            knobs.setCompactLayout(true);
            for(auto size:{juce::Point<int>{262,105},juce::Point<int>{390,160}})
            {
                knobs.setSize(size.x,size.y);
                int sliders=0,firstY=-1;
                for(auto* c:knobs.getChildren())
                    if(auto* slider=dynamic_cast<juce::Slider*>(c))
                    {
                        ++sliders;
                        const auto area=slider->getLookAndFeel().getSliderLayout(*slider).sliderBounds;
                        expect(area.getWidth()>=45&&area.getHeight()>=40,"Readable dial");
                        expect(slider->getTextBoxHeight()>=16,"Readable parameter value");
                        if(firstY<0)firstY=slider->getY();else expectEquals(slider->getY(),firstY);
                        expect(knobs.getLocalBounds().contains(slider->getBounds()));
                    }
                expectEquals(sliders,4);
            }
            knobs.setLookAndFeel(nullptr);
        }
        beginTest ("Bypass button controls original on_off parameter");
        PowerButton power (juce::Colours::red);
        power.attachButton (delay->getVTS(), "on_off");
        auto* button = dynamic_cast<juce::DrawableButton*> (power.getChildComponent (0));
        auto* param = dynamic_cast<juce::AudioParameterBool*> (delay->getVTS().getParameter ("on_off"));
        expect (button != nullptr && param != nullptr);
        if (button != nullptr && param != nullptr)
        {
            button->setToggleState (false, juce::sendNotificationSync);
            expect (! param->get());
            button->setToggleState (true, juce::sendNotificationSync);
            expect (param->get());
        }
        beginTest("Selected inspector adjusts exactly the chosen duplicate processor");
        {
            auto& chain=plugin.getProcChain();
            BoardViewport viewport(plugin.getVTS(),chain,context);
            viewport.setSize(700,400);
            EditQuickInspector inspector(plugin);inspector.setSize(280,400);
            auto p1=chain.getProcStore().createProcByName("Clean Gain");
            auto p2=chain.getProcStore().createProcByName("Clean Gain");
            auto* first=p1.get();auto* second=p2.get();
            expect(first!=nullptr&&second!=nullptr);
            if(first!=nullptr&&second!=nullptr)
            {
                chain.getActionHelper().addProcessor(std::move(p1));chain.getActionHelper().addProcessor(std::move(p2));
                inspector.select(second->getEditor().getComponent());
                auto findRec=[&](auto&& self,juce::Component& current,const juce::String& id)->juce::Component*
                {
                    if(current.getComponentID()==id)return &current;
                    for(auto* child:current.getChildren())if(auto* match=self(self,*child,id))return match;
                    return nullptr;
                };
                auto* slider=dynamic_cast<juce::Slider*>(findRec(findRec,inspector,"gain"));
                auto* a=first->getVTS().getParameter("gain");auto* b=second->getVTS().getParameter("gain");
                expect(slider!=nullptr&&a!=nullptr&&b!=nullptr);
                if(slider!=nullptr&&a!=nullptr&&b!=nullptr)
                {
                    const auto original=a->getValue();slider->setValue(9.0,juce::sendNotificationSync);
                    expectWithinAbsoluteError(b->convertFrom0to1(b->getValue()),9.f,0.05f);
                    expectEquals(a->getValue(),original);
                    chain.getActionHelper().removeProcessor(second);
                    // A stale slider must not change a replacement or another identical effect.
                    slider->setValue(-9.0,juce::sendNotificationSync);expectEquals(a->getValue(),original);
                    inspector.select(first->getEditor().getComponent());
                    auto* current=dynamic_cast<juce::Slider*>(findRec(findRec,inspector,"gain"));expect(current!=nullptr);
                    if(current!=nullptr){current->setValue(3.0,juce::sendNotificationSync);expectWithinAbsoluteError(a->convertFrom0to1(a->getValue()),3.f,0.05f);}
                }
            }
        }
        beginTest("Full native editor keeps controls and seven-slot save visible at three window sizes");
        {
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
            BYOD candidate;
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
            candidate.prepareToPlay(48000,128);
            int bytes=0;const auto* data=BinaryData::getNamedResource("ToneLab_TC02A_chowpreset",bytes);
            expect(data!=nullptr&&bytes>0);if(data==nullptr||bytes<=0)return;
            chowdsp::Preset fixture(data,size_t(bytes));expect(fixture.isValid());if(!fixture.isValid())return;
            auto* state=fixture.getState();
            candidate.getProcChain().getStateHelper().loadProcChain(state,StateManager::getPluginVersionFromXML(state),true);
            ToneLabScenes::GlobalValues globals{};expect(ToneLabScenes::captureGlobals(candidate.getVTS(),globals));
            auto file=juce::File::createTempFile(".xml");juce::TemporaryFile cleanup(file);
            file.deleteFile(); // test-owned file only
            ToneLabScenes::SlotStore slots;
            expect(slots.storeSlot(0,juce::String::fromUTF8("煌びやかアルペジオ"),std::make_unique<juce::XmlElement>(*state),globals,file));
            expect(slots.storeSlot(1,juce::String::fromUTF8("調整用クリーン"),std::make_unique<juce::XmlElement>(*state),globals,file));
            const auto before=file.loadFileAsString();
            BYODPluginEditor visual(candidate,file);
            auto findRec=[&](auto&& self,juce::Component& current,const juce::String& id)->juce::Component*
            {
                if(current.getComponentID()==id)return &current;
                for(auto* child:current.getChildren())if(auto* match=self(self,*child,id))return match;
                return nullptr;
            };
            auto get=[&](const juce::String& id){return findRec(findRec,visual,id);};
            auto* mode=dynamic_cast<juce::TextButton*>(get("live-mode"));
            auto* save=get("live-save");auto* footer=get("live-scene-panel");auto* edit=get("edit-graph");auto* inspector=get("edit-quick-inspector");
            auto* live=get("live-quick-board");auto* header=get("live-tone-header");auto* midi=get("live-midi-foot");
            expect(mode&&save&&footer&&edit&&inspector&&live&&header&&midi);
            auto* panel=dynamic_cast<LiveScenePanel*>(footer);auto* spill=dynamic_cast<juce::TextButton*>(get("live-spillover"));
            auto* reset=get("tone-reset");auto* bankSave=get("live-bank-save");auto* bankLoad=get("live-bank-load");
            expect(panel&&spill&&reset&&bankSave&&bankLoad);
            if(!(mode&&save&&footer&&edit&&inspector&&live&&header&&midi))return;
            auto imageDir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
            auto render=[&](const juce::String& view)
            {
                if(imageDir.isEmpty())return;
                auto dir=juce::File(imageDir);if(!dir.isDirectory())return;
                auto im=visual.createComponentSnapshot(visual.getLocalBounds(),true,1.f);
                auto path=dir.getChildFile("native-"+view+"-"+juce::String(visual.getWidth())+"x"+juce::String(visual.getHeight())+".png");
                if(auto out=path.createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat encoder;expect(encoder.writeImageToStream(im,*out));}
            };
            for(auto size:{juce::Point<int>{1000,600},juce::Point<int>{1280,800},juce::Point<int>{1440,960}})
            {
                visual.setSize(size.x,size.y);visual.resized();
                expect(edit->isVisible()&&inspector->isVisible()&&!live->isVisible()&&save->isVisible()&&!header->isVisible());
                expect(edit->getWidth()>=650&&inspector->getWidth()>=190);
                expect(edit->getBottom()<=footer->getY());
                expect(save->getHeight()>=35);
                auto* target=dynamic_cast<juce::Label*>(get("live-selected-slot-caption"));
                expect(target&&target->isVisible()&&target->getText().contains(juce::String::fromUTF8("選択中の枠 01")));
                if(auto* list=dynamic_cast<juce::ComboBox*>(get("tone-list-caption")))
                {
                    if(const auto* preset=candidate.getPresetManager().getCurrentPreset())
                        expect(list->getText().contains(preset->getName()));
                    const auto lb=visual.getLocalArea(list,list->getLocalBounds());
                    expect(footer->getBounds().contains(lb));expect(lb.getX()<visual.getWidth()/4);
                }
                else expect(false);
                auto* meter=get("tone-processing-load");
                expect(meter&&meter->isVisible()&&meter->getWidth()>=85);
                auto* ig=get("tone-input-gain");auto* il=get("tone-input-level");
                auto* og=get("tone-output-gain");auto* ol=get("tone-output-level");
                expect(ig&&il&&og&&ol);
                if(ig&&il&&og&&ol){
                    expect(ig->getParentComponent()==il->getParentComponent()&&og->getParentComponent()==ol->getParentComponent());
                    expect(ig->getName()==juce::String::fromUTF8("入力調整")&&og->getName()==juce::String::fromUTF8("出力調整"));
                    expect(ig->getBounds().getBottom()<=il->getBounds().getY()&&og->getBounds().getBottom()<=ol->getBounds().getY());
                    expect(il->getBounds().getRight()<ol->getBounds().getX());
                    expect(il->getWidth()>=90&&ol->getWidth()>=90&&il->getHeight()>=12&&ol->getHeight()>=12);
                    expect(!il->getBounds().intersects(og->getBounds()));
                }
                for(const auto* id:{"tone-undo","tone-redo","tone-settings"})expect(get(id)!=nullptr);
                expect(get("live-save-target-name")==nullptr);
                if(reset)expect(visual.getLocalArea(reset,reset->getLocalBounds()).getY()<edit->getY());
                if(spill)expect(spill->getHeight()>=35&&spill->isEnabled());
                if(bankSave&&bankLoad)expect(bankSave->getHeight()>=35&&bankLoad->getHeight()>=35&&bankSave->isVisible()&&bankLoad->isVisible());
                for(const auto* id:{"live-load","live-key-assign","live-midi-foot","live-mode"})
                    if(auto* action=get(id))expect(action->getHeight()>=35);
                if(auto* canvas=dynamic_cast<juce::Viewport*>(edit))
                {
                    expect(canvas->getViewArea().getWidth()>=edit->getWidth()-30);
                    expect(canvas->getViewArea().getHeight()>=edit->getHeight()-30);
                }
                for(int i=0;i<9;++i)
                {
                    auto* slot=get(i==0?"live-previous":i==8?"live-next":"live-slot-"+juce::String(i));expect(slot!=nullptr);
                    if(slot)expect(slot->getHeight()>=110&&footer->getLocalBounds().contains(slot->getBounds()));
                }
                render("edit");
            }
            if(auto* load=dynamic_cast<juce::TextButton*>(get("live-load")))
            {
                load->onClick();
                if(auto* current=dynamic_cast<juce::ComboBox*>(get("tone-list-caption")))expect(current->getText().contains(juce::String::fromUTF8("煌びやかアルペジオ")));else expect(false);
            }
            if(panel!=nullptr)
            {
                ToneLabScenes::GlobalValues original{};expect(ToneLabScenes::captureGlobals(candidate.getVTS(),original));
                auto altered=original;altered[1]=original[1]>.5f?.25f:.75f;expect(ToneLabScenes::applyGlobals(candidate.getVTS(),altered));
                expect(panel->resetEditedTone());ToneLabScenes::GlobalValues actual{};expect(ToneLabScenes::captureGlobals(candidate.getVTS(),actual));expect(actual==original);
                auto bank=juce::File::createTempFile(".tonelab-bank.xml");juce::TemporaryFile bankCleanup(bank);bank.deleteFile();
                expect(panel->exportBank(bank));expect(bank.existsAsFile());expect(!panel->exportBank(file));
                expect(panel->importBank(bank));expectEquals(file.loadFileAsString(),before);
                auto invalid=juce::File::createTempFile(".xml");juce::TemporaryFile badCleanup(invalid);invalid.replaceWithText("<bad/>");expect(!panel->importBank(invalid));expectEquals(file.loadFileAsString(),before);
                candidate.setMonitorArmed(true);expect(!panel->resetEditedTone());expect(!panel->importBank(bank));
                expect(candidate.setLiveSpillover(true));expect(candidate.getLiveSpillover());candidate.setMonitorArmed(false);
            }
            candidate.getPresetManager().setIsDirty(true);
            if(panel)panel->refreshFromEditor();
            if(auto* current=dynamic_cast<juce::ComboBox*>(get("tone-list-caption")))expect(current->getText().endsWith("*"));else expect(false);
            mode->onClick();expect(candidate.isLivePerformance());expect(!candidate.isMonitorArmed());
            expect(!candidate.setLiveSpillover(false));expect(candidate.getLiveSpillover());
            for(auto size:{juce::Point<int>{1000,600},juce::Point<int>{1280,800},juce::Point<int>{1440,960}})
            {
                visual.setSize(size.x,size.y);visual.resized();
                expect(live->isVisible()&&header->isVisible()&&!edit->isVisible()&&!inspector->isVisible()&&save->isVisible());
                if(auto* il=get("tone-input-level"))expect(il->getParentComponent()==get("tone-title-bar")&&il->isVisible());else expect(false);
                if(auto* ol=get("tone-output-level"))expect(ol->getParentComponent()==get("tone-title-bar")&&ol->isVisible());else expect(false);
                expect(live->getHeight()>180&&live->getBottom()<=footer->getY());
                const auto m=visual.getLocalArea(midi,midi->getLocalBounds());
                const auto s=visual.getLocalArea(save,save->getLocalBounds());
                expect(footer->getBounds().contains(header->getBounds()));
                expect(header->getY()==m.getY()&&header->getHeight()==m.getHeight());
                expect(header->getWidth()<visual.getWidth()/2&&header->getRight()<=m.getX());
                expect(m.getRight()<=s.getX()&&m.getWidth()>=90);
                expect(live->getY()<header->getY());
                if(auto* tone=dynamic_cast<juce::Label*>(header))expect(tone->getText().isNotEmpty());
                render("live");
            }
            mode->onClick();expect(!candidate.isLivePerformance());
            expectEquals(file.loadFileAsString(),before);
        }
        beginTest("Graphic EQ on Cab IR -> EQ -> Gain -> Output exposes inert jacks; valid drag creates a loop only on release");
        for(bool legacy:{false,true})
        {
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
            BYOD candidate;candidate.prepareToPlay(48000,128);candidate.setMonitorArmed(false);
            auto& c=candidate.getProcChain();auto& h=c.getActionHelper();auto& input=c.getInputProcessor();
            auto cab=c.getProcStore().createProcByName("Amp IRs");auto* cabPtr=cab.get();
            auto cw=input.getOutputConnection(0,0);h.replaceConnectionWithProcessor(std::move(cab),cw);
            auto eq=c.getProcStore().createProcByName("Graphic EQ");auto* source=eq.get();
            auto ew=cabPtr->getOutputConnection(0,0);h.replaceConnectionWithProcessor(std::move(eq),ew);
            auto gain=c.getProcStore().createProcByName("Clean Gain");auto* gainPtr=gain.get();
            auto gw=source->getOutputConnection(0,0);h.replaceConnectionWithProcessor(std::move(gain),gw);
            auto wet=c.getProcStore().createProcByName("Delay");auto* delay=wet.get();h.addProcessor(std::move(wet));
            if(legacy)h.addConnection({source,0,delay,0});
            auto file=juce::File::createTempFile(".xml");juce::TemporaryFile cleanup(file);file.deleteFile();
            BYODPluginEditor visual(candidate,file);visual.setSize(1280,800);visual.resized();
            BoardComponent* board=nullptr;CableView* view=nullptr;
            auto find=[&](auto&& self,juce::Component& current)->void
            {
                if(auto* b=dynamic_cast<BoardComponent*>(&current))board=b;
                if(auto* v=dynamic_cast<CableView*>(&current))view=v;
                for(auto* child:current.getChildren())self(self,*child);
            };find(find,visual);
            expect(board&&view);if(!(board&&view))continue;
            auto* sourceEd=board->findEditorForProcessor(source);auto* wetEd=board->findEditorForProcessor(delay);
            expect(sourceEd&&wetEd);if(!(sourceEd&&wetEd))continue;
            board->setSize(1440,720);
            if(auto* ed=board->findEditorForProcessor(cabPtr))ed->setTopLeftPosition(165,110);
            sourceEd->setTopLeftPosition(465,110);wetEd->setTopLeftPosition(760,400);
            if(auto* ed=board->findEditorForProcessor(gainPtr))ed->setTopLeftPosition(815,110);
            board->refreshLoopPortProjection();
            auto capture=[&](const juce::String& filename)
            {
                const auto dir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
                if(dir.isNotEmpty()&&juce::File(dir).isDirectory())
                {
                    view->updateCablePositions();
                    auto im=board->createComponentSnapshot(board->getLocalBounds(),true,1.f);
                    auto file=juce::File(dir).getChildFile(filename);
                    if(auto out=file.createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat png;expect(png.writeImageToStream(im,*out));}
                }
            };
            if(!legacy)capture("native-graphic-eq-dormant.png");
            expect(sourceEd->hasDormantPorts());expect(sourceEd->getDormantPort(false)->isVisible()&&sourceEd->getDormantPort(true)->isVisible());
            expect(!sourceEd->hasProjectedLoopPorts());
            expectEquals(c.getProcessors().size(),4);
            const auto before=c.getStateHelper().saveProcChain(true);
            const auto pos=sourceEd->getDormantPort(false)->getBounds().getCentre()+sourceEd->getPosition();
            expect(view->dormantSendAt(pos,sourceEd->getDormantPort(false))==sourceEd);
            const auto wetPos=CableViewPortLocationHelper::getPortLocation({wetEd,0,true});
            const auto retPos=sourceEd->getDormantPort(true)->getBounds().getCentre()+sourceEd->getPosition();
            candidate.setMonitorArmed(true);
            expect(!view->beginDormantSend(sourceEd));
            expect(!view->completeDormantReturn(sourceEd,delay,0));
            expect(c.getStateHelper().saveProcChain(true)->isEquivalentTo(before.get(),true));
            candidate.setMonitorArmed(false);
            if(!legacy)
            {
                expect(ToneLabRouting::canCreateSourcePorts(c,source));
                expect(!ToneLabRouting::validInitialPortConnection(c,source,gainPtr,0,true),"Downstream return would feedback");
                expect(view->beginDormantSend(sourceEd));
                expect(c.getStateHelper().saveProcChain(true)->isEquivalentTo(before.get(),true),"No nodes on drag start");
                expect(!view->finishDormantSend({0,0}));
                expect(c.getStateHelper().saveProcChain(true)->isEquivalentTo(before.get(),true),"Cancelled drag is inert");
                expect(view->beginDormantSend(sourceEd));
                expect(view->finishDormantSend(wetPos));
            }
            else
            {
                expect(!ToneLabRouting::canCreateSourcePorts(c,source));
                expect(view->dormantReturnAt(retPos,delay,0)==sourceEd);
                expect(view->completeDormantReturn(sourceEd,delay,0));
            }
            expectEquals(c.getProcessors().size(),6);expectEquals(int(ToneLabRouting::portGroups(c).size()),1);
            auto groups=ToneLabRouting::portGroups(c);if(groups.empty())continue;
            auto& group=groups.front();expect(group.source==source);expect(sourceEd->hasProjectedLoopPorts());expect(!sourceEd->hasDormantPorts());
            auto* dry=group.mixer->getVTS().getParameter("gain0");expectWithinAbsoluteError(dry->convertFrom0to1(dry->getValue()),0.f,.05f);
            expect(group.mixer->getOutputConnection(0,0).endProc==gainPtr);
            expect(group.send->getOutputConnection(0,0).endProc==delay);
            if(legacy){expectEquals(delay->getNumOutputConnections(0),1);capture("native-graphic-eq-connected.png");}
            else expectEquals(delay->getNumOutputConnections(0),0);
            expect(candidate.getUndoManager().undo());board->refreshLoopPortProjection();
            expect(sourceEd->hasDormantPorts());expectEquals(c.getProcessors().size(),4);
            expect(c.getStateHelper().saveProcChain(true)->isEquivalentTo(before.get(),true));
        }
        beginTest("Graphic EQ feeding a previously generated return node is not falsely rejected");
        {
            BYOD nested;nested.prepareToPlay(48000,128);auto& c=nested.getProcChain();auto& h=c.getActionHelper();
            auto gain=c.getProcStore().createProcByName("Clean Gain");auto* g=gain.get();auto wire=c.getInputProcessor().getOutputConnection(0,0);
            h.replaceConnectionWithProcessor(std::move(gain),wire);
            auto eq=c.getProcStore().createProcByName("Graphic EQ");auto* effect=eq.get();auto next=g->getOutputConnection(0,0);
            h.replaceConnectionWithProcessor(std::move(eq),next);
            auto outer=h.createParallelLoop(effect,true);expect(outer.has_value());
            if(outer)
            {
                expect(effect->getOutputConnection(0,0).endProc==outer->mixer);
                expect(ToneLabRouting::canCreateSourcePorts(c,effect));
                auto inner=h.createParallelPorts(effect);expect(inner.has_value());
                if(inner)
                {
                    expectEquals(int(ToneLabRouting::portGroups(c).size()),2);
                    expect(inner->mixer->getOutputConnection(0,0).endProc==outer->mixer);
                    expect(nested.getUndoManager().undo());
                }
            }
        }
        beginTest("Dormant routing support inventory uses actual audio port types, not processor categories");
        {
            BYOD inventory;auto& store=inventory.getProcChain().getProcStore();int supported=0,unsupported=0;
            juce::StringArray excluded;
            for(const auto& [name,entry]:ProcessorStore::getStoreMap())
            {
                auto p=store.createProcByName(name);expect(p!=nullptr);if(!p)continue;
                if(ToneLabRouting::uniqueMainAudioOutput(p.get()))++supported;
                else{++unsupported;excluded.add(name);}
            }
            logMessage("Dormant jacks support "+juce::String(supported)+" processors; explicit special cases "+juce::String(unsupported)+": "+excluded.joinIntoString(", "));
            expect(supported>50);expect(unsupported>0);
        }
        beginTest("A single audio output plus its original modulation or level outputs can also expose jacks");
        {
            BYOD candidate;candidate.prepareToPlay(48000,128);auto& c=candidate.getProcChain();auto& h=c.getActionHelper();
            auto comp=c.getProcStore().createProcByName("Compressor");auto* compressor=comp.get();
            auto wire=c.getInputProcessor().getOutputConnection(0,0);h.replaceConnectionWithProcessor(std::move(comp),wire);
            expect(compressor->getNumOutputs()>1);expect(ToneLabRouting::supportsSourcePorts(c,compressor));
            auto group=h.createParallelPorts(compressor);expect(group.has_value());
            if(group){expectEquals(int(ToneLabRouting::portGroups(c).size()),1);expectEquals(compressor->getNumOutputConnections(1),0);}
        }
        beginTest("Return-first wiring on a detached effect, no default create buttons and real role labels");
        {
            BYOD candidate;candidate.prepareToPlay(48000,128);auto& c=candidate.getProcChain();auto& h=c.getActionHelper();
            auto source=c.getProcStore().createProcByName("Graphic EQ");auto* eq=source.get();h.addProcessor(std::move(source));
            auto other=c.getProcStore().createProcByName("Delay");auto* wet=other.get();h.addProcessor(std::move(other));
            expect(ToneLabRouting::canCreateSourcePorts(c,eq));
            auto group=h.createParallelPorts(eq,wet,0,true);expect(group.has_value());
            if(group)
            {
                expectEquals(group->mixer->getNumOutputConnections(0),0);
                expect(wet->getOutputConnection(0,0).endProc==group->mixer);
                expectEquals(int(ToneLabRouting::portGroups(c).size()),1);
                expect(candidate.getUndoManager().undo());expectEquals(c.getProcessors().size(),2);
            }
        }
        beginTest("Physical-style source jacks map to real SEND and RETURN nodes, survive an open return, and reject feedback");
        {
            BYOD groupPlugin;groupPlugin.prepareToPlay(48000,128);
            auto& c=groupPlugin.getProcChain();auto& h=c.getActionHelper();auto& input=c.getInputProcessor();
            auto clean=c.getProcStore().createProcByName("Clean Gain");auto* source=clean.get();
            auto wire=input.getOutputConnection(0,0);h.replaceConnectionWithProcessor(std::move(clean),wire);
            auto before=c.getStateHelper().saveProcChain(true);
            expect(ToneLabRouting::canCreateSourcePorts(c,source));
            auto group=h.createParallelPorts(source);expect(group.has_value());
            if(group)
            {
                expectEquals(int(ToneLabRouting::portGroups(c).size()),1);
                auto* dryGain=group->mixer->getVTS().getParameter("gain0");
                expectWithinAbsoluteError(dryGain->convertFrom0to1(dryGain->getValue()),0.f,.05f);
                expect(!ToneLabRouting::canCreateSourcePorts(c,source));
                struct Probe final:juce::AudioProcessorEditor{Probe(BYOD& p):AudioProcessorEditor(p){}} probe(groupPlugin);
                chowdsp::HostContextProvider context(groupPlugin,probe);
                BoardComponent board(c,context);board.setSize(1440,720);board.refreshLoopPortProjection();
                auto* sourceEditor=board.findEditorForProcessor(source);auto* send=board.findEditorForProcessor(group->send);auto* mix=board.findEditorForProcessor(group->mixer);
                expect(sourceEditor&&send&&mix);
                if(sourceEditor&&send&&mix)
                {
                    sourceEditor->setTopLeftPosition(350,190);
                    expect(sourceEditor->hasProjectedLoopPorts());expect(!send->isVisible()&&!mix->isVisible());
                    expect(!sourceEditor->getPort(0,false)->isVisible());
                    expect(mix->getPort(0,false)->getParentComponent()==sourceEditor);
                    expect(send->getPort(0,false)->getParentComponent()==sourceEditor);
                    auto* ret=mix->getPort(1,true);expect(ret->getParentComponent()==sourceEditor);
                    expect(sourceEditor->getLocalBounds().contains(ret->getBounds()));
                    CableView* view=nullptr;for(auto* child:board.getChildren())if(auto* v=dynamic_cast<CableView*>(child))view=v;
                    expect(view!=nullptr);
                    if(view)
                    {
                        auto* ports=view->getPortLocationHelper();
                        const auto sendPos=CableViewPortLocationHelper::getPortLocation({send,0,false});
                        auto hit=ports->getNearestPort(sendPos,send->getPort(0,false));
                        expect(hit.editor==send&&!hit.isInput&&hit.portIndex==0);
                        const auto outPos=CableViewPortLocationHelper::getPortLocation({mix,0,false});
                        hit=ports->getNearestPort(outPos,mix->getPort(0,false));
                        expect(hit.editor==mix&&!hit.isInput&&hit.portIndex==0);
                        const auto returnPos=CableViewPortLocationHelper::getPortLocation({mix,1,true});
                        expect(ports->getNearestInputPort(returnPos,group->mixer).editor!=mix,"No self feedback");
                        auto wet=c.getProcStore().createProcByName("Delay");auto* delay=wet.get();h.addProcessor(std::move(wet));
                        board.refreshLoopPortProjection();
                        auto* wetEditor=board.findEditorForProcessor(delay);
                        expect(wetEditor!=nullptr);
                        if(wetEditor)
                        {
                            wetEditor->setTopLeftPosition(720,410);
                            auto wetPos=CableViewPortLocationHelper::getPortLocation({wetEditor,0,true});
                            const auto wetHit=ports->getNearestInputPort(wetPos,group->send);
                            expect(wetHit.editor==wetEditor);
                            h.addConnection({group->send,0,delay,0});
                            auto returnHit=ports->getNearestInputPort(returnPos,delay);
                            expect(returnHit.editor==mix&&returnHit.portIndex==1&&returnHit.isInput);
                            h.addConnection({delay,0,group->mixer,1});
                            board.refreshLoopPortProjection();
                            expect(ports->isInputPortConnected({mix,1,true}));
                            expectEquals(int(ToneLabRouting::inspect(c).loops.size()),1);
                            auto state=c.getStateHelper().saveProcChain(true);
                            BYOD restored;restored.prepareToPlay(48000,128);
                            restored.getProcChain().getStateHelper().loadProcChain(state.get(),StateManager::getPluginVersionFromXML(state.get()),true);
                            expectEquals(int(ToneLabRouting::portGroups(restored.getProcChain()).size()),1);
                            board.setLoopInternalsVisible(true);
                            expect(send->isVisible()&&mix->isVisible());expect(ret->getParentComponent()==mix);
                            board.setLoopInternalsVisible(false);
                            expect(ret->getParentComponent()==sourceEditor);
                            h.removeConnection({delay,0,group->mixer,1});board.refreshLoopPortProjection();
                            expect(ret->getParentComponent()==sourceEditor);
                            expect(!ports->isInputPortConnected({mix,1,true}));
                            expect(groupPlugin.getUndoManager().undo());board.refreshLoopPortProjection();
                            expect(ports->isInputPortConnected({mix,1,true}));
                            if(view)view->updateCablePositions();
                            const auto dir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
                            if(dir.isNotEmpty()&&juce::File(dir).isDirectory())
                            {
                                auto im=board.createComponentSnapshot(board.getLocalBounds(),true,1.f);
                                auto file=juce::File(dir).getChildFile("native-source-loop-jacks.png");
                                if(auto out=file.createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat png;expect(png.writeImageToStream(im,*out));}
                            }
                        }
                    }
                }
            }
        }
        beginTest("Dangling delay SEND creates a real RETURN mixer without guessing the dry destination");
        {
            BYOD branch;branch.prepareToPlay(48000,128);
            auto& c=branch.getProcChain();auto& input=c.getInputProcessor();
            auto wet=c.getProcStore().createProcByName("Delay");expect(wet!=nullptr);
            if(wet!=nullptr)
            {
                auto* delay=wet.get();
                c.getActionHelper().addProcessor(std::move(wet));
                expect(!ToneLabRouting::eligible(c,delay));
                c.getActionHelper().addConnection({&input,0,delay,0});
                bool dangling=false;ConnectionInfo in{},dry{};
                expect(ToneLabRouting::eligible(c,delay,&in,&dry,&dangling)&&dangling);
                expect(dry.endProc==&c.getOutputProcessor());
                const auto before=c.getStateHelper().saveProcChain(true);
                auto extra=c.getProcStore().createProcByName("Clean Gain");auto* extraPtr=extra.get();
                c.getActionHelper().addProcessor(std::move(extra));c.getActionHelper().addConnection({&input,0,extraPtr,0});
                expect(!ToneLabRouting::eligible(c,delay));
                expect(!c.getActionHelper().createParallelLoop(delay));
                c.getActionHelper().removeProcessor(extraPtr);
                expect(ToneLabRouting::eligible(c,delay,&in,&dry,&dangling)&&dangling);
                auto loop=c.getActionHelper().createParallelLoop(delay);expect(loop.has_value());
                if(loop)
                {
                    const auto graph=ToneLabRouting::inspect(c);
                    expectEquals(int(graph.loops.size()),1);expectEquals(int(graph.edges.size()),5);
                    expectEquals(delay->getNumOutputConnections(0),1);
                    expect(delay->getOutputConnection(0,0).endProc==loop->mixer);
                    expectEquals(delay->getOutputConnection(0,0).endPort,1);
                    expectEquals(loop->mixer->getNumInputs(),4);
                    expect(loop->mixer->getOutputConnection(0,0).endProc==&c.getOutputProcessor());
                    struct Probe final:juce::AudioProcessorEditor{Probe(BYOD& p):AudioProcessorEditor(p){}} probe(branch);
                    chowdsp::HostContextProvider context(branch,probe);
                    ProcessorEditor mix(*loop->mixer,c,context);
                    for(auto size:{juce::Point<int>{144,96},juce::Point<int>{270,180},juce::Point<int>{414,276}})
                    {
                        mix.setSize(size.x,size.y);
                        for(int i=0;i<4;++i)
                        {
                            const auto socket=mix.getPort(i,true)->getBounds();
                            expect(mix.getLocalBounds().contains(socket));
                            expect(socket.getY()>=mix.proportionOfHeight(.167f));
                        }
                        expect(mix.getLocalBounds().contains(mix.getPort(0,false)->getBounds()));
                    }
                    expect(branch.getUndoManager().undo());
                    expectEquals(delay->getNumOutputConnections(0),0);
                    auto restored=c.getStateHelper().saveProcChain(true);
                    expect(restored->isEquivalentTo(before.get(),true));
                    expect(branch.getUndoManager().redo());
                    expectEquals(int(ToneLabRouting::inspect(c).loops.size()),1);
                    BoardComponent board(c,context);board.setSize(1440,720);
                    board.arrangeNewParallelLoop(delay,loop->send,loop->mixer);
                    auto* editor=board.findEditorForProcessor(loop->mixer);
                    CableView* view=nullptr;
                    for(auto* child:board.getChildren())if(auto* cable=dynamic_cast<CableView*>(child))view=cable;
                    expect(editor!=nullptr&&view!=nullptr);
                    if(editor&&view)
                    {
                        auto* ports=view->getPortLocationHelper();
                        expect(ports->isInputPortConnected({editor,0,true}));
                        expect(ports->isInputPortConnected({editor,1,true}));
                        expect(!ports->isInputPortConnected({editor,2,true}));
                        const auto socket=CableViewPortLocationHelper::getPortLocation({editor,2,true});
                        const auto picked=ports->getNearestInputPort(socket,delay);
                        expect(picked.editor==editor&&picked.portIndex==2&&picked.isInput,
                               "Free RETURN socket is a usable cable target");
                        const auto dir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
                        if(dir.isNotEmpty()&&juce::File(dir).isDirectory())
                        {
                            const auto im=board.createComponentSnapshot(board.getLocalBounds(),true,1.f);
                            auto path=juce::File(dir).getChildFile("native-dangling-send-repaired.png");
                            if(auto out=path.createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat png;expect(png.writeImageToStream(im,*out));}
                        }
                    }
                }
            }
        }
        beginTest("Internal SEND/RETURN wraps one serial effect, preserves dry route, and undoes as one transaction");
        {
            BYOD parallel;
            parallel.prepareToPlay(48000,128);
            auto& chain=parallel.getProcChain();
            auto& input=chain.getInputProcessor();
            expect(input.getNumOutputConnections(0)==1);if(input.getNumOutputConnections(0)!=1)return;
            auto originalWire=input.getOutputConnection(0,0);
            auto candidate=chain.getProcStore().createProcByName("Clean Gain");
            expect(candidate!=nullptr);if(candidate==nullptr)return;
            auto* effect=candidate.get();
            auto* gain=effect->getVTS().getParameter("gain");if(gain==nullptr){expect(false);return;}
            gain->setValueNotifyingHost(gain->convertTo0to1(-6.f));
            chain.getActionHelper().replaceConnectionWithProcessor(std::move(candidate),originalWire);
            expect(ToneLabRouting::eligible(chain,effect));
            auto initial=chain.getStateHelper().saveProcChain(true);
            auto render=[&]()
            {
                juce::AudioBuffer<float> b(2,128);juce::MidiBuffer midi;
                double energy=0.;int count=0;
                for(int block=0;block<80;++block)
                {
                    for(int n=0;n<128;++n)
                    {
                        const auto value=0.03f*float(std::sin(2.*juce::MathConstants<double>::pi*317.*(128*block+n)/48000.));
                        b.setSample(0,n,value);b.setSample(1,n,value);
                    }
                    chain.processAudio(b,midi);
                    if(block>=40)for(int n=0;n<128;++n){auto x=b.getSample(0,n);energy+=double(x)*x;++count;}
                }
                return std::sqrt(energy/double(juce::jmax(1,count)));
            };
            const auto baseline=render();expect(baseline>0.0001);
            const auto savedGain=gain->getValue();
            auto loop=chain.getActionHelper().createParallelLoop(effect);
            expect(loop.has_value());if(!loop)return;
            expectEquals(gain->getValue(),savedGain);
            const auto routing=ToneLabRouting::inspect(chain);
            expectEquals(int(routing.loops.size()),1);expectEquals(int(routing.edges.size()),5);
            int dry=0,send=0,ret=0;
            for(const auto& e:routing.edges)
            {
                if(e.role==ToneLabRouting::Role::Dry)++dry;
                if(e.role==ToneLabRouting::Role::Send)++send;
                if(e.role==ToneLabRouting::Role::Return)++ret;
            }
            expectEquals(dry,1);expectEquals(send,1);expectEquals(ret,1);
            expect(!ToneLabRouting::eligible(chain,effect));
            auto* dryLevel=loop->mixer->getVTS().getParameter("gain0");
            auto* wetLevel=loop->mixer->getVTS().getParameter("gain1");
            expect(dryLevel&&wetLevel);
            if(dryLevel&&wetLevel)
            {
                expectWithinAbsoluteError(dryLevel->convertFrom0to1(dryLevel->getValue()),-3.f,0.05f);
                expectWithinAbsoluteError(wetLevel->convertFrom0to1(wetLevel->getValue()),-12.f,0.05f);
                const double actual=render();
                const double expected=(std::pow(10.,-3./20.)+std::pow(10.,-6./20.)*std::pow(10.,-12./20.))/std::pow(10.,-6./20.);
                expectWithinAbsoluteError(actual/baseline,expected,0.18);
            }
            auto state=chain.getStateHelper().saveProcChain(true);
            expect(ProcessorChainStateHelper::validateProcChainState(state.get(),chain.getProcStore()));
            BYOD restored;restored.prepareToPlay(48000,128);
            restored.getProcChain().getStateHelper().loadProcChain(state.get(),StateManager::getPluginVersionFromXML(state.get()),true);
            expectEquals(int(ToneLabRouting::inspect(restored.getProcChain()).loops.size()),1);
            const auto undoDescription=parallel.getUndoManager().getUndoDescription();
            expect(parallel.getUndoManager().undo(),"Undo transaction: "+undoDescription);
            expect(ToneLabRouting::inspect(chain).loops.empty(),"Loop remained after undo transaction: "+undoDescription);
            auto undone=chain.getStateHelper().saveProcChain(true);expect(undone->isEquivalentTo(initial.get(),true),"Graph did not restore after undo transaction: "+undoDescription);
            expect(parallel.getUndoManager().redo());
            expectEquals(int(ToneLabRouting::inspect(chain).loops.size()),1);
            RoutingMiniMap map;auto copy=ToneLabLiveControls::snapshot(chain,0,-1);map.update(copy);map.setSize(760,114);
            expectEquals(map.diagramHeight(),114);
            const auto imageDir=juce::SystemStats::getEnvironmentVariable("TONE_LAB_NATIVE_PREVIEW_DIR",{});
            if(imageDir.isNotEmpty()&&juce::File(imageDir).isDirectory())
            {
                auto im=map.createComponentSnapshot(map.getLocalBounds(),true,1.f);
                auto path=juce::File(imageDir).getChildFile("native-send-return-routing.png");
                if(auto out=path.createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat encoder;expect(encoder.writeImageToStream(im,*out));}
            }
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
            BYOD performance;
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
            performance.prepareToPlay(48000,128);
            ToneLabScenes::GlobalValues globals{};expect(ToneLabScenes::captureGlobals(performance.getVTS(),globals));
            auto file=juce::File::createTempFile(".xml");juce::TemporaryFile cleanup(file);file.deleteFile();
            ToneLabScenes::SlotStore store;
            expect(store.storeSlot(0,"SEND / RETURN",std::make_unique<juce::XmlElement>(*state),globals,file));
            const auto unchanged=file.loadFileAsString();
            BYODPluginEditor editor(performance,file);editor.setSize(1440,960);
            auto findRec=[&](auto&& self,juce::Component& current,const juce::String& id)->juce::Component*
            {
                if(current.getComponentID()==id)return &current;
                for(auto* child:current.getChildren())if(auto* match=self(self,*child,id))return match;
                return nullptr;
            };
            auto* mode=dynamic_cast<juce::TextButton*>(findRec(findRec,editor,"live-mode"));expect(mode!=nullptr);
            if(mode!=nullptr)
            {
                mode->onClick();expect(performance.isLivePerformance());expect(!performance.isMonitorArmed());
                auto* route=findRec(findRec,editor,"live-routing-map");expect(route!=nullptr&&route->isVisible());
                if(route!=nullptr)expect(route->getHeight()>=114);
                if(imageDir.isNotEmpty()&&juce::File(imageDir).isDirectory())
                {
                    auto im=editor.createComponentSnapshot(editor.getLocalBounds(),true,1.f);
                    auto path=juce::File(imageDir).getChildFile("native-send-return-live.png");
                    if(auto out=path.createOutputStream()){out->setPosition(0);out->truncate();juce::PNGImageFormat encoder;expect(encoder.writeImageToStream(im,*out));}
                }
                mode->onClick();expect(!performance.isLivePerformance());
            }
            expectEquals(file.loadFileAsString(),unchanged);
        }
    }
};
static ToneLabUiTest toneLabUiTest;
