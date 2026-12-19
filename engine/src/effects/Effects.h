#pragma once

#include "EffectPlugin.h"

#include "common/Dsp.h"

namespace gk::effects
{

/** The delay line GrooveKit's own plugins use too (linear or cubic reads). */
using DelayLine = gkp::dsp::DelayLine;

/** A one-pole filter: low-pass, or high-pass as the input minus its low-pass. */
struct OnePole
{
    float coefficient = 0, state = 0;

    void setCutoff (float hz, double sampleRate)    { coefficient = std::exp (-juce::MathConstants<float>::twoPi * hz / static_cast<float> (sampleRate)); }
    float lowpass (float x)                         { return state = x + coefficient * (state - x); }
    float highpass (float x)                        { return x - lowpass (x); }
};

//==============================================================================
/** The choices of a delay's or reverb's note parameter: off (a time in ms or s), then the note
    values from 1/64 to 8 bars (gkp::dsp::noteValues, the first timeNoteCount). The index less one
    is the note value's. */
const std::vector<const char*>& timeNoteNames();

/** Delay (kind `delay`): stereo, its time a note value at the tempo where each block plays (so it
    follows tempo changes) or in ms, optionally bouncing between the sides, with the repeats
    filtered so they darken and thin as they fade, and ducked under the input. Outputs only the
    repeats: the slot's mix blends in the dry signal. */
class DelayCore
{
public:
    struct Settings
    {
        double seconds = 0.375;
        float feedback = 0.4f, lowCut = 100, highCut = 8000, width = 1, duck = 0;
        bool pingPong = false;
    };

    void prepare (double sampleRate);
    void reset();

    /** Once a block, before process: jump goes straight to the time (start, seek). */
    void begin (const Settings&, bool jump);
    void process (float& left, float& right);

private:
    double sampleRate = 48000;
    Settings s;
    DelayLine lines[2];
    gkp::dsp::DelayTime time;
    OnePole lowCuts[2], highCuts[2];
    gkp::dsp::Follower ducker;
};

class DelayPlugin : public EffectPlugin
{
public:
    DelayPlugin (tracktion::PluginCreationInfo);

    static const char* xmlTypeName;

    /** The older list of `sync` choices, by index, for songs saved before `note`. */
    static const std::vector<const char*>& oldSyncNames();

    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getShortName (int) override            { return "Delay"; }
    double getTailLength() const override               { return 8.0; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

private:
    DelayCore core;
};

//==============================================================================
/** Reverb (kind `reverb`): pre-delay (in ms or a note value), input diffusion and an eight-line
    feedback delay network with damping in its loops, its decay set as the time to fall 60 dB (in
    seconds or a note value). The type sets the network's character: hall (the first one's),
    room, plate or chamber. Outputs only the reverb. */
class ReverbCore
{
public:
    static constexpr int numLines = 8;
    static const std::vector<const char*>& typeNames();

    /** The longest pre-delay, synced or not. */
    static constexpr double maxPreDelaySeconds = 2.0;

    struct Settings
    {
        float preDelaySeconds = 0.01f, size = 0.5f, decay = 2, damping = 6000, lowCut = 150, highCut = 20000;
        float width = 1, diffusion = 0.7f, duck = 0;
        int type = 0;
    };

    void prepare (double sampleRate);
    void reset();
    void begin (const Settings&);
    void process (float& left, float& right);

private:
    double sampleRate = 48000;
    Settings s;
    DelayLine preDelay;
    DelayLine diffusers[4];
    DelayLine lines[numLines];
    OnePole damping[numLines];
    OnePole lowCut, highCuts[2];
    gkp::dsp::Follower ducker;
    float lineLengths[numLines] {};
    float gains[numLines] {};
    float diffuserSamples[4] {};
    float preDelaySamples = 1;
    float lastSize = -1, lastDecay = -1, lastDamping = -1, lastLowCut = -1, lastHighCut = -1;
    int lastType = -1;

    void updateLines();
};

class ReverbPlugin : public EffectPlugin
{
public:
    ReverbPlugin (tracktion::PluginCreationInfo);

    static const char* xmlTypeName;

    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getShortName (int) override            { return "Reverb"; }
    double getTailLength() const override               { return 20.0; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

private:
    ReverbCore core;
};

//==============================================================================
/** Chorus: three modulated voices per side, their LFOs spread in phase and opposed between the
    sides for width. Outputs only the voices. */
class ChorusPlugin : public EffectPlugin
{
public:
    ChorusPlugin (tracktion::PluginCreationInfo);

    static const char* xmlTypeName;

    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getShortName (int) override            { return "Chorus"; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

private:
    DelayLine lines[2];
    double phase = 0;
    float feedbackState[2] {};
};

//==============================================================================
/** Distortion: drive into a shaper (soft, hard, tube, fold or crush), at four times the sample
    rate so the harmonics don't fold back, then a tone filter and output level. */
class DistortionPlugin : public EffectPlugin
{
public:
    DistortionPlugin (tracktion::PluginCreationInfo);

    static const char* xmlTypeName;
    static const std::vector<const char*>& typeNames();

    /** The shaper: what one input sample becomes, before tone and output. The UI draws it. */
    static float shape (int type, float x, float driveDb);

private:
    /** The crush type's number of steps for a drive. */
    static float crushLevels (float driveDb);
    /** With the drive gain and crush levels worked out once per block. */
    static float shape (int type, float x, float drive, float levels);
public:

    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getShortName (int) override            { return "Distortion"; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;
    double getLatencySeconds() override;

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    OnePole tone[2];
    int maxBlock = 0;
};

} // namespace gk::effects
