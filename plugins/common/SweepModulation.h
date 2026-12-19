#pragma once

#include "Dsp.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <optional>

/** What moves the complex phaser's and flanger's sweeps, shared by both: an LFO (every shape,
    free or synced to a note value up to 32 bars, locked to the bars with a phase offset, or
    restarted by a hit), an envelope follower on the input or a sidechain (amount up or down,
    attack, release free or synced, a trigger threshold), up to 16 steps with glide and swing, and
    the stereo modes. Its parameters (ids below) are the same in both plugins, so the agent and
    the presets treat them alike. */
namespace gkp::mod
{

namespace id
{
    inline const juce::String lfoShape = "lfoShape", sync = "sync", division = "division", rate = "rate", lfoDepth = "lfoDepth";
    inline const juce::String phase = "phase", retrigger = "retrigger", smooth = "smooth", freeze = "freeze";
    inline const juce::String envAmount = "envAmount", envAttack = "envAttack", envRelease = "envRelease", envSync = "envSync";
    inline const juce::String envNote = "envNote", envSource = "envSource", envThreshold = "envThreshold";
    inline const juce::String stepsOn = "stepsOn", stepCount = "stepCount", stepDivision = "stepDivision", stepAmount = "stepAmount";
    inline const juce::String stepGlide = "stepGlide", stepSwing = "stepSwing", stereoMode = "stereoMode", stereoPhase = "stereoPhase";

    /** step1 ... step16, built once so the audio thread never makes a string. */
    inline const juce::String& step (int index)
    {
        static const auto names = []
        {
            std::array<juce::String, 16> n;
            for (int i = 0; i < 16; ++i) n[static_cast<size_t> (i)] = "step" + juce::String (i + 1);
            return n;
        }();
        return names[static_cast<size_t> (juce::jlimit (0, 15, index))];
    }
}

/** The LFO's shapes as the plugins name them, in lfoShape()'s order. Triangle is the classic
    phaser's "triangle in octaves": the sweeps move in octaves. */
inline const juce::StringArray shapeNames { "Sine", "Triangle", "Saw up", "Square", "Sample and hold", "Smooth random",
                                            "Saw down", "Exponential up", "Exponential down", "Lamp" };
inline const juce::StringArray retriggerNames { "Song", "Free", "Envelope trigger" };
inline const juce::StringArray sourceNames { "Input", "Sidechain" };
inline const juce::StringArray stereoNames { "Linked", "Offset", "Inverse", "Mid/side" };

enum Retrigger { song, free, envelopeTrigger };
enum StereoMode { linked, offset, inverse, midSide };

/** Where each plugin starts: the LFO's shape and note. */
struct Defaults
{
    int shape = 1;
    const char* division = "1/1";
    float rate = 0.5f;
};

namespace text
{
    inline juce::String percent (float v, int)        { return juce::String (juce::roundToInt (v * 100)) + "%"; }
    inline juce::String signedPercent (float v, int)  { return (v > 0.004f ? "+" : "") + juce::String (juce::roundToInt (v * 100)) + "%"; }
    inline juce::String hertz (float v, int)          { return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : juce::String (v, v < 100 ? 1 : 0) + " Hz"; }
    inline juce::String rate (float v, int)           { return juce::String (v, v < 1 ? 3 : 2) + " Hz"; }
    inline juce::String millis (float v, int)         { return v >= 1000 ? juce::String (v / 1000, 2) + " s" : juce::String (v, v < 10 ? 2 : 0) + " ms"; }
    inline juce::String decibels (float v, int)       { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }
    inline juce::String degrees (float v, int)        { return juce::String (juce::roundToInt (v)) + " deg"; }
    inline juce::String octaves (float v, int)        { return (v > 0.004f ? "+" : "") + juce::String (v, 2) + " oct"; }
    inline juce::String unsignedOctaves (float v, int) { return juce::String (v, 2) + " oct"; }
    inline juce::String step (float v, int)           { return (v > 0.004f ? "+" : "") + juce::String (v, 2); }
    inline juce::String count (float v, int)          { return juce::String (juce::roundToInt (v)); }
}

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

inline juce::NormalisableRange<float> skewed (float min, float max, float centre)
{
    juce::NormalisableRange<float> r (min, max);
    r.setSkewForCentre (centre);
    return r;
}

inline void addFloat (Layout& layout, const juce::String& pid, const juce::String& name, juce::NormalisableRange<float> range, float value,
                      juce::String (*toText) (float, int))
{
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid, 1 }, name, range, value,
                                                             juce::AudioParameterFloatAttributes().withStringFromValueFunction (toText)));
}

