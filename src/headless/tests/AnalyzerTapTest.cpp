#include "UnitTests.h"
#include "gui/SignalAnalyzerPanel.h"
#include "BYOD.h"
#include "live/SceneSlotStore.h"
#include <chrono>
class AnalyzerTapTest final:public juce::UnitTest
{
public:
    AnalyzerTapTest():UnitTest("Analyzer Tap Test"){}
    void runTest()override
    {
        beginTest("Optional real-time capture does not modify the input and stays disabled by default");
        RealtimeAnalyzerTap tap;tap.prepare(48000);std::array<float,RealtimeAnalyzerTap::frameSize> signal{};
        for(int i=0;i<RealtimeAnalyzerTap::frameSize;++i)signal[size_t(i)]=.25f*std::sin(juce::MathConstants<float>::twoPi*443.17f*float(i)/48000.f);
        const auto original=signal;RealtimeAnalyzerTap::Frame frame;
        tap.capture(RealtimeAnalyzerTap::Input,signal.data(),int(signal.size()));expect(!tap.takeLatest(frame));expect(signal==original);
        tap.setSource(RealtimeAnalyzerTap::Input);
        tap.capture(RealtimeAnalyzerTap::Output,signal.data(),int(signal.size()));expect(!tap.takeLatest(frame));
        for(int i=0;i<RealtimeAnalyzerTap::frameSize;i+=128)tap.capture(RealtimeAnalyzerTap::Input,signal.data()+i,128);
        expect(tap.takeLatest(frame));expect(frame.samples==signal);expect(frame.source==RealtimeAnalyzerTap::Input);
        expect(signal==original);
        beginTest("Native FFT detects a synthetic test tone in its true frequency range");
        ToneLabAnalysis::Spectrum sp;sp.update(frame);expect(std::abs(sp.peakFrequency-443.17f)<24.f);
        expect(*std::max_element(sp.db.begin(),sp.db.end())>-18.f);
        expect(*std::max_element(sp.db.begin(),sp.db.end())<-8.f);
        beginTest("Output mode discards obsolete input and delivers without a lock or audio mutation");
        tap.setSource(RealtimeAnalyzerTap::Output);
        tap.capture(RealtimeAnalyzerTap::Input,signal.data(),int(signal.size()));expect(!tap.takeLatest(frame));
        tap.capture(RealtimeAnalyzerTap::Output,signal.data(),int(signal.size()));expect(tap.takeLatest(frame));expect(frame.source==RealtimeAnalyzerTap::Output);
        expect(frame.samples==signal);tap.setSource(RealtimeAnalyzerTap::Off);expect(!tap.takeLatest(frame));
        beginTest("Actual standalone DSP output is invariant with analysis enabled");
        auto render=[&](RealtimeAnalyzerTap::Source mode)
        {
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
            BYOD plugin;
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
            plugin.prepareToPlay(48000.,128);
            plugin.getAnalyzerTap().setSource(mode);plugin.setMonitorArmed(true);
            juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;
            std::vector<float> rendered;rendered.reserve(128*240);
            int captured=0;
            const auto start=std::chrono::steady_clock::now();
            for(int b=0;b<240;++b)
            {
                for(int n=0;n<128;++n){const auto x=.1f*std::sin(juce::MathConstants<float>::twoPi*443.17f*float(b*128+n)/48000.f);audio.setSample(0,n,x);audio.setSample(1,n,x);}
                plugin.processBlock(audio,midi);
                rendered.insert(rendered.end(),audio.getReadPointer(0),audio.getReadPointer(0)+128);
                if(plugin.getAnalyzerTap().takeLatest(frame))++captured;
            }
            const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/240.;
            juce::Logger::writeToLog(juce::String("Analyzer DSP measured us/block: ")+juce::String(us,3));
            expect(mode==RealtimeAnalyzerTap::Off?captured==0:captured>0);
            plugin.setMonitorArmed(false);
            return rendered;
        };
        const auto dry=render(RealtimeAnalyzerTap::Off),withInput=render(RealtimeAnalyzerTap::Input),withOutput=render(RealtimeAnalyzerTap::Output);
        expect(dry.size()==withInput.size()&&dry.size()==withOutput.size());
        float peak=0,difference=0;
        for(size_t i=0;i<dry.size();++i)
        {
            peak=std::max(peak,std::abs(dry[i]));
            difference=std::max({difference,std::abs(dry[i]-withInput[i]),std::abs(dry[i]-withOutput[i])});
        }
        expect(peak>1.e-5f);expect(difference<1.e-6f,"Analyser must not alter signal");
        beginTest("Standalone output analyser excludes audible click and backing on edit, bypass and live paths");
        for(int mode=0;mode<3;++mode){
            juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
            BYOD plugin;juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
            plugin.prepareToPlay(48000,128);
            if(mode==2){
                int n=0;const auto* data=BinaryData::getNamedResource("Default_chowpreset",n);
                expect(data!=nullptr&&n>0);if(!data||n<=0)continue;
                chowdsp::Preset preset(data,size_t(n));expect(preset.isValid());if(!preset.isValid())continue;
                auto state=std::make_unique<juce::XmlElement>(*preset.getState());
                std::array<const juce::XmlElement*,7> states{};states[0]=state.get();
                std::array<ToneLabScenes::GlobalValues,7> globals{};expect(ToneLabScenes::captureGlobals(plugin.getVTS(),globals[0]));
                expect(plugin.beginLivePerformance(states,globals));if(!plugin.isLivePerformance())continue;
            }
            auto& engine=plugin.getPracticeEngine();auto& analyzer=plugin.getAnalyzerTap();
            ToneLabPractice::Clip backing;backing.name="Synthetic-only";backing.rate=48000;backing.backing=true;
            backing.left.assign(48000,.12f);backing.right=backing.left;
            expect(engine.addClip(std::move(backing)));expect(engine.seek(0));
            expect(engine.setSettings({120,4,0,0}));engine.setClick(true);expect(engine.play());
            plugin.setMonitorArmed(true);analyzer.setSource(RealtimeAnalyzerTap::Output);
            juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;float heard=0,capturedPeak=0;int captured=0;
            auto process=[&]{
                if(mode==1)plugin.processBlockBypassed(audio,midi);else plugin.processBlock(audio,midi);
            };
            for(int b=0;b<100;++b){
                audio.clear();process();heard=std::max(heard,audio.getMagnitude(0,128));
                if(analyzer.takeLatest(frame)){
                    ++captured;for(auto x:frame.samples)capturedPeak=std::max(capturedPeak,std::abs(x));
                }
            }
            expect(heard>.04f);expect(captured>0);expect(capturedPeak<1.e-6f,"Practice mix must not enter guitar analyser");
            // The actual guitar still appears in processing analysis (not a global silence hack).
            capturedPeak=0;analyzer.setSource(RealtimeAnalyzerTap::Output);
            for(int b=0;b<64;++b){
                for(int i=0;i<128;++i){const auto x=.08f*float(std::sin(2.*juce::MathConstants<double>::pi*317.*(b*128+i)/48000.));audio.setSample(0,i,x);audio.setSample(1,i,x);}
                process();if(analyzer.takeLatest(frame))for(auto x:frame.samples)capturedPeak=std::max(capturedPeak,std::abs(x));
            }
            expect(capturedPeak>1.e-4f);
            plugin.setMonitorArmed(false);analyzer.setSource(RealtimeAnalyzerTap::Output);capturedPeak=0;captured=0;
            for(int b=0;b<64;++b){
                for(int c=0;c<2;++c)for(int i=0;i<128;++i)audio.setSample(c,i,.12f);
                process();expectEquals(audio.getMagnitude(0,128),0.f);
                if(analyzer.takeLatest(frame)){++captured;for(auto x:frame.samples)capturedPeak=std::max(capturedPeak,std::abs(x));}
            }
            expect(captured>0);expectEquals(capturedPeak,0.f);engine.stop();
        }

    }
};
static AnalyzerTapTest analyzerTapTest;
