#pragma once

#include "Flanger.h"

/** Reel Flanger's parameters: its own (below) and the shared modulation's (gkp::mod::id). */
namespace reel
{

namespace id
{
    inline const juce::String mode = "mode", direction = "direction", character = "character";
    inline const juce::String delayMs = "delayMs", delayNote = "delayNote", depth = "depth", pastZero = "pastZero", glide = "glide";
    inline const juce::String feedback = "feedback", feedbackLowCut = "feedbackLowCut", feedbackHighCut = "feedbackHighCut", drive = "drive";
    inline const juce::String bounce = "bounce", age = "age";
    inline const juce::String lowCut = "lowCut", highCut = "highCut", mix = "mix", output = "output", quality = "quality";
    inline const juce::String padX = "padX", padY = "padY";
}

inline const juce::StringArray modeNames { "Classic", "Through zero", "Barberpole" };
inline const juce::StringArray directionNames { "Up", "Down" };
inline const juce::StringArray characterNames { "Clean", "Tape", "BBD" };
inline const juce::StringArray qualityNames { "Off", "2x", "4x" };

/** "Off", then C0 (MIDI 12) to C8 (MIDI 108): the notes the comb can be tuned to. */
juce::StringArray noteChoices();

/** The MIDI note of a delayNote choice, or 0 for off. */
inline int noteOfChoice (int choice)   { return choice <= 0 ? 0 : 11 + choice; }

inline const std::vector<juce::String> padParams { id::delayMs, id::feedback, id::depth, id::mix, id::pastZero, id::drive, id::bounce, id::age,
                                                   id::feedbackHighCut, gkp::mod::id::rate, gkp::mod::id::lfoDepth, gkp::mod::id::envAmount,
                                                   gkp::mod::id::stepAmount, gkp::mod::id::stereoPhase };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace reel
