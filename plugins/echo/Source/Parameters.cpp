#include "Parameters.h"
#include "Dsp.h"

namespace echo
{

namespace
{
    using Attributes = juce::AudioParameterFloatAttributes;
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    juce::String percent (float v, int)     { return juce::String (juce::roundToInt (v * 100)) + "%"; }
    juce::String signedPercent (float v, int) { return (v > 0.004f ? "+" : "") + juce::String (juce::roundToInt (v * 100)) + "%"; }
    juce::String hertz (float v, int)       { return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
    juce::String rate (float v, int)        { return juce::String (v, 2) + " Hz"; }
    juce::String millis (float v, int)      { return v >= 1000 ? juce::String (v / 1000, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms"; }
    juce::String ratioText (float v, int)   { return juce::String (juce::roundToInt (v * 100)) + "%"; }
    juce::String decibels (float v, int)    { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String threshold (float v, int)   { return v <= -59.9f ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " dB"; }
    juce::String gateText (float v, int)    { return v <= -79.9f ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " dB"; }
    juce::String semitones (float v, int)   { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " st"; }
    juce::String count (float v, int)       { const auto n = juce::roundToInt (v); return n < 2 ? juce::String ("off") : juce::String (n); }
    juce::String pan (float v, int)         { const auto p = juce::roundToInt (v * 100); return p == 0 ? juce::String ("C") : juce::String (std::abs (p)) + (p < 0 ? " L" : " R"); }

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

    void addChoice (Layout& layout, const juce::String& id, const juce::String& name, const juce::StringArray& choices, int value)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, choices, value));
    }

    void addBool (Layout& layout, const juce::String& id, const juce::String& name, bool value)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, value));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout layout;
    const auto notes = gkp::dsp::noteNames (gkp::dsp::timeNoteCount);

    // As they always were, names and ranges too, so songs that set them by name still do: mode,
    // division, timeMs and feedback have been replaced (below) and pass their values on.
    addChoice (layout, id::mode, "Mode", modeNames, stereo);
    addBool (layout, id::sync, "Sync", true);
    addChoice (layout, id::division, "Division", gkp::dsp::divisionNames(), 6);
    addFloat (layout, id::timeMs, "Time", skewed (1, 2000, 300), 375, millis);
    addFloat (layout, id::ratio, "Right ratio", skewed (0.25f, 2, 1), 1, ratioText);
    addFloat (layout, id::feedback, "Feedback", { 0, 1 }, 0.45f, percent);
    addFloat (layout, id::crossfeed, "Crossfeed", { 0, 1 }, 0, percent);
    addFloat (layout, id::lowCut, "Low cut", skewed (20, 2000, 200), 120, hertz);
    addFloat (layout, id::highCut, "High cut", skewed (500, 20000, 5000), 6000, hertz);
    addFloat (layout, id::saturation, "Saturation", { 0, 1 }, 0.2f, percent);
    addFloat (layout, id::wow, "Wow", { 0, 1 }, 0.15f, percent);
    addFloat (layout, id::wowRate, "Wow rate", skewed (0.1f, 5, 0.8f), 0.5f, rate);
    addFloat (layout, id::diffusion, "Diffusion", { 0, 1 }, 0, percent);
    addFloat (layout, id::duck, "Duck", { 0, 1 }, 0, percent);
    addFloat (layout, id::width, "Width", { 0, 1 }, 1, percent);
    addBool (layout, id::freeze, "Freeze", false);
    addFloat (layout, id::mix, "Mix", { 0, 1 }, 0.3f, percent);

    juce::StringArray padNames;
    for (auto& p : padParams) padNames.add (p);
    addChoice (layout, id::padX, "Pad X", padNames, 0);
    addChoice (layout, id::padY, "Pad Y", padNames, 1);

