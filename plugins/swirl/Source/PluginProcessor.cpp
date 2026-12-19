#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace swirl
{

Processor::Processor()
    : SweepProcessor ("Swirl Phaser", createLayout(), getPresets())
{
}

Settings Processor::readSettings() const
{
    Settings s;
    s.mode = getIndex (id::mode);
    s.stages = getIndex (id::stages);
    s.notches = getIndex (id::notches);
    s.width = get (id::width);
    s.spread = get (id::spread);
    s.parallel = getIndex (id::routing) == 1;
    s.depthB = get (id::depthB);
    s.down = getIndex (id::direction) == 1;
    s.frequency = get (id::frequency);
    s.depth = get (id::depth);
    s.feedback = get (id::feedback);
    s.feedbackTone = get (id::feedbackTone);
    s.drive = get (id::drive);
    s.character = getIndex (id::character);
    s.age = get (id::age);
    s.lowCut = get (id::lowCut);
    s.highCut = get (id::highCut);
    s.mix = get (id::mix);
    s.outputDb = get (id::output);
    return s;
}

double Processor::prepareSound (double rate)
{
    phaser.prepare (rate);
    return 0;
}

void Processor::beginBlock()
{
    settings = readSettings();
    midSide = getIndex (gkp::mod::id::stereoMode) == gkp::mod::midSide;
}

void Processor::control (const gkp::mod::Output& m, int samples)
{
    // The LFO sweeps half the depth either side of the frequency.
    const std::array<float, 2> lfo { m.lfo[0] * 0.5f * settings.depth, m.lfo[1] * 0.5f * settings.depth };
    phaser.control (settings, lfo, m.envelope + m.steps, m.phase, midSide, samples);
    sweepNow = phaser.channel (0).sweepHz();
}

void Processor::process (float* left, float* right, int samples)
{
    for (int i = 0; i < samples; ++i)
    {
        float l = left[i], r = right != nullptr ? right[i] : left[i];
        phaser.process (l, r);
        left[i] = gkp::mod::ceiling (l);

        if (right != nullptr)
            right[i] = gkp::mod::ceiling (r);
    }
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor (*this);
}

} // namespace swirl

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new swirl::Processor();
}