inline void addChoice (Layout& layout, const juce::String& pid, const juce::String& name, const juce::StringArray& choices, int value)
{
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid, 1 }, name, choices, juce::jmax (0, value)));
}

inline void addBool (Layout& layout, const juce::String& pid, const juce::String& name, bool value)
{
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { pid, 1 }, name, value));
}

/** The shared parameters, added to a plugin's layout. Note choices take the whole list, 1/64T to
    32 bars. */
inline void addParameters (Layout& layout, const Defaults& d)
{
    const auto notes = dsp::noteNames();

    addChoice (layout, id::lfoShape, "LFO shape", shapeNames, d.shape);
    addBool (layout, id::sync, "Sync", true);
    addChoice (layout, id::division, "Division", notes, notes.indexOf (d.division));
    addFloat (layout, id::rate, "Rate", skewed (0.01f, 20, 1), d.rate, text::rate);
    addFloat (layout, id::lfoDepth, "LFO depth", { 0, 1 }, 1, text::percent);
    addFloat (layout, id::phase, "Phase", { 0, 360 }, 0, text::degrees);
    addChoice (layout, id::retrigger, "Retrigger", retriggerNames, song);
    addFloat (layout, id::smooth, "Smooth", { 0, 1 }, 0, text::percent);
    addBool (layout, id::freeze, "Freeze", false);

    addFloat (layout, id::envAmount, "Envelope amount", { -8, 8 }, 0, text::octaves);
    addFloat (layout, id::envAttack, "Envelope attack", skewed (0.1f, 200, 10), 5, text::millis);
    addFloat (layout, id::envRelease, "Envelope release", skewed (5, 2000, 200), 150, text::millis);
    addBool (layout, id::envSync, "Envelope release sync", false);
    addChoice (layout, id::envNote, "Envelope release note", notes, notes.indexOf ("1/8"));
    addChoice (layout, id::envSource, "Envelope source", sourceNames, 0);
    addFloat (layout, id::envThreshold, "Envelope threshold", { -60, 0 }, -24, text::decibels);

    addBool (layout, id::stepsOn, "Steps", false);
    addFloat (layout, id::stepCount, "Step count", juce::NormalisableRange<float> (1, 16, 1), 8, text::count);
    addChoice (layout, id::stepDivision, "Step division", notes, notes.indexOf ("1/16"));
    addFloat (layout, id::stepAmount, "Step amount", { -8, 8 }, 2, text::octaves);
    addFloat (layout, id::stepGlide, "Step glide", { 0, 1 }, 0.2f, text::percent);
    addFloat (layout, id::stepSwing, "Step swing", { 0, 0.75f }, 0, text::percent);

    for (int i = 0; i < 16; ++i)
        addFloat (layout, id::step (i), "Step " + juce::String (i + 1), { -1, 1 }, 0, text::step);

    addChoice (layout, id::stereoMode, "Stereo mode", stereoNames, offset);
    addFloat (layout, id::stereoPhase, "Stereo phase", { 0, 180 }, 90, text::degrees);
}

/** The modulation's settings for a block, read from the parameters (or set by a test). */
struct Settings
{
    int shape = 1;
    bool sync = true;
    int division = 25;          // index into noteValues(): 1/1
    float rate = 0.5f;          // Hz, when not synced
    float lfoDepth = 1;         // 0-1
    float phase = 0;            // degrees, where in the cycle the song's start (the bar) falls
    int retrigger = song;
    float smooth = 0;
    bool freeze = false;

    float envAmount = 0;        // octaves at full level
    float envAttackMs = 5, envReleaseMs = 150;
    bool envSync = false;
    int envNote = 14;
    bool envSidechain = false;
    float envThresholdDb = -24;

    bool stepsOn = false;
    int stepCount = 8;
    int stepDivision = 9;       // 1/16
    float stepAmount = 2, stepGlide = 0.2f, stepSwing = 0;
    std::array<float, 16> steps {};

    int stereoMode = offset;
    float stereoPhase = 90;     // degrees
};

