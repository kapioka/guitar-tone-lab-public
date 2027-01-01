#include "GuitarMLAmp.h"
#include "ToneLabGuitarMLBank.h"
#include "gui/ToneLabUiSupport.h"
#include "gui/utils/ErrorMessageView.h"
#include "gui/utils/ModulatableSlider.h"

namespace RONNTags
{
const juce::StringArray guitarMLModelResources {
    "BluesJrAmp_VolKnob_json",
    "TS9_DriveKnob_json",
    "MesaRecMini_ModernChannel_GainKnob_json",
};

const juce::StringArray guitarMLModelNames {
    "Blues Jr.",
    "TS9",
    "Mesa Mini Rectifier (Modern)",
};

const auto numBuiltInModels = (int) guitarMLModelResources.size();
const int numAllModels = numBuiltInModels + (int) std::size (ToneLabGuitarMLBank::models);

const String modelTag = "model";
const String gainTag = "gain";
const String conditionTag = "condition";
const String sampleRateCorrFilterTag = "sample_rate_corr_filter";
const String customModelTag = "custom_model";
constexpr std::string_view modelNameTag = "byod_guitarml_model_name";
} // namespace RONNTags

GuitarMLAmp::GuitarMLAmp (UndoManager* um) : BaseProcessor ("GuitarML", createParameterLayout(), um)
{
    using namespace ParameterHelpers;
    loadParameterPointer (gainParam, vts, RONNTags::gainTag);
    conditionParam.setParameterHandle (getParameterPointer<chowdsp::FloatParameter*> (vts, RONNTags::conditionTag));
    loadParameterPointer (sampleRateCorrectionFilterParam, vts, RONNTags::sampleRateCorrFilterTag);
    addPopupMenuParameter (RONNTags::sampleRateCorrFilterTag);

    loadModel (0); // load Blues Jr. model by default

    uiOptions.backgroundColour = Colours::cornsilk.darker();
    uiOptions.powerColour = Colours::cyan;
    uiOptions.info.description = "An implementation of the neural LSTM guitar amp modeller used by the GuitarML project. Supports loading custom models that are compatible with the GuitarML Protues plugin";
    uiOptions.info.authors = StringArray { "Keith Bloemer", "Jatin Chowdhury" };
    uiOptions.info.infoLink = "https://guitarml.com";

#if JUCE_INTEL
    if (juce::SystemStats::hasAVX() && juce::SystemStats::hasFMA3())
    {
        juce::Logger::writeToLog ("Using RNN model with AVX SIMD instructions!");
        lstm40CondModels[0].template emplace<rnn_avx::RNNAccelerated<2, 40, RecurrentLayerType::LSTMLayer, (int) RTNeural::SampleRateCorrectionMode::LinInterp>>();
        lstm40CondModels[1].template emplace<rnn_avx::RNNAccelerated<2, 40, RecurrentLayerType::LSTMLayer, (int) RTNeural::SampleRateCorrectionMode::LinInterp>>();
        lstm40NoCondModels[0].template emplace<rnn_avx::RNNAccelerated<1, 40, RecurrentLayerType::LSTMLayer, (int) RTNeural::SampleRateCorrectionMode::LinInterp>>();
        lstm40NoCondModels[1].template emplace<rnn_avx::RNNAccelerated<1, 40, RecurrentLayerType::LSTMLayer, (int) RTNeural::SampleRateCorrectionMode::LinInterp>>();
    }
#endif
}

GuitarMLAmp::~GuitarMLAmp() = default;

ParamLayout GuitarMLAmp::createParameterLayout()
{
    using namespace ParameterHelpers;
    auto params = createBaseParams();

    createGainDBParameter (params, RONNTags::gainTag, "Gain", -18.0f, 18.0f, 0.0f);
    createPercentParameter (params, RONNTags::conditionTag, "Condition", 0.5f);
    emplace_param<chowdsp::BoolParameter> (params, RONNTags::sampleRateCorrFilterTag, "Sample Rate Correction Filter", true);

    return { params.begin(), params.end() };
}

