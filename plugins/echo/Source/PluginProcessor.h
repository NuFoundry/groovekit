#pragma once

#include "Parameters.h"
#include "Delay.h"
#include "Presets.h"

namespace echo
{

const std::vector<gkp::Preset>& getPresets();

class Processor : public gkp::PresetProcessor
{
public:
    Processor();

    void prepareToPlay (double sampleRate, int blockSize) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override        { return 20.0; }

    std::atomic<float> inputLevel { 0 };
    std::atomic<float> timeSeconds { 0.375f }, tapSeconds { 0.125f };

private:
    /** An LFO's controls, read once a block. */
    struct LfoControls
    {
        int target = 0, shape = 0;
        float depth = 0, period = 1;
        bool synced = false;
    };

    Delay delay;
    double sampleRate = 48000;
    gkp::dsp::Lfo lfos[2];
    std::array<juce::RangedAudioParameter*, 11> targetParameters {};

    /** The settings at the tempo and bar where a block plays, before the LFOs move them. */
    Settings settingsFor (double bpm, double beatsPerBar, std::array<LfoControls, 2>&);

    /** The LFOs moved on by `samples` (locked to the beat while the song plays), and what they
        move moved. */
    void modulate (Settings&, const std::array<LfoControls, 2>&, double bpm, std::optional<double> beat, int samples);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

} // namespace echo
