#include "processors/drive/waveshaper/Waveshaper.h"

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int bufferSize = 1024;
} // namespace

using namespace SurgeWaveshapers;

class WaveshaperTest : public UnitTest
{
public:
    WaveshaperTest() : UnitTest ("Waveshaper Test")
    {
    }

    void bufferTest (int numChannels, int shapeIndex)
    {
        Waveshaper waveshaper;
        waveshaper.getVTS().getParameter ("shape")->setValueNotifyingHost ((float) shapeIndex / (float) (n_ws_types - 1));
        waveshaper.getVTS().getParameter ("drive")->setValueNotifyingHost (1.0f);
        waveshaper.prepare (sampleRate, bufferSize);

        AudioBuffer<float> buffer (numChannels, bufferSize);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            for (int n = 0; n < bufferSize; ++n)
                buffer.setSample (ch, n, rand.nextFloat() * 2.0f - 1.0f);
        }

        waveshaper.processAudio (buffer);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            for (int n = 0; n < bufferSize; ++n)
            {
                auto x = buffer.getSample (ch, n);
                expect (! std::isnan (x), "NAN found in buffer!");
                expect (! std::isinf (x), "INF found in buffer!");
                expect (std::abs (x) < 100.0f, "Too large value found!");
            }
        }
    }

    void runTest() override
    {
        beginTest ("Deterministic first-sample wavefolder bounds after prepare and shape changes");
        for (auto shape : { wst_singlefold, wst_dualfold, wst_westfold })
        {
            Waveshaper shaper;
            shaper.getVTS().getParameter("drive")->setValueNotifyingHost(1.0f);
            shaper.getVTS().getParameter("shape")->setValueNotifyingHost(float(shape)/float(n_ws_types-1));
            for (float first : { 0.0001f, -0.0001f, 0.001f, -0.001f })
            {
                shaper.prepare(sampleRate,bufferSize);
                AudioBuffer<float> signal(2,8);
                signal.clear();signal.setSample(0,0,first);signal.setSample(1,0,-first);
                shaper.processAudio(signal);
                for(int ch=0;ch<2;++ch)for(int i=0;i<8;++i)
                    expect(std::abs(signal.getSample(ch,i))<1.1f,"Wavefolder transient exceeds its transfer curve");
            }
        }
        rand = getRandom();

        for (int shapeIdx = 0; shapeIdx < ws_type::n_ws_types; ++shapeIdx)
        {
            beginTest (String (wst_names[shapeIdx]));
            bufferTest (1, shapeIdx);
            bufferTest (2, shapeIdx);
        }
    }

private:
    Random rand;
};

static WaveshaperTest waveshaperTest;
