#include "processors/ProcessorStore.h"
#include "processors/other/ExternalVst3Node.h"
#include "live/LiveSceneBank.h"
#include <limits>

namespace
{
class SyntheticEffect final : public AudioProcessor
{
public:
    SyntheticEffect(float g=0.5f,int l=0)
        : AudioProcessor(BusesProperties().withInput("In",AudioChannelSet::stereo(),true)
                                          .withOutput("Out",AudioChannelSet::stereo(),true)), gain(g)
    { setLatencySamples(l); }
    const String getName() const override { return "Tone Lab synthetic test"; }
    void prepareToPlay(double,int) override { ++prepareCount; }
    void releaseResources() override {}
    void processBlock(AudioBuffer<float>& audio,MidiBuffer&) override
    {
        ++processCount;
        audio.applyGain(gain);
        if(invalidOutput) audio.setSample(0,0,std::numeric_limits<float>::infinity());
        if(dynamicLatency) setLatencySamples(3);
    }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int,const String&) override {}
    void getStateInformation(MemoryBlock& dest) override {dest.replaceAll(&gain,sizeof(gain));}
    void setStateInformation(const void* p,int s) override { if(s==sizeof(gain))std::memcpy(&gain,p,sizeof(gain)); }
    float gain;
    int prepareCount=0,processCount=0;
    bool invalidOutput=false,dynamicLatency=false;
};
class ExternalVst3HostTest final : public UnitTest
{
public:
    ExternalVst3HostTest():UnitTest("External VST3 Host Test"){}
    void runTest() override
    {
        using namespace ToneLabExternal;
        beginTest("No instance is a clean dry bypass and invalid configuration does not load");
        HostCore h;
        String error;
        AudioBuffer<float> b(2,64);
        b.clear();b.setSample(0,0,1.0f);b.setSample(1,0,-0.4f);
        expect(!h.process(b));expectEquals(b.getSample(0,0),1.0f);
        expect(!h.installOnControlThread(std::make_unique<SyntheticEffect>(),"test",nullptr,error));
        h.setProcessingConfiguration(48000,64);
        expect(!h.installOnControlThread(std::make_unique<SyntheticEffect>(0.25f,3),"latency",nullptr,error));
        expect(!h.isReady());

        beginTest("Zero-latency stereo processing and state capture");
        auto p=std::make_unique<SyntheticEffect>(0.25f);
        auto* probe=p.get();
        expect(h.installOnControlThread(std::move(p),"mock",nullptr,error));
        expect(h.isReady());expectEquals(probe->prepareCount,1);
        expect(h.process(b));expectEquals(b.getSample(0,0),0.25f);expectWithinAbsoluteError(b.getSample(1,0),-0.1f,0.00001f);
        expectEquals(probe->processCount,1);
        AudioBuffer<float> mono(1,17);mono.clear();mono.setSample(0,1,0.4f);
        expect(h.process(mono));expectWithinAbsoluteError(mono.getSample(0,1),0.1f,0.00001f);
        MemoryBlock state;
        expect(h.captureOnControlThread(state));expectEquals(int(state.getSize()),int(sizeof(float)));

        beginTest("Saved state is bounded, path-free, roundtrips with class identity");
        SavedState s;s.name="fixture";s.manufacturer="local";s.version="1.0";s.uid=12;s.legacyUid=13;s.valid=true;s.bytes=state;
        auto x=s.xml();expect(x!=nullptr);
        auto recovered=SavedState::fromXml(x.get());expect(recovered.valid);expect(recovered.bytes==state);
        expect(!x->hasAttribute("file"));
        PluginDescription d;d.name="fixture";d.manufacturerName="local";d.uniqueId=12;d.deprecatedUid=13;
        d.pluginFormatName="VST3";d.numInputChannels=2;d.numOutputChannels=2;
        expect(recovered.matches(d));
        d.name="other";expect(!recovered.matches(d));
        d.name="fixture";d.isInstrument=true;expect(!recovered.matches(d));
        d.isInstrument=false;d.name="Guitar Tone Lab";expect(!allowedDescriptor(d));
        x->deleteAllChildElements();x->addTextElement("99999999999999.x");
        expect(!SavedState::fromXml(x.get()).valid);
        auto bad=s.xml();bad->deleteAllChildElements();bad->addTextElement("4.z");
        expect(!SavedState::fromXml(bad.get()).valid);
        expect(!validSelectedFile(File{}));

        beginTest("Restoration into a separate instance and dynamic-latency rejection");
        HostCore second;second.setProcessingConfiguration(44100,64);
        auto q=std::make_unique<SyntheticEffect>(1.0f);auto* probe2=q.get();
        expect(second.installOnControlThread(std::move(q),"fixture",&recovered,error));
        expectWithinAbsoluteError(probe2->gain,0.25f,0.000001f);
        b.clear();b.setSample(0,0,0.5f);
        expect(second.process(b));expectEquals(b.getSample(0,0),0.125f);
        probe2->dynamicLatency=true;
        b.setSample(0,0,0.5f);
        expect(!second.process(b));expectEquals(b.getSample(0,0),0.5f);
        expect(second.getFault()==Fault::latency);expect(!second.isReady());

        beginTest("Fault output preserves original dry input; reprepare must be explicit");
        probe->invalidOutput=true;b.clear();b.setSample(0,0,0.75f);
        expect(!h.process(b));expectEquals(b.getSample(0,0),0.75f);
        expect(h.getFault()==Fault::output);expect(!h.isReady());
        auto z=std::make_unique<SyntheticEffect>();auto* probe3=z.get();
        expect(h.installOnControlThread(std::move(z),"new",nullptr,error));
        h.setProcessingConfiguration(96000,128);
        expect(!h.isReady());expect(!h.process(b));expectEquals(probe3->prepareCount,1);expectEquals(probe3->processCount,0);

        beginTest("Graph node exists and saved state cannot auto-execute");
        ProcessorStore store;
        auto node=store.createProcByName(nodeName);
        expect(node!=nullptr);
        if(node!=nullptr)
        {
            auto* ext=dynamic_cast<ExternalVst3Node*>(node.get());
            expect(ext!=nullptr);
            auto xml=node->toXML();
            xml->addChildElement(s.xml().release());
            node->fromXML(xml.get(),chowdsp::Version{std::string_view{JucePlugin_VersionString}});
            expect(ext->stateForTests().valid);
            node->prepareProcessing(48000,64);
            b.clear();b.setSample(0,0,0.5f);node->processAudioBlock(b);
            expectEquals(b.getSample(0,0),0.5f);
            auto round=node->toXML();
            expect(SavedState::fromXml(round->getChildByName("external_vst3_state")).bytes==state);
            // Live Scene rejects placeholders instead of silently using wrong tones.
            XmlElement graph("proc_chain"); graph.addChildElement(new XmlElement("External_VST3"));
            LiveSceneGraph live;
            expect(!live.load(graph));
        }
    }
};
static ExternalVst3HostTest externalTest;
} // namespace