    // The full delay.
    addChoice (layout, id::routing, "Routing", routingNames, stereo);
    addChoice (layout, id::note, "Note", notes, notes.indexOf ("1/8."));
    addFloat (layout, id::freeMs, "Delay time", skewed (1, 10000, 400), 375, millis);
    addFloat (layout, id::feedbackLevel, "Feedback level", { 0, 1.2f }, 0.45f, percent);
    addBool (layout, id::link, "Link", true);
    addChoice (layout, id::noteRight, "Right note", notes, notes.indexOf ("1/8."));
    addFloat (layout, id::freeMsRight, "Right time", skewed (1, 10000, 400), 375, millis);
    addChoice (layout, id::timeChange, "Time change", timeChangeNames, 0);

    addChoice (layout, id::character, "Character", characterNames, 0);
    addFloat (layout, id::age, "Age", { 0, 1 }, 0.3f, percent);
    addFloat (layout, id::flutter, "Flutter", { 0, 1 }, 0, percent);
    addBool (layout, id::wowSync, "Wow sync", false);
    addChoice (layout, id::wowNote, "Wow note", notes, notes.indexOf ("1/1"));

    addChoice (layout, id::filter, "Filter", filterNames, 0);
    addFloat (layout, id::resonance, "Resonance", { 0, 1 }, 0.3f, percent);
    addFloat (layout, id::bellFreq, "Bell freq", skewed (100, 10000, 1000), 1000, hertz);
    addFloat (layout, id::bellGain, "Bell gain", { -18, 18 }, 0, decibels);
    addChoice (layout, id::drive, "Drive", driveNames, 0);
    addFloat (layout, id::diffusionSize, "Diffusion size", { 0, 1 }, 0.5f, percent);
    addFloat (layout, id::pitch, "Pitch", { -12, 12 }, 0, semitones);
    addBool (layout, id::reverse, "Reverse", false);

    addFloat (layout, id::duckThreshold, "Duck threshold", { -60, -6 }, -60, threshold);
    addFloat (layout, id::duckRelease, "Duck release", skewed (10, 2000, 200), 200, millis);
    addBool (layout, id::duckSync, "Duck sync", false);
    addChoice (layout, id::duckNote, "Duck note", notes, notes.indexOf ("1/8"));
    addFloat (layout, id::gate, "Input gate", { -80, 0 }, -80, gateText);

    addFloat (layout, id::taps, "Taps", juce::NormalisableRange<float> (0, maxTaps, 1), 0, count);
    addChoice (layout, id::tapNote, "Tap note", notes, notes.indexOf ("1/16"));
    addFloat (layout, id::groove, "Groove", { -1, 1 }, 0, signedPercent);
    addFloat (layout, id::feel, "Feel", { -1, 1 }, 0, signedPercent);
    addFloat (layout, id::taper, "Taper", { 0, 1 }, 0.5f, percent);
    addFloat (layout, id::spread, "Spread", { 0, 1 }, 0.5f, percent);

    for (int t = 0; t < maxTaps; ++t)
    {
        const auto n = juce::String (t + 1);
        addFloat (layout, id::tapLevel (t), "Tap " + n + " level", { 0, 1 }, 1, percent);
        addFloat (layout, id::tapPan (t), "Tap " + n + " pan", { -1, 1 }, 0, pan);
        addFloat (layout, id::tapTone (t), "Tap " + n + " tone", skewed (200, 20000, 3000), 20000, hertz);
    }

    for (int n = 0; n < 2; ++n)
    {
        const auto name = "LFO " + juce::String (n + 1) + " ";
        addFloat (layout, id::lfoRate (n), name + "rate", skewed (0.01f, 20, 1), 0.5f, rate);
        addBool (layout, id::lfoSync (n), name + "sync", false);
        addChoice (layout, id::lfoNote (n), name + "note", notes, notes.indexOf ("1/1"));
        addChoice (layout, id::lfoShape (n), name + "shape", lfoShapeNames, 0);
        addChoice (layout, id::lfoTarget (n), name + "target", lfoTargetNames, 0);
        addFloat (layout, id::lfoDepth (n), name + "depth", { -1, 1 }, 0, signedPercent);
    }

    return layout;
}

} // namespace echo
