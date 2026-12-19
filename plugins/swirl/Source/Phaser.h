#pragma once

#include "SweepModulation.h"

/** Swirl Phaser's sound: all-pass stages swept in octaves, from the classic four-stage swirl to
    24 stages, notch filters of their own width, two phasers in series or parallel, and the
    endless (barberpole) sweep; feedback with tone and drive, vintage and lamp character, stereo
    and band limits. Fed one stereo sample at a time, with its modulation (gkp::mod) worked out by
    the processor every `controlInterval` samples. */
namespace swirl
{

enum Mode { classic, notch, dual, barberpole };
enum Character { clean, vintage, lamp };

constexpr int maxStages = 24, maxNotches = 12;

/** Everything the sound depends on, in the parameters' own units. */
struct Settings
{
    int mode = classic;
    int stages = 6;             // 2-24, even (classic and dual)
    int notches = 4;            // 1-12 (notch and barberpole)
    float width = 0.5f;         // 0-1: the notches' width
    float spread = 0;           // -1 to 1: the stages' corners spread apart (octaves = 2 x spread)
    bool parallel = false;      // dual: the two phasers side by side instead of one into the other
    float depthB = 2;           // dual: the second phaser's depth, octaves
    bool down = false;          // barberpole: the notches fall instead of rising

    float frequency = 800;      // Hz: the sweep's centre
    float depth = 3;            // octaves the LFO sweeps over

    float feedback = 0.4f;      // -0.99 to 0.99
    float feedbackTone = 0;     // -1 dark to 1 bright
    float drive = 0;            // 0-1: soft clip in the loop

    int character = clean;
    float age = 0;              // 0-1

    float lowCut = 20, highCut = 20000;
    float mix = 0.5f;           // -1 to 1: negative inverts the wet
    float outputDb = 0;
};

/** One side's phaser. */
class Channel
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Every control tick: the settings and where the sweep is: the LFO's part and the
        envelope's and steps' part (octaves from the centre), and the LFO's phase, which drives the
        endless sweep's saw (the envelope and steps shift it). `samples` to the next tick, over
        which the stages' corners glide. */
    void control (const Settings&, float lfoOctaves, float modOctaves, double sawPhase, int samples);

    float process (float x);

    /** The centre the stages sweep around now, Hz (for the picture and the agent). */
    float sweepHz() const   { return currentHz; }

private:
    double sampleRate = 48000;
    std::array<gkp::dsp::AllpassStage, maxStages> a {}, b {};
    std::array<gkp::dsp::AllpassStage2, maxNotches> notchStages {}, poleStages {};
    std::array<float, maxStages> gainA {}, stepA {}, gainB {}, stepB {};
    std::array<float, maxNotches> gainN {}, stepN {}, gainP {}, stepP {}, depthN {}, stepDepth {};
    float q = 1, feedbackSample = 0, currentHz = 800;
    gkp::dsp::OnePole tone;
    gkp::mod::BandSplit band;
    gkp::dsp::Smoothed feedback, mix, gain, drive;
    float made = 1;     // the make-up for the notches' loss at the mix

    // A changed mode or stage count crossfades from the old sound to the new.
    int mode = classic, stages = 6, notches = 4, fromMode = classic, fromStages = 6, fromNotches = 4;
    int fadeLeft = 0, fadeLength = 480;
    Settings settings;
    float lampOctaves = 0;
    bool primed = false;

    std::array<float, maxStages> outA {}, outB {};
    std::array<float, maxNotches> outN {}, outP {};

    void setGains (float* current, float* step, const float* target, int count, int samples, bool snap, bool wraps);
};

/** Both sides, with the stereo modes. */
class Phaser
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Every control tick, as Channel::control, with each side's LFO octaves and phase; mid/side
        phases only the sides, with the left channel's sweep. */
    void control (const Settings&, std::array<float, 2> lfoOctaves, float modOctaves, std::array<double, 2> phases, bool midSide, int samples);
    void process (float& left, float& right);

    Channel& channel (int side)     { return channels[static_cast<size_t> (side)]; }

private:
    std::array<Channel, 2> channels;
    bool midSide = false;
};

/** Where the stages' corner is, Hz, for a centre and a sweep in octaves, kept inside 20 Hz to
    just under half the sample rate. */
float sweepFrequency (float centreHz, float octaves, double sampleRate);

} // namespace swirl