void GuitarMLAmp::loadModelFromJson (const chowdsp::json& modelJson, const String& newModelName)
{
    const auto& modelDataJson = modelJson.at ("model_data");
    const auto numInputs = modelDataJson.value ("input_size", 1);
    const auto hiddenSize = modelDataJson.value ("hidden_size", 0);
    const auto modelSampleRate = modelDataJson.value ("sample_rate", 44100.0);
    const auto rnnDelaySamples = jmax (1.0, processSampleRate / modelSampleRate);

    // The upstream built-in Mesa model uses -6 dB compensation. Determine it
    // from the actual saved model payload, not a prior menu selection or a mutable label.
    static const auto mesaReference = []()
    {
        int size=0;
        if (const auto* data=BinaryData::getNamedResource("MesaRecMini_ModernChannel_GainKnob_json",size); data!=nullptr&&size>0)
            return chowdsp::JSONUtils::fromBinaryData(data,size);
        return chowdsp::json{};
    }();
    const auto matchingMesa=mesaReference.contains("model_data") && mesaReference.contains("state_dict")
        && modelDataJson==mesaReference.at("model_data") && modelJson.at("state_dict")==mesaReference.at("state_dict");
    const float modelNormalization=matchingMesa ? 0.5f : 1.0f;

    const auto setupOutput = [&]
    {
        normalizationGain=modelNormalization;
        sampleRateCorrectionFilter.reset();
        sampleRateCorrectionFilter.calcCoefs (8100.0f,
                                              chowdsp::CoefficientCalculators::butterworthQ<float>,
                                              (processSampleRate < modelSampleRate * 1.1) ? 1.0f : 0.25f,
                                              (float) processSampleRate);
    };

    if (numInputs == 1 && hiddenSize == 40) // non-conditioned LSMT40
    {
        SpinLock::ScopedLockType modelChangingLock { modelChangingMutex };
        for (auto& modelVariant : lstm40NoCondModels)
        {
            modelVariant.visit (
                [rnnDelaySamples, &modelJson] (auto& model)
                {
                    model.initialise (modelJson);
                    model.prepare ((float) rnnDelaySamples);
                });
        }

        modelArch = ModelArch::LSTM40NoCond;
        setupOutput();
    }
    else if (numInputs == 2 && hiddenSize == 40) // conditioned LSMT40
    {
        SpinLock::ScopedLockType modelChangingLock { modelChangingMutex };
        for (auto& modelVariant : lstm40CondModels)
        {
            modelVariant.visit (
                [rnnDelaySamples, &modelJson] (auto& model)
                {
                    model.initialise (modelJson);
                    model.prepare ((float) rnnDelaySamples);
                });
        }

        modelArch = ModelArch::LSTM40Cond;
        setupOutput();
        conditionParam.reset();
    }
    else
    {
        // unsupported number of inputs!
        throw std::exception();
    }

    cachedModel = modelJson;
    if (newModelName.isNotEmpty())
        cachedModel[RONNTags::modelNameTag] = newModelName;

    modelChangeBroadcaster();
}