/** The settings from a plugin's parameters. */
inline Settings readSettings (juce::AudioProcessorValueTreeState& state)
{
    const auto get = [&] (const juce::String& pid) { return state.getRawParameterValue (pid)->load(); };
    const auto index = [&] (const juce::String& pid) { return juce::roundToInt (get (pid)); };
    const auto flag = [&] (const juce::String& pid) { return get (pid) >= 0.5f; };

    Settings s;
    s.shape = index (id::lfoShape);
    s.sync = flag (id::sync);
    s.division = index (id::division);
    s.rate = get (id::rate);
    s.lfoDepth = get (id::lfoDepth);
    s.phase = get (id::phase);
    s.retrigger = index (id::retrigger);
    s.smooth = get (id::smooth);
    s.freeze = flag (id::freeze);
    s.envAmount = get (id::envAmount);
    s.envAttackMs = get (id::envAttack);
    s.envReleaseMs = get (id::envRelease);
    s.envSync = flag (id::envSync);
    s.envNote = index (id::envNote);
    s.envSidechain = index (id::envSource) == 1;
    s.envThresholdDb = get (id::envThreshold);
    s.stepsOn = flag (id::stepsOn);
    s.stepCount = index (id::stepCount);
    s.stepDivision = index (id::stepDivision);
    s.stepAmount = get (id::stepAmount);
    s.stepGlide = get (id::stepGlide);
    s.stepSwing = get (id::stepSwing);

    for (int i = 0; i < 16; ++i)
        s.steps[static_cast<size_t> (i)] = get (id::step (i));

    s.stereoMode = index (id::stereoMode);
    s.stereoPhase = get (id::stereoPhase);
    return s;
}

/** What moves a sweep at one moment, for each side. */
struct Output
{
    std::array<float, 2> lfo {};        // -1 to 1, scaled by the LFO's depth
    std::array<double, 2> phase {};     // the LFO's phase (0-1), for the endless sweeps' saws
    float envelope = 0;                 // octaves: the follower's level (0-1) times its amount
    float steps = 0;                    // octaves: the step's value times its amount
};

/** Runs the shared modulation at a control rate: begin() once a block with the song's position,
    key() every sample with the envelope's input, next() every `interval` samples. */
class Modulator
{
public:
    void prepare (double newSampleRate, int controlInterval)
    {
        sampleRate = newSampleRate;
        interval = std::max (1, controlInterval);
        const auto controlRate = sampleRate / interval;
        lfoPhase.prepare (controlRate, 15);
        stepPhase.prepare (controlRate, 15);
        reset();
    }

    void reset()
    {
        lfoPhase.reset();
        stepPhase.reset();
        follower.reset();
        trigger = {};
        smoothed = { 0, 0 };
        held = {};
        triggered = false;
        fresh = true;
    }

    /** Once a block: the settings and where the song is (playing or not). */
    void begin (const Settings& newSettings, const dsp::SongPosition& position)
    {
        s = newSettings;
        bpm = position.bpm > 20 ? position.bpm : 120.0;
        beatsPerBar = position.beatsPerBar > 0 ? position.beatsPerBar : 4.0;

        const auto release = s.envSync ? dsp::noteSeconds (s.envNote, bpm, beatsPerBar) * 1000.0 : s.envReleaseMs;
        follower.set (sampleRate, s.envAttackMs, static_cast<float> (release));
        threshold = juce::Decibels::decibelsToGain (s.envThresholdDb);

        const auto period = cycleSeconds();
        const auto offset = s.phase / 360.0;
        const bool locked = s.retrigger == song && s.sync && position.playing && ! s.freeze;
        const auto lfoTarget = locked ? std::optional<double> (position.beats / dsp::noteBeats (s.division, beatsPerBar) + offset) : std::nullopt;

        const auto stepBeats = dsp::noteBeats (s.stepDivision, beatsPerBar) * juce::jlimit (1, 16, s.stepCount);
        const auto stepSeconds = stepBeats * 60.0 / bpm;
        const auto stepTarget = s.stepsOn && position.playing && ! s.freeze ? std::optional<double> (position.beats / stepBeats) : std::nullopt;

        // The first block after being got ready starts where the song is: nothing to glide from.
        if (fresh && lfoTarget)     lfoPhase.reset (*lfoTarget);
        if (fresh && stepTarget)    stepPhase.reset (*stepTarget);
        fresh = false;

        lfoIncrement = s.freeze ? 0.0 : interval / (period * sampleRate);
        stepIncrement = s.freeze ? 0.0 : interval / (stepSeconds * sampleRate);
        lfoPhase.begin (lfoIncrement, lfoTarget);
        stepPhase.begin (stepIncrement, stepTarget);
    }

    /** One LFO cycle, in seconds, at the block's tempo. */
    double cycleSeconds() const
    {
        return s.sync ? dsp::noteSeconds (s.division, bpm, beatsPerBar) : 1.0 / std::max (0.001f, s.rate);
    }

    /** Every sample: the envelope's input (the plugin's own or its sidechain's, mono). */
    void key (float sample)
    {
        if (s.freeze)
            return;

        const auto level = follower.process (sample);

        if (trigger.process (level, threshold))
            triggered = true;
    }

