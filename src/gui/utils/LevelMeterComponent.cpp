#include "LevelMeterComponent.h"
#include "ToneLabHardwareSkin.h"

namespace LevelMeterConstants
{
constexpr auto maxDB = 6.0f;
constexpr auto minDB = -45.0f;
constexpr auto dBRange = maxDB - minDB;
} // namespace LevelMeterConstants

LevelMeterComponent::LevelMeterComponent (const LevelDataType& levelData) : rmsLevels (levelData),
                                                                            dbLevels ({ LevelMeterConstants::minDB, LevelMeterConstants::minDB }),
                                                                            dbLevelsPrev ({ 0.0f, 0.0f })
{
    constexpr int timerHz = 24;

    for (int ch = 0; ch < 2; ++ch)
    {
        levelDetector[ch].prepare ({ (double) timerHz, 128, 2 });
        levelDetector[ch].setParameters (80.0f, 300.0f);
    }

    timerCallback();
    startTimerHz (timerHz);
}

juce::Rectangle<int> LevelMeterComponent::getMeterBounds() const
{
    return juce::Rectangle { 35, getHeight() - 2 }.withCentre (getLocalBounds().getCentre());
}

void LevelMeterComponent::paint (Graphics& g)
{
    auto meterBounds=getMeterBounds();
    ToneLabSkin::well(g,meterBounds.toFloat(),4.f);
    meterBounds.reduce(4,5);
    auto left=meterBounds.removeFromLeft(meterBounds.getWidth()/2).translated(-1,0);
    auto right=meterBounds.translated(1,0);
    for(size_t i=0;i<2;++i)
    {
        const float f=juce::jlimit(0.f,1.f,(dbLevels[i]-LevelMeterConstants::minDB)/LevelMeterConstants::dBRange);
        ToneLabSkin::gauge(g,(i==0?left:right).toFloat(),f,dbLevels[i]>=0.f,false);
    }
}

void LevelMeterComponent::timerCallback()
{
    bool needsRepaint = false;
    for (size_t ch = 0; ch < 2; ++ch)
    {
        dbLevels[ch] = Decibels::gainToDecibels (levelDetector[ch].processSample (rmsLevels[ch]));

        if (std::abs (dbLevels[ch] - dbLevelsPrev[ch]) > 0.5f && dbLevels[ch] > LevelMeterConstants::minDB && dbLevelsPrev[ch] > LevelMeterConstants::minDB)
        {
            dbLevelsPrev[ch] = dbLevels[ch];
            needsRepaint = true;
        }
    }

    if (needsRepaint)
        repaint (getMeterBounds());
}