void GuitarMLAmp::loadModel (int modelIndex, Component* parentComponent)
{
    if (juce::isPositiveAndBelow (modelIndex, RONNTags::numBuiltInModels))
    {
        int modelDataSize = 0;
        const auto* modelData = BinaryData::getNamedResource (RONNTags::guitarMLModelResources[modelIndex].toRawUTF8(), modelDataSize);
        jassert (modelData != nullptr);

        const auto modelJson = chowdsp::JSONUtils::fromBinaryData (modelData, modelDataSize);
        loadModelFromJson (modelJson, RONNTags::guitarMLModelNames[modelIndex]);

        // Normalization is determined by the actual loaded model, including on state restore.
    }
    else if (modelIndex >= RONNTags::numBuiltInModels && modelIndex < RONNTags::numAllModels)
    {
        const auto& entry = ToneLabGuitarMLBank::models[(size_t) (modelIndex - RONNTags::numBuiltInModels)];
        try
        {
            int zipSize = 0;
            const auto* zipData = BinaryData::getNamedResource ("ToneLabProteusBank_zip", zipSize);
            if (zipData == nullptr || zipSize <= 0) throw std::runtime_error ("Model bank unavailable");
            juce::MemoryInputStream zipStream (zipData, (size_t) zipSize, false);
            juce::ZipFile bank (zipStream);
            const auto index = bank.getIndexOfFileName (entry.filename);
            if (index < 0) throw std::runtime_error ("Model bank entry missing");
            std::unique_ptr<juce::InputStream> stream (bank.createStreamForEntry (index));
            if (stream == nullptr) throw std::runtime_error ("Model bank entry unreadable");
            loadModelFromJson (chowdsp::JSONUtils::fromInputStream (*stream), juce::String::fromUTF8 (entry.label));
        }
        catch (const std::exception& ex)
        {
            loadModel (0);
            juce::Logger::writeToLog (juce::String ("GuitarML model bank load failed: ") + ex.what());
        }
    }
    else if (modelIndex == RONNTags::numAllModels)
    {
        customModelChooser = std::make_shared<FileChooser> ("GuitarML Model", File {}, "*.json", true, false, parentComponent);
        customModelChooser->launchAsync (FileBrowserComponent::FileChooserFlags::canSelectFiles,
                                         [this, safeParent = Component::SafePointer { parentComponent }] (const FileChooser& modelChooser)
                                         {
#if JUCE_IOS
                                             const auto chosenFile = modelChooser.getURLResult();
                                             if (chosenFile == URL {})
                                             {
                                                 modelChangeBroadcaster();
                                                 return;
                                             }

                                             try
                                             {
                                                 auto chosenFileStream = chosenFile.createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress));
                                                 const auto& modelJson = chowdsp::JSONUtils::fromInputStream (*chosenFileStream);
                                                 loadModelFromJson (modelJson, chosenFile.getLocalFile().getFileNameWithoutExtension());
                                             }
#else
                const auto chosenFile = modelChooser.getResult();
                if (chosenFile == File {})
                {
                    modelChangeBroadcaster();
                    return;
                }

                try
                {
                    const auto& modelJson = chowdsp::JSONUtils::fromFile (chosenFile);
                    loadModelFromJson (modelJson, chosenFile.getFileNameWithoutExtension());
                }
#endif
                                             catch (const std::exception& exc)
                                             {
                                                 loadModel (0);
                                                 const auto errorMessage = String { "Unable to load GuitarML model from file!\n\n" } + exc.what();
                                                 ErrorMessageView::showErrorMessage ("GuitarML Error",
                                                                                     errorMessage,
                                                                                     "OK",
                                                                                     safeParent.getComponent());
                                             }
                                         });
    }
    else
    {
        // Incorrect model index!
        jassertfalse;
        return;
    }
}

String GuitarMLAmp::getCurrentModelName() const
{
    return cachedModel.value (RONNTags::modelNameTag, "");
}

void GuitarMLAmp::prepare (double sampleRate, int samplesPerBlock)
{
    dsp::ProcessSpec spec { sampleRate, (uint32) samplesPerBlock, 2 };
    inGain.prepare (spec);
    inGain.setRampDurationSeconds (0.1);

    sampleRateCorrectionFilter.prepare (2);

    conditionParam.prepare (sampleRate, samplesPerBlock);
    conditionParam.setRampLength (0.05);

    processSampleRate = sampleRate;
    loadModelFromJson (cachedModel);

    dcBlocker.prepare (sampleRate, samplesPerBlock);

    // pre-buffering
    AudioBuffer<float> buffer (2, samplesPerBlock);
    for (int i = 0; i < 5000; i += samplesPerBlock)
    {
        buffer.clear();
        processAudio (buffer);
    }
}

