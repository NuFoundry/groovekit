#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace reel
{

Processor::Processor()
    : SweepProcessor ("Reel Flanger", createLayout(), getPresets())
{
}

Settings Processor::readSettings() const
{
    Settings s;
    s.mode = getIndex (id::mode);
    s.down = getIndex (id::direction) == 1;
    s.character = getIndex (id::character);
    s.delayMs = get (id::delayMs);
    s.delayNote = noteOfChoice (getIndex (id::delayNote));
    s.depth = get (id::depth);
    s.pastZero = get (id::pastZero);
    s.glideMs = get (id::glide);
    s.feedback = get (id::feedback);
    s.feedbackLowCut = get (id::feedbackLowCut);
    s.feedbackHighCut = get (id::feedbackHighCut);
    s.drive = get (id::drive);
    s.bounce = get (id::bounce);
    s.age = get (id::age);
    s.lowCut = get (id::lowCut);
    s.highCut = get (id::highCut);
    s.mix = get (id::mix);
    s.outputDb = get (id::output);
    return s;
}

double Processor::prepareSound (double rate)
{
    flanger.prepare (rate);
    // The dry is held back by the headroom in every mode, so the latency never changes with it.
    return flanger.channel (0).headroomSamples();
}

void Processor::beginBlock()
{
    settings = readSettings();
    midSide = getIndex (gkp::mod::id::stereoMode) == gkp::mod::midSide;
}

void Processor::control (const gkp::mod::Output& m, int samples)
{
    // The LFO from 0 to 1: the bottom of its cycle at the shortest delay.
    const std::array<float, 2> units { gkp::mod::unipolarOf (m.lfo[0]), gkp::mod::unipolarOf (m.lfo[1]) };
    flanger.control (settings, units, m.envelope + m.steps, m.phase, midSide, samples);
    sweepNow = flanger.channel (0).delayNowMs();
}

void Processor::process (float* left, float* right, int samples)
{
    for (int i = 0; i < samples; ++i)
    {
        float l = left[i], r = right != nullptr ? right[i] : left[i];
        flanger.process (l, r);
        left[i] = gkp::mod::ceiling (l);

        if (right != nullptr)
            right[i] = gkp::mod::ceiling (r);
    }
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor (*this);
}

} // namespace reel

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new reel::Processor();
}
