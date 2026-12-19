#pragma once

#include "Oversampler.h"
#include "Presets.h"
#include "SweepModulation.h"

namespace gkp
{

/** What the complex phaser and flanger share around their sound: a stereo input and output and
    a stereo sidechain input (another channel's sound, for the envelope to follow), the song's
    tempo and bar from the play head, the shared modulation (gkp::mod) run every control tick,
    oversampling, and what the editor shows. A subclass reads its own settings once a block and
    processes the sound in short runs between control ticks. */
class SweepProcessor : public PresetProcessor
{
public:
    SweepProcessor (const juce::String& name, juce::AudioProcessorValueTreeState::ParameterLayout layout, const std::vector<Preset>& presets)
        : PresetProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                            .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                            .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true),
                           name, std::move (layout), presets, false)
    {
    }

    /** The main bus stereo or mono in and out alike; the sidechain stereo, mono or off. */
    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        if (! PresetProcessor::isBusesLayoutSupported (layout))
            return false;

        if (layout.inputBuses.size() < 2)
            return true;

        const auto side = layout.getChannelSet (true, 1);
        return side.isDisabled() || side == juce::AudioChannelSet::stereo() || side == juce::AudioChannelSet::mono();
    }

    void prepareToPlay (double rate, int blockSize) override
    {
        sampleRate = rate;
        maxBlock = std::max (1, blockSize);
        key.assign (static_cast<size_t> (maxBlock) * 4, 0.0f);
        factor = 0;
        prepareFor (qualityFactor());
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;

        auto main = getBusBuffer (buffer, true, 0);
        const auto numSamples = buffer.getNumSamples();

        if (main.getNumChannels() == 0 || numSamples == 0)
            return;

        if (const auto wanted = qualityFactor(); wanted != factor)
            prepareFor (wanted);    // the quality changed: rare, and worth a moment's allocation

        // Where the song is: tempo, bar and (while it plays) the beat, every block.
        dsp::SongPosition song;

        if (auto* head = getPlayHead())
        {
            if (auto position = head->getPosition())
            {
                if (auto bpm = position->getBpm())
                    song.bpm = *bpm > 20 ? *bpm : 120.0;

                if (auto signature = position->getTimeSignature(); signature && signature->denominator > 0)
                    song.beatsPerBar = signature->numerator * 4.0 / signature->denominator;

                if (auto ppq = position->getPpqPosition(); ppq && position->getIsPlaying())
                {
                    song.beats = *ppq;
                    song.playing = true;
                }
            }
        }

        const auto mod = mod::readSettings (state);
        modulator.begin (mod, song);
        cycleSeconds = static_cast<float> (modulator.cycleSeconds());
        beginBlock();

        // What the envelope follows: the sidechain when chosen and connected, else the input.
        const juce::AudioBuffer<float>* source = &main;
        juce::AudioBuffer<float> side;

        if (mod.envSidechain && getBusCount (true) > 1)
        {
            if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
            {
                side = getBusBuffer (buffer, true, 1);

                if (side.getNumChannels() > 0)
                    source = &side;
            }
        }

        juce::dsp::AudioBlock<float> block (main);
        int outer = 0;

        for (int start = 0; start < numSamples; start += maxBlock)
        {
            const auto length = std::min (maxBlock, numSamples - start);

            for (int i = 0; i < length; ++i)
            {
                auto k = 0.0f;
                for (int c = 0; c < source->getNumChannels(); ++c)
                    k += source->getSample (c, start + i);
                key[static_cast<size_t> (i)] = k / static_cast<float> (std::max (1, source->getNumChannels()));
            }

            outer = 0;
            oversampler.process (block.getSubBlock (static_cast<size_t> (start), static_cast<size_t> (length)), [&] (juce::dsp::AudioBlock<float> up)
            {
                const auto upSamples = static_cast<int> (up.getNumSamples());
                auto* left = up.getChannelPointer (0);
                auto* right = up.getNumChannels() > 1 ? up.getChannelPointer (1) : nullptr;

                for (int at = 0; at < upSamples; at += interval * factor)
                {
                    const auto run = std::min (interval * factor, upSamples - at);
                    const auto outerRun = std::max (1, run / factor);

                    for (int i = 0; i < outerRun && outer < length; ++i)
                        modulator.key (key[static_cast<size_t> (outer++)]);

                    const auto now = modulator.next (static_cast<double> (run) / (interval * factor));
                    lastPhase = now.phase[0];
                    control (now, run);
                    process (left + at, right != nullptr ? right + at : nullptr, run);
                }
            });
        }

        envelopeLevel = modulator.envelopeLevel();
        lfoPhase = static_cast<float> (lastPhase);
        writeScope (buffer);
    }

    // What the editor shows: the LFO's cycle (seconds at the block's tempo) and phase, the
    // envelope's level and where the sweep is (Hz for the phaser, ms for the flanger).
    std::atomic<float> cycleSeconds { 2 }, lfoPhase { 0 }, envelopeLevel { 0 }, sweepNow { 0 };

protected:
    double sampleRate = 48000;
    int factor = 1;
    double lastPhase = 0;

    /** 1, 2 or 4: the oversampling the quality parameter asks for. */
    virtual int qualityFactor() const = 0;

    /** Gets the sound ready at the rate it runs at (the sample rate times the factor); returns
        how late it makes the sound, in samples at that rate (besides the oversampling's). */
    virtual double prepareSound (double rate) = 0;

    /** Once a block, before any control tick: read the parameters. */
    virtual void beginBlock() = 0;

    /** Every control tick, with the modulation and the samples (at the running rate) until the
        next. */
    virtual void control (const mod::Output&, int samples) = 0;

    /** A run of samples at the running rate; right is null for mono. */
    virtual void process (float* left, float* right, int samples) = 0;

private:
    static constexpr int interval = 16;
    int maxBlock = 512;
    std::vector<float> key;
    mod::Modulator modulator;
    dsp::Oversampler oversampler;

    void prepareFor (int newFactor)
    {
        factor = newFactor;
        oversampler.prepare (factor, maxBlock, 2);
        modulator.prepare (sampleRate, interval);
        const auto late = prepareSound (sampleRate * factor) / factor + oversampler.latencySamples();
        setLatencySamples (juce::roundToInt (late));
    }
};

} // namespace gkp
