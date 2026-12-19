#pragma once

#include <juce_dsp/juce_dsp.h>

#include <memory>

namespace gkp::dsp
{

/** Runs a stereo block at 2x or 4x the sample rate (or as it is, at 1x), for drive and fast
    modulation that would otherwise alias, and says how late that makes the sound so the host can
    compensate. The engine's built-in effects and the plugins use the same one. */
class Oversampler
{
public:
    /** factor 1, 2 or 4; maxBlock the longest block process() is given. */
    void prepare (int newFactor, int maxBlockSamples, int channels = 2)
    {
        factor = newFactor >= 4 ? 4 : newFactor >= 2 ? 2 : 1;
        maxBlock = std::max (1, maxBlockSamples);
        oversampling.reset();

        if (factor > 1)
        {
            oversampling = std::make_unique<juce::dsp::Oversampling<float>> (static_cast<size_t> (channels), factor == 4 ? 2u : 1u,
                                                                              juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
            oversampling->initProcessing (static_cast<size_t> (maxBlock));
        }
    }

    int getFactor() const               { return factor; }

    /** How late the sound comes out, in samples at the outer rate. */
    float latencySamples() const        { return oversampling != nullptr ? oversampling->getLatencyInSamples() : 0.0f; }

    void reset()                        { if (oversampling != nullptr) oversampling->reset(); }

    /** Calls process (AudioBlock&) on the block at the higher rate, in parts if it is longer than
        prepared for. */
    template <typename Process>
    void process (juce::dsp::AudioBlock<float> block, Process&& processUp)
    {
        for (size_t start = 0; start < block.getNumSamples(); start += static_cast<size_t> (maxBlock))
        {
            auto part = block.getSubBlock (start, std::min (static_cast<size_t> (maxBlock), block.getNumSamples() - start));

            if (oversampling == nullptr)
            {
                processUp (part);
                continue;
            }

            auto up = oversampling->processSamplesUp (part);
            processUp (up);
            oversampling->processSamplesDown (part);
        }
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int factor = 1, maxBlock = 512;
};

} // namespace gkp::dsp
