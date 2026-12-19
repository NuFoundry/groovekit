#include "Parameters.h"
#include "Dsp.h"

namespace chamber
{

namespace
{
    using Attributes = juce::AudioParameterFloatAttributes;
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    juce::String percent (float v, int)     { return juce::String (juce::roundToInt (v * 100)) + "%"; }
    juce::String hertz (float v, int)       { return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
    juce::String rate (float v, int)        { return juce::String (v, 2) + " Hz"; }
    juce::String seconds (float v, int)     { return v >= 1 ? juce::String (v, v >= 10 ? 1 : 2) + " s" : juce::String (juce::roundToInt (v * 1000)) + " ms"; }
    juce::String millis (float v, int)      { return juce::String (juce::roundToInt (v)) + " ms"; }
    juce::String times (float v, int)       { return juce::String (v, 2) + "x"; }
    juce::String decibels (float v, int)    { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String monoText (float v, int)    { return v < 20 ? juce::String ("off") : hertz (v, 0); }

    void addChoice (Layout& layout, const juce::String& id, const juce::String& name, const juce::StringArray& choices, int value)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, choices, value));
    }

    void addBool (Layout& layout, const juce::String& id, const juce::String& name, bool value)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, value));
    }

    juce::NormalisableRange<float> skewed (float min, float max, float centre)
    {
        juce::NormalisableRange<float> r (min, max);
        r.setSkewForCentre (centre);
        return r;
    }

    void addFloat (Layout& layout, const juce::String& id, const juce::String& name, juce::NormalisableRange<float> range, float value, juce::String (*text) (float, int))
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, value, Attributes().withStringFromValueFunction (text)));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout layout;
    addFloat (layout, id::size, "Size", { 0, 1 }, 0.5f, percent);
    addFloat (layout, id::decay, "Decay", skewed (0.1f, 30, 2.5f), 2.5f, seconds);
    addFloat (layout, id::predelay, "Pre-delay", { 0, 250 }, 10, millis);
    addFloat (layout, id::damping, "Damping", skewed (1000, 20000, 6000), 7000, hertz);
    addFloat (layout, id::lowCut, "Low cut", skewed (20, 1000, 120), 80, hertz);
    addFloat (layout, id::highCut, "High cut", skewed (1000, 20000, 8000), 16000, hertz);
    addFloat (layout, id::diffusion, "Diffusion", { 0, 1 }, 0.7f, percent);
    addFloat (layout, id::modRate, "Mod rate", skewed (0.1f, 5, 0.8f), 0.5f, rate);
    addFloat (layout, id::modDepth, "Mod depth", { 0, 1 }, 0.3f, percent);
    addFloat (layout, id::early, "Early reflections", { 0, 1 }, 0.4f, percent);
    addFloat (layout, id::width, "Width", { 0, 1 }, 1, percent);
    addFloat (layout, id::duck, "Duck", { 0, 1 }, 0, percent);
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id::freeze, 1 }, "Freeze", false));
    addFloat (layout, id::mix, "Mix", { 0, 1 }, 0.35f, percent);

    juce::StringArray padNames;
    for (auto& p : padParams) padNames.add (p);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id::padX, 1 }, "Pad X", padNames, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id::padY, 1 }, "Pad Y", padNames, 1));

    // The full reverb; every default leaves the sound as it was before these came.
    const auto notes = gkp::dsp::noteNames (gkp::dsp::timeNoteCount);
    addChoice (layout, id::algorithm, "Algorithm", algorithmNames, 0);
    addBool (layout, id::predelaySync, "Pre-delay sync", false);
    addChoice (layout, id::predelayNote, "Pre-delay note", notes, notes.indexOf ("1/32"));
    addBool (layout, id::decaySync, "Decay sync", false);
    addChoice (layout, id::decayNote, "Decay note", notes, notes.indexOf ("1/2"));
    addFloat (layout, id::density, "Density", { 0, 1 }, 0, percent);
    addFloat (layout, id::earlySize, "Early size", { 0, 1 }, 0.5f, percent);
    addFloat (layout, id::earlyShape, "Early shape", { 0, 1 }, 0.5f, percent);
    addFloat (layout, id::late, "Late level", { 0, 1 }, 1, percent);
    addFloat (layout, id::lowMult, "Low decay", skewed (0.25f, 4, 1), 1, times);
    addFloat (layout, id::lowCross, "Low crossover", skewed (50, 1000, 250), 250, hertz);
    addFloat (layout, id::highMult, "High decay", skewed (0.1f, 2, 1), 1, times);
    addFloat (layout, id::highCross, "High crossover", skewed (1000, 16000, 4000), 4000, hertz);
    addFloat (layout, id::bell1Freq, "Bell 1 freq", skewed (60, 12000, 600), 400, hertz);
    addFloat (layout, id::bell1Gain, "Bell 1 gain", { -18, 18 }, 0, decibels);
    addFloat (layout, id::bell2Freq, "Bell 2 freq", skewed (60, 12000, 600), 3000, hertz);
    addFloat (layout, id::bell2Gain, "Bell 2 gain", { -18, 18 }, 0, decibels);
    addBool (layout, id::modSync, "Mod sync", false);
    addChoice (layout, id::modNote, "Mod note", notes, notes.indexOf ("1/1"));
    addFloat (layout, id::duckRelease, "Duck release", skewed (10, 2000, 250), 250, millis);
    addBool (layout, id::duckSync, "Duck sync", false);
    addChoice (layout, id::duckNote, "Duck note", notes, notes.indexOf ("1/8"));
    addBool (layout, id::gate, "Gate", false);
    addFloat (layout, id::gateThreshold, "Gate threshold", { -60, 0 }, -30, decibels);
    addFloat (layout, id::length, "Gate length", skewed (20, 4000, 400), 400, millis);
    addBool (layout, id::lengthSync, "Length sync", false);
    addChoice (layout, id::lengthNote, "Length note", notes, notes.indexOf ("1/4"));
    addBool (layout, id::reverse, "Reverse", false);
    addFloat (layout, id::monoBass, "Mono bass", { 0, 500 }, 0, monoText);
    addFloat (layout, id::shimmer, "Shimmer", { 0, 1 }, 0.5f, percent);
    addChoice (layout, id::shimmerInterval, "Shimmer interval", intervalNames, 0);
    return layout;
}

} // namespace chamber
