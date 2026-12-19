#pragma once

#include "Phaser.h"

/** Swirl Phaser's parameters: its own (below) and the shared modulation's (gkp::mod::id). */
namespace swirl
{

namespace id
{
    inline const juce::String mode = "mode", stages = "stages", notches = "notches", width = "width", spread = "spread";
    inline const juce::String routing = "routing", depthB = "depthB", direction = "direction";
    inline const juce::String frequency = "frequency", depth = "depth";
    inline const juce::String feedback = "feedback", feedbackTone = "feedbackTone", drive = "drive";
    inline const juce::String character = "character", age = "age";
    inline const juce::String lowCut = "lowCut", highCut = "highCut", mix = "mix", output = "output", quality = "quality";
    inline const juce::String padX = "padX", padY = "padY";
}

inline const juce::StringArray modeNames { "Classic", "Notch", "Dual", "Barberpole" };
inline const juce::StringArray routingNames { "Series", "Parallel" };
inline const juce::StringArray directionNames { "Up", "Down" };
inline const juce::StringArray characterNames { "Clean", "Vintage", "Lamp" };
inline const juce::StringArray qualityNames { "Normal", "High" };

/** What the pad's axes can be given, in the order the padX and padY choices name them. */
inline const std::vector<juce::String> padParams { id::frequency, id::feedback, id::depth, id::mix, id::spread, id::feedbackTone, id::drive,
                                                   id::width, id::age, gkp::mod::id::rate, gkp::mod::id::lfoDepth, gkp::mod::id::envAmount,
                                                   gkp::mod::id::stepAmount, gkp::mod::id::stereoPhase, id::depthB };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace swirl