    /** The follower's level now, 0-1 over a 48 dB range. */
    float envelopeLevel() const
    {
        const auto db = juce::Decibels::gainToDecibels (follower.value, -100.0f);
        return juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
    }

    /** Every `interval` samples: the modulation now, then moved on (by `share` of a tick, for a
        block's shorter last one). */
    Output next (double share = 1)
    {
        lfoPhase.increment = lfoIncrement * share;
        stepPhase.increment = stepIncrement * share;

        if (s.freeze)
            return held;

        // A hit over the threshold starts the cycle again (envelope trigger), from the phase.
        if (triggered && s.retrigger == envelopeTrigger)
            lfoPhase.reset (s.phase / 360.0);

        triggered = false;

        const auto cycle = lfoPhase.cycle;
        const auto left = lfoPhase.next();
        const auto right = s.stereoMode == offset ? dsp::wrap (left + s.stereoPhase / 360.0) : left;

        Output out;
        out.phase = { left, right };

        // Smoothing rounds the square's and the random steps' corners: up to a quarter cycle.
        const auto smoothSeconds = s.smooth * 0.25 * cycleSeconds();
        const auto a = smoothSeconds <= 0 ? 1.0f : static_cast<float> (1 - std::exp (-interval / (smoothSeconds * sampleRate)));

        for (size_t side = 0; side < 2; ++side)
        {
            const auto p = side == 0 ? left : right;
            const auto raw = dsp::lfoShape (s.shape, p, cycle + (side == 1 && p < left ? 1 : 0));
            smoothed[side] += a * (raw - smoothed[side]);
            out.lfo[side] = smoothed[side] * s.lfoDepth;
        }

        if (s.stereoMode == inverse)
            out.lfo[1] = -out.lfo[0];

        out.envelope = envelopeLevel() * s.envAmount;

        if (s.stepsOn)
        {
            dsp::StepSequence seq;
            seq.values = s.steps;
            seq.count = s.stepCount;
            seq.glide = s.stepGlide;
            seq.swing = s.stepSwing / 0.75f;
            out.steps = seq.at (stepPhase.next()) * s.stepAmount;
        }

        held = out;
        return out;
    }

    const Settings& settings() const    { return s; }
    int controlInterval() const         { return interval; }

private:
    Settings s;
    double sampleRate = 48000, bpm = 120, beatsPerBar = 4, lfoIncrement = 0, stepIncrement = 0;
    int interval = 16;
    dsp::LockedPhase lfoPhase, stepPhase;
    dsp::EnvelopeFollower follower;
    dsp::LevelTrigger trigger;
    float threshold = 0.06f;
    std::array<float, 2> smoothed {};
    Output held;
    bool triggered = false, fresh = true;
};

/** An LFO value from -1 to 1 as 0 to 1. */
inline float unipolarOf (float bipolar)    { return juce::jlimit (0.0f, 1.0f, 0.5f * (bipolar + 1)); }

/** The feedback loop's clip: clean up to full scale (above it bending smoothly towards twice
    that, so the loop can't run away), driven harder (and earlier) by `drive` (0-1). */
inline float loopClip (float x, float drive)
{
    const auto k = 1.0f + 4.0f * drive;
    const auto u = x * k;
    const auto a = std::abs (u);
    return (a <= 1.0f ? u : std::copysign (1.0f + std::tanh (a - 1.0f), u)) / k;
}

/** A soft ceiling at the output: untouched below 0.8, approaching (never reaching) full scale
    above, so a ringing loop stays under 0 dBFS. */
inline float ceiling (float x)
{
    const auto a = std::abs (x);
    return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x) * 0.9999f;
}

/** Splits a signal into the band an effect works on and what stays dry: below the low cut and
    above the high cut (one-pole crossovers, so lows + band + highs is the input exactly). */
struct BandSplit
{
    dsp::OnePole low, high;
    float lowHz = 20, highHz = 20000;
    double sampleRate = 48000;

    void prepare (double rate)      { sampleRate = rate; low.reset(); high.reset(); set (lowHz, highHz); }

    void set (float lowCut, float highCut)
    {
        lowHz = lowCut;
        highHz = highCut;
        low.set (sampleRate, lowCut);
        high.set (sampleRate, std::min (highCut, static_cast<float> (sampleRate * 0.45)));
    }

    /** The band, with what stays dry written to `rest`. */
    float process (float x, float& rest)
    {
        const auto lows = lowHz > 20.5f ? low.lowpass (x) : 0.0f;
        const auto above = x - lows;
        const auto band = highHz < 19999.0f ? high.lowpass (above) : above;
        rest = x - band;
        return band;
    }
};

} // namespace gkp::mod
