#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace chamber
{

Processor::Processor()
    : PresetProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                       "Chamber", createLayout(), getPresets(), false)
{
}

void Processor::prepareToPlay (double sampleRate, int)
{
    reverb.prepare (sampleRate);
}

Settings Processor::settingsFor (double bpm, double beatsPerBar)
{
    const auto note = [&] (const juce::String& param) { return static_cast<float> (gkp::dsp::noteSeconds (getIndex (param), bpm, beatsPerBar)); };

    Settings s;
    s.size = get (id::size);
    s.decay = getBool (id::decaySync) ? note (id::decayNote) : get (id::decay);
    s.predelayMs = getBool (id::predelaySync) ? note (id::predelayNote) * 1000 : get (id::predelay);
    s.damping = get (id::damping);
    s.lowCut = get (id::lowCut);
    s.highCut = get (id::highCut);
    s.diffusion = get (id::diffusion);
    s.modRate = getBool (id::modSync) ? 1.0f / note (id::modNote) : get (id::modRate);
    s.modDepth = get (id::modDepth);
    s.early = get (id::early);
    s.width = get (id::width);
    s.duck = get (id::duck);
    s.freeze = getBool (id::freeze);
    s.mix = get (id::mix);

    s.algorithm = getIndex (id::algorithm);
    s.density = get (id::density);
    s.earlySize = get (id::earlySize);
    s.earlyShape = get (id::earlyShape);
    s.late = get (id::late);
    s.lowMult = get (id::lowMult);
    s.lowCross = get (id::lowCross);
    s.highMult = get (id::highMult);
    s.highCross = get (id::highCross);
    s.bell1Freq = get (id::bell1Freq);
    s.bell1Gain = get (id::bell1Gain);
    s.bell2Freq = get (id::bell2Freq);
    s.bell2Gain = get (id::bell2Gain);
    s.duckRelease = getBool (id::duckSync) ? note (id::duckNote) : get (id::duckRelease) * 0.001f;
    s.gate = getBool (id::gate);
    s.gateThreshold = juce::Decibels::decibelsToGain (get (id::gateThreshold));
    s.lengthSeconds = getBool (id::lengthSync) ? note (id::lengthNote) : get (id::length) * 0.001f;
    s.reverse = getBool (id::reverse);
    s.monoBass = get (id::monoBass);
    s.shimmer = get (id::shimmer);
    s.shimmerInterval = getIndex (id::shimmerInterval);
    return s;
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (buffer.getNumChannels() == 0)
        return;

    // The tempo and bar where this block plays, every block, so synced times follow the song.
    double tempo = 120, beatsPerBar = 4;

    if (auto* head = getPlayHead())
    {
        if (auto position = head->getPosition())
        {
            if (auto bpm = position->getBpm())
                tempo = *bpm > 20 ? *bpm : 120.0;

            if (auto signature = position->getTimeSignature(); signature && signature->denominator > 0)
                beatsPerBar = signature->numerator * 4.0 / signature->denominator;
        }
    }

    const auto s = settingsFor (tempo, beatsPerBar);
    reverb.setSettings (s);
    predelaySeconds = s.predelayMs * 0.001f;
    decaySeconds = s.decay;
    beatSeconds = static_cast<float> (60.0 / tempo);

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (buffer.getNumChannels() > 1 ? 1 : 0);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        float l = left[i], r = right[i];
        reverb.process (l, r);
        left[i] = l;
        right[i] = r;
    }

    inputLevel = reverb.inputLevel();
    writeScope (buffer);
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor (*this);
}

} // namespace chamber

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new chamber::Processor();
}
