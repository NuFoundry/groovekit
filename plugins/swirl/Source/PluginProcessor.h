#pragma once

#include "Parameters.h"
#include "SweepProcessor.h"

namespace swirl
{

const std::vector<gkp::Preset>& getPresets();

class Processor : public gkp::SweepProcessor
{
public:
    Processor();

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override    { return 1.0; }

    /** The settings as the parameters have them now. */
    Settings readSettings() const;

protected:
    int qualityFactor() const override              { return getIndex (id::quality) == 1 ? 2 : 1; }
    double prepareSound (double rate) override;
    void beginBlock() override;
    void control (const gkp::mod::Output&, int samples) override;
    void process (float* left, float* right, int samples) override;

private:
    Phaser phaser;
    Settings settings;
    bool midSide = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

} // namespace swirl
