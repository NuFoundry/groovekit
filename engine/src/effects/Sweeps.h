#pragma once

#include "EffectPlugin.h"
#include "Effects.h"

namespace gk::effects
{

/** The sweep of a phaser or flanger: rate in Hz or a note value, locked to the song's beats while
    it plays (the same on every playback and render) and running free while it stands, with the
    right side's sweep a phase offset on from the left's. */
struct Sweep
{
    gkp::dsp::LockedPhase phase;
    double sampleRate = 48000;

    void prepare (double rate)      { sampleRate = rate; phase.prepare (rate); phase.reset(); }

    /** For a block: noteIndex -1 runs at hz, otherwise a note value (gkp::dsp::noteValues). */
    void begin (const EffectPlugin::BlockTiming&, double hz, int noteIndex);
};

/** The Simple Phaser's sound, outside the plugin so tests can drive it: a cascade of 2 to 12
    trapezoidal all-pass stages per side added to the input, swept as a triangle in octaves from
    `frequency` up by `depth` octaves, feedback from the last stage, the lows below lowCut kept dry
    and the level matched so switching it on doesn't jump. */
class PhaserCore
{
public:
    static constexpr int maxStages = 12;
    static const std::vector<const char*>& stageNames();
    static int stagesFor (int choice);

    struct Settings
    {
        float depth = 5, frequency = 100, feedback = 0.7f, stereoDegrees = 0, lowCut = 20;
        int stages = 4;
    };

    void prepare (double sampleRate);
    void reset();
    /** Jumps every smoothed value to the settings (a fresh start, no glide). */
    void snap (const Settings&);

    /** One stereo sample, at sweep phase `phase` (0-1, the left side's). */
    void process (float& left, float& right, double phase, const Settings&);

    /** The gain that keeps the average level when switched on, for a feedback. */
    static float levelMatch (float feedback);

    /** The corner of the stages at a sweep position (0 bottom, 1 top). */
    static float cornerHz (float frequency, float depth, float position);

private:
    double sampleRate = 48000;
    gkp::dsp::AllpassCascade<maxStages> cascades[2];
    float lastWet[2] {};
    gkp::dsp::Smoothed depth, frequency, feedback, stereo, lowCut, fade;
    OnePole lows[2];
    float lowCutSet = -1;
    int stagesFrom = 4, stagesTo = 4;
};

/** The Simple Flanger's sound: a short delay swept as a triangle in octaves of the comb from
    delayMs up by `depth` octaves (to at most 20 ms), read with cubic interpolation, feedback
    positive (metallic) or negative (hollow), and through zero: the dry is always delayed by
    zeroMs (the latency it reports) so the wet can pass it. Lows below lowCut stay dry; the level
    is matched. */
class FlangerCore
{
public:
    /** How far the dry is delayed, so the wet can go ahead of it in through-zero. */
    static constexpr float zeroMs = 3.0f;
    static constexpr float maxDelayMs = 20.0f;

    struct Settings
    {
        float delayMs = 1, depth = 3, feedback = 0.5f, throughZero = 0, stereoDegrees = 90, lowCut = 20;
        bool invertWet = false;     // the tape "suck": the wet cancels the dry at the zero point
    };

    void prepare (double sampleRate);
    void reset();
    void snap (const Settings&);

    void process (float& left, float& right, double phase, const Settings&);

    /** The wet's delay against the dry, in ms, at a sweep position (0 bottom, 1 top): from
        delayMs up by depth octaves, or in through-zero from up to zeroMs ahead of the dry
        (negative) through zero to the same top. */
    static float delayAt (float delayMs, float depth, float throughZero, float position);

    int latencySamples() const      { return zeroSamples; }

private:
    double sampleRate = 48000;
    DelayLine wet[2], dry[2];
    int zeroSamples = 144;
    gkp::dsp::Smoothed delay, depth, feedback, throughZero, stereo, lowCut;
    OnePole lows[4];   // the wet's input, then the late dry, per side
    float lowCutSet = -1;
};

//==============================================================================
/** Simple Phaser (kind `phaser`, which used to be the host library's phaser): every parameter
    automatable and smoothed, the sweep in Hz or locked to a note value. */
class PhaserPlugin : public EffectPlugin
{
public:
    PhaserPlugin (tracktion::PluginCreationInfo);

    static const char* xmlTypeName;

    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getShortName (int) override            { return "Phaser"; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

private:
    PhaserCore core;
    Sweep sweep;
    PhaserCore::Settings settings() const;
};

/** Simple Flanger (kind `flanger`). */
class FlangerPlugin : public EffectPlugin
{
public:
    FlangerPlugin (tracktion::PluginCreationInfo);

    static const char* xmlTypeName;

    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getShortName (int) override            { return "Flanger"; }
    double getLatencySeconds() override;
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

private:
    FlangerCore core;
    Sweep sweep;
    FlangerCore::Settings settings() const;
};

/** The choices of a sweep's sync parameter: off, then every note value. */
const std::vector<const char*>& sweepSyncNames();

} // namespace gk::effects
