#pragma once

#include "Parameters.h"
#include "SweepProcessor.h"

namespace reel
{

const std::vector<gkp::Preset>& getPresets();

class Processor : public gkp::SweepProcessor
{
public:
    Processor();

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override    { return 2.0; }

    Settings readSettings() const;

protected:
    int qualityFactor() const override              { const auto q = getIndex (id::quality); return q == 2 ? 4 : q == 1 ? 2 : 1; }
    double prepareSound (double rate) override;
    void beginBlock() override;
    void control (const gkp::mod::Output&, int samples) override;
    void process (float* left, float* right, int samples) override;

private:
    Flanger flanger;
    Settings settings;
    bool midSide = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

} // namespace reel
