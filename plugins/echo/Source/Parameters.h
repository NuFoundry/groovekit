#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Delay.h"

/** Echo: a stereo delay with tape and dub in it, played from an X/Y pad. */
namespace echo
{

namespace id
{
    inline const juce::String mode = "mode", sync = "sync", division = "division", timeMs = "timeMs", ratio = "ratio", feedback = "feedback", crossfeed = "crossfeed";
    inline const juce::String lowCut = "lowCut", highCut = "highCut", saturation = "saturation", wow = "wow", wowRate = "wowRate", diffusion = "diffusion";
    inline const juce::String duck = "duck", width = "width", freeze = "freeze", mix = "mix", padX = "padX", padY = "padY";

    // Added with the full delay. routing, note, freeMs and feedbackLevel replace mode, division,
    // timeMs and feedback, which stay so songs saved with them sound as they did.
    inline const juce::String routing = "routing", note = "note", freeMs = "freeMs", feedbackLevel = "feedbackLevel";
    inline const juce::String link = "link", noteRight = "noteRight", freeMsRight = "freeMsRight", timeChange = "timeChange";
    inline const juce::String character = "character", age = "age", flutter = "flutter", wowSync = "wowSync", wowNote = "wowNote";
    inline const juce::String filter = "filter", resonance = "resonance", bellFreq = "bellFreq", bellGain = "bellGain";
    inline const juce::String drive = "drive", diffusionSize = "diffusionSize", pitch = "pitch", reverse = "reverse";
    inline const juce::String duckThreshold = "duckThreshold", duckRelease = "duckRelease", duckSync = "duckSync", duckNote = "duckNote", gate = "gate";
    inline const juce::String taps = "taps", tapNote = "tapNote", groove = "groove", feel = "feel", taper = "taper", spread = "spread";

    namespace detail
    {
        template <size_t count>
        std::array<juce::String, count> numbered (const char* prefix, const char* suffix)
        {
            std::array<juce::String, count> names;
            for (size_t i = 0; i < count; ++i) names[i] = juce::String (prefix) + juce::String (static_cast<int> (i) + 1) + suffix;
            return names;
        }
    }

    // Built once, so the audio thread never makes a string.
    inline const juce::String& tapLevel (int tap)   { static const auto names = detail::numbered<16> ("tap", "Level"); return names[static_cast<size_t> (tap)]; }
    inline const juce::String& tapPan (int tap)     { static const auto names = detail::numbered<16> ("tap", "Pan"); return names[static_cast<size_t> (tap)]; }
    inline const juce::String& tapTone (int tap)    { static const auto names = detail::numbered<16> ("tap", "Tone"); return names[static_cast<size_t> (tap)]; }

    inline const juce::String& lfoRate (int n)      { static const auto names = detail::numbered<2> ("lfo", "Rate"); return names[static_cast<size_t> (n)]; }
    inline const juce::String& lfoSync (int n)      { static const auto names = detail::numbered<2> ("lfo", "Sync"); return names[static_cast<size_t> (n)]; }
    inline const juce::String& lfoNote (int n)      { static const auto names = detail::numbered<2> ("lfo", "Note"); return names[static_cast<size_t> (n)]; }
    inline const juce::String& lfoShape (int n)     { static const auto names = detail::numbered<2> ("lfo", "Shape"); return names[static_cast<size_t> (n)]; }
    inline const juce::String& lfoTarget (int n)    { static const auto names = detail::numbered<2> ("lfo", "Target"); return names[static_cast<size_t> (n)]; }
    inline const juce::String& lfoDepth (int n)     { static const auto names = detail::numbered<2> ("lfo", "Depth"); return names[static_cast<size_t> (n)]; }
}

inline const juce::StringArray modeNames { "Stereo", "Ping-pong", "Dual" };
inline const juce::StringArray routingNames { "Stereo", "Ping-pong", "Dual", "Mid/side" };

inline const juce::StringArray characterNames { "Digital", "Tape", "Analogue", "Lo-fi" };
inline const juce::StringArray timeChangeNames { "Glide", "Crossfade", "Jump" };
inline const juce::StringArray filterNames { "Gentle", "Resonant" };
inline const juce::StringArray driveNames { "Soft", "Hard", "Tube", "Fold" };
inline const juce::StringArray lfoShapeNames { "Sine", "Triangle", "Saw", "Square", "Random", "Drift" };

/** What an LFO can move: the parameter ids, after "None". Time moves the delay time up and down
    by up to half of itself. */
inline const std::vector<juce::String> lfoTargets { "time", id::feedbackLevel, id::lowCut, id::highCut, id::saturation, id::wow, id::diffusion,
                                                    id::pitch, id::crossfeed, id::width, id::mix };
inline const juce::StringArray lfoTargetNames { "None", "Time", "Feedback", "Low cut", "High cut", "Saturation", "Wow", "Diffusion",
                                                "Pitch", "Crossfeed", "Width", "Mix" };

/** What the pad's axes can be given, in the order the padX and padY choices name them. The
    first twelve are as they always were (feedback and time now the full delay's). */
inline const std::vector<juce::String> padParams { id::feedbackLevel, id::highCut, id::freeMs, id::ratio, id::crossfeed, id::lowCut, id::saturation, id::wow, id::diffusion, id::duck, id::width, id::mix };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace echo