void GuitarMLAmp::processAudio (AudioBuffer<float>& buffer)
{
    const SpinLock::ScopedTryLockType modelChangingLock { modelChangingMutex };
    if (! modelChangingLock.isLocked())
        return;

    const auto numChannels = buffer.getNumChannels();
    const auto numSamples = buffer.getNumSamples();

    if (modelArch == ModelArch::LSTM40NoCond)
    {
        inGain.setGainDecibels (gainParam->getCurrentValue() - 12.0f);
        inGain.process (buffer);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* x = buffer.getWritePointer (ch);
            lstm40NoCondModels[ch].visit ([x, numSamples] (auto& model)
                                          { model.process ({ x, (size_t) numSamples }, true); });
        }
    }
    else if (modelArch == ModelArch::LSTM40Cond)
    {
        conditionParam.process (numSamples);
        const auto* conditionData = conditionParam.getSmoothedBuffer();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* x = buffer.getWritePointer (ch);
            lstm40CondModels[ch].visit ([x, conditionData, numSamples] (auto& model)
                                        { model.process_conditioned ({ x, (size_t) numSamples }, { conditionData, (size_t) numSamples }, true); });
        }
    }

    if (sampleRateCorrectionFilterParam->get())
    {
        sampleRateCorrectionFilter.processBlock (buffer);
    }

    buffer.applyGain (normalizationGain);

    dcBlocker.processAudio (buffer);
}

std::unique_ptr<XmlElement> GuitarMLAmp::toXML()
{
    auto xml = BaseProcessor::toXML();
    xml->removeAttribute ("tone_lab_bank_id"); // Never persist a stale model ID after the user selects a different model.
    xml->setAttribute (RONNTags::customModelTag, cachedModel.dump());

    return std::move (xml);
}

void GuitarMLAmp::fromXML (XmlElement* xml, const chowdsp::Version& version, bool loadPosition)
{
    if (xml == nullptr) return;
    const auto modelJsonString = xml->getStringAttribute (RONNTags::customModelTag, {});
    const auto bankID = xml->getStringAttribute ("tone_lab_bank_id", {});
    try
    {
        // Full user-provided model state always takes precedence for backwards compatibility.
        if (modelJsonString.isNotEmpty())
        {
            const auto& modelJson = chowdsp::json::parse (modelJsonString.toStdString());
            loadModelFromJson (modelJson);
        }
        else if (bankID.isNotEmpty())
        {
            int modelIndex = -1;
            for (int i = 0; i < (int) std::size (ToneLabGuitarMLBank::models); ++i)
                if (bankID == juce::String::fromUTF8 (ToneLabGuitarMLBank::models[(size_t) i].id)) { modelIndex = i; break; }
            if (modelIndex < 0) throw std::runtime_error ("Unknown preset model bank ID");
            loadModel (modelIndex + RONNTags::numBuiltInModels);
        }
        else loadModel (0);
    }
    catch (...)
    {
        loadModel (0); // an invalid model must not leave the renderer in a broken state
        juce::Logger::writeToLog ("GuitarML preset model could not be loaded");
    }

    BaseProcessor::fromXML (xml, version, loadPosition);

    using namespace std::string_view_literals;
    if (version < chowdsp::Version { "1.1.4"sv })
    {
        // Sample rate correction filters were only added in version 1.1.4
        sampleRateCorrectionFilterParam->setValueNotifyingHost (0.0f);
    }
}

