#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** Chamber: an algorithmic reverb from small rooms to endless washes, played from an X/Y pad. */
namespace chamber
{

namespace id
{
    inline const juce::String size = "size", decay = "decay", predelay = "predelay", damping = "damping", lowCut = "lowCut", highCut = "highCut";
    inline const juce::String diffusion = "diffusion", modRate = "modRate", modDepth = "modDepth", early = "early", width = "width", duck = "duck";
    inline const juce::String freeze = "freeze", mix = "mix", padX = "padX", padY = "padY";

    // Added with the full reverb.
    inline const juce::String algorithm = "algorithm", predelaySync = "predelaySync", predelayNote = "predelayNote";
    inline const juce::String decaySync = "decaySync", decayNote = "decayNote", density = "density";
    inline const juce::String earlySize = "earlySize", earlyShape = "earlyShape", late = "late";
    inline const juce::String lowMult = "lowMult", lowCross = "lowCross", highMult = "highMult", highCross = "highCross";
    inline const juce::String bell1Freq = "bell1Freq", bell1Gain = "bell1Gain", bell2Freq = "bell2Freq", bell2Gain = "bell2Gain";
    inline const juce::String modSync = "modSync", modNote = "modNote", duckRelease = "duckRelease", duckSync = "duckSync", duckNote = "duckNote";
    inline const juce::String gate = "gate", gateThreshold = "gateThreshold", length = "length", lengthSync = "lengthSync", lengthNote = "lengthNote";
    inline const juce::String reverse = "reverse", monoBass = "monoBass", shimmer = "shimmer", shimmerInterval = "shimmerInterval";
}

inline const juce::StringArray algorithmNames { "Chamber", "Room", "Hall", "Plate", "Vintage", "Shimmer", "Huge" };
inline const juce::StringArray intervalNames { "Octave up", "Fifth up", "Octave and fifth", "Octave down" };

/** What the pad's axes can be given, in the order the padX and padY choices name them. */
inline const std::vector<juce::String> padParams { id::size, id::decay, id::predelay, id::damping, id::lowCut, id::highCut, id::diffusion, id::modDepth, id::early, id::width, id::duck, id::mix };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace chamber
