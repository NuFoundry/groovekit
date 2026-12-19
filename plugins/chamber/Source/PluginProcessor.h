#pragma once

#include "Parameters.h"
#include "Reverb.h"
#include "Presets.h"

namespace chamber
{

const std::vector<gkp::Preset>& getPresets();

class Processor : public gkp::PresetProcessor
{
public:
    Processor();

    void prepareToPlay (double sampleRate, int blockSize) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override        { return 30.0; }

    std::atomic<float> inputLevel { 0 };
    std::atomic<float> predelaySeconds { 0.01f }, decaySeconds { 2.5f }, beatSeconds { 0.5f };

private:
    Reverb reverb;

    /** The settings at a tempo and bar length: synced times worked out there. */
    Settings settingsFor (double bpm, double beatsPerBar);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

} // namespace chamber