bool GuitarMLAmp::getCustomComponents (OwnedArray<Component>& customComps, chowdsp::HostContextProvider& hcp)
{
    using namespace chowdsp::ParamUtils;
    class MainParamSlider : public Slider
    {
    public:
        MainParamSlider (const ModelArch& modelArchitecture,
                         AudioProcessorValueTreeState& vts,
                         ModelChangeBroadcaster& modelChangeCaster,
                         chowdsp::HostContextProvider& hcp)
            : currentModelArch (modelArchitecture),
              gainSlider (*getParameterPointer<chowdsp::FloatParameter*> (vts, RONNTags::gainTag), hcp),
              conditionSlider (*getParameterPointer<chowdsp::FloatParameter*> (vts, RONNTags::conditionTag), hcp),
              gainAttach (vts, RONNTags::gainTag, gainSlider),
              conditionAttach (vts, RONNTags::conditionTag, conditionSlider)
        {
            for (auto* s : { &gainSlider, &conditionSlider })
                addChildComponent (s);

            hcp.registerParameterComponent (gainSlider, gainSlider.getParameter());
            hcp.registerParameterComponent (conditionSlider, conditionSlider.getParameter());

            modelChangeCallback = modelChangeCaster.connect<&MainParamSlider::updateSliderVisibility> (this);

            Component::setName (RONNTags::conditionTag + "__" + RONNTags::gainTag + "__");
        }

        void colourChanged() override
        {
            for (auto* s : { &gainSlider, &conditionSlider })
            {
                for (auto colourID : { Slider::textBoxOutlineColourId,
                                       Slider::textBoxTextColourId,
                                       Slider::textBoxBackgroundColourId,
                                       Slider::textBoxHighlightColourId,
                                       Slider::thumbColourId })
                {
                    s->setColour (colourID, findColour (colourID, false));
                }
            }
        }

        void updateSliderVisibility()
        {
            const auto usingConditionedModel = currentModelArch == ModelArch::LSTM40Cond;

            conditionSlider.setVisible (usingConditionedModel);
            gainSlider.setVisible (! usingConditionedModel);

            setName (usingConditionedModel ? "Condition" : "Gain");
        }

        void visibilityChanged() override
        {
            updateSliderVisibility();
        }

        void resized() override
        {
            for (auto* s : { &gainSlider, &conditionSlider })
            {
                s->setSliderStyle (getSliderStyle());
                s->setTextBoxStyle (getTextBoxPosition(), false, getTextBoxWidth(), getTextBoxHeight());
            }

            conditionSlider.setBounds (getLocalBounds());
            gainSlider.setBounds (getLocalBounds());
        }

    private:
        using SliderAttachment = AudioProcessorValueTreeState::SliderAttachment;

        const ModelArch& currentModelArch;
        ModulatableSlider gainSlider, conditionSlider;
        SliderAttachment gainAttach, conditionAttach;

        chowdsp::ScopedCallback modelChangeCallback;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainParamSlider)
    };

    class ModelChoiceBox : public ComboBox
    {
    public:
        ModelChoiceBox (GuitarMLAmp& processor, ModelChangeBroadcaster& modelChangeCaster)
        {
            addItemList (RONNTags::guitarMLModelNames, 1);
            addSeparator();
            std::map<juce::String, juce::PopupMenu> groups;
            for (int i = 0; i < (int) std::size (ToneLabGuitarMLBank::models); ++i)
            {
                const auto& model = ToneLabGuitarMLBank::models[(size_t) i];
                groups[juce::String::fromUTF8 (model.group)].addItem (RONNTags::numBuiltInModels + i + 1, juce::String::fromUTF8 (model.label));
            }
            for (auto& [name, menu] : groups)
                getRootMenu()->addSubMenu (name, menu);
            addSeparator();
            addItem (juce::String::fromUTF8 ("カスタムモデルを開く"), RONNTags::numAllModels + 1);
            setText (processor.getCurrentModelName(), dontSendNotification);

            modelChangeCallback = modelChangeCaster.connect ([this, &processor]
                                                             { setText (processor.getCurrentModelName(), dontSendNotification); });

            onChange = [this, &processor]
            {
                if (getSelectedId() > 0) processor.loadModel (getSelectedId() - 1, getTopLevelComponent());
            };

            Component::setName (RONNTags::modelTag + "__box");
        }

        void visibilityChanged() override
        {
            setName ("Model");
        }

    private:
        chowdsp::ScopedCallback modelChangeCallback;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModelChoiceBox)
    };

    customComps.add (std::make_unique<MainParamSlider> (modelArch, vts, modelChangeBroadcaster, hcp));
    customComps.add (std::make_unique<ModelChoiceBox> (*this, modelChangeBroadcaster));

    return false;
}

void GuitarMLAmp::addToPopupMenu (PopupMenu& menu)
{
    BaseProcessor::addToPopupMenu (menu);
    menu.addItem (juce::String::fromUTF8 ("GuitarML公式モデル配布元（内蔵モデルはダウンロード不要）"), []
                  { URL { "https://github.com/GuitarML/ToneLibrary" }.launchInDefaultBrowser(); });
    menu.addSeparator();
}
