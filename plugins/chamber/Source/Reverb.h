#pragma once

#include "Dsp.h"

#include <array>

namespace chamber
{

/** The longest pre-delay (synced ones longer than this are held at it), and the longest window
    the tail is reversed in. */
constexpr float maxPredelaySeconds = 2.0f;
constexpr float maxReverseSeconds = 4.0f;

enum Algorithm { chamberHall, room, hall, plate, vintage, shimmerHall, huge };

struct Settings
{
    float size = 0.5f, decay = 2.5f, predelayMs = 10, damping = 7000, lowCut = 80, highCut = 16000, diffusion = 0.7f;
    float modRate = 0.5f, modDepth = 0.3f, early = 0.4f, width = 1, duck = 0, mix = 0.35f;
    bool freeze = false;

    int algorithm = chamberHall;
    float density = 0, earlySize = 0.5f, earlyShape = 0.5f, late = 1;
    float lowMult = 1, lowCross = 250, highMult = 1, highCross = 4000;     // decay by frequency
    float bell1Freq = 400, bell1Gain = 0, bell2Freq = 3000, bell2Gain = 0;
    float duckRelease = 0.25f;
    bool gate = false, reverse = false;
    float gateThreshold = 0.0316f, lengthSeconds = 0.4f;                // gate and reverse window
    float monoBass = 0;                                                  // Hz; under 20 is off
    float shimmer = 0.5f;
    int shimmerInterval = 0;                                             // octave up, fifth up, octave and fifth, octave down
};

/** The reverb: pre-delay, early reflections, input diffusion, then a network of eight delay
    lines feeding each other through a Householder matrix, each damped, slowly modulated and
    (with density) smeared, with the decay set by the time they take to fall 60 dB, the lows and
    highs falling at their own multiples of it. An algorithm sets the network's character (a room,
    a hall, a plate, an early digital unit, a shimmer pitched up in the loop, a huge space). The
    wet signal is filtered and EQ'd, its bass made mono, gated or reversed, widened, ducked under
    the input and mixed in with equal power. */
class Reverb
{
public:
    static constexpr int lines = 8;

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings&);
    void process (float& left, float& right);

    /** The input's level lately, 0-1, for the window. */
    float inputLevel() const    { return follower.value; }

private:
    struct Shape
    {
        float length, early, earlyGain, diffusion, modulation, density, bandwidth;
        bool lofi, shimmer;
    };

    double sampleRate = 48000;
    Settings s;
    Shape shape {};
    gkp::dsp::DelayLine predelay[2];
    std::array<gkp::dsp::Allpass, 4> diffusers[2];
    std::array<gkp::dsp::DelayLine, lines> network;
    std::array<gkp::dsp::Allpass, lines> smear;
    std::array<float, lines> lengths {}, gains {}, lowGains {}, highGains {}, damped {};
    std::array<gkp::dsp::OnePole, lines> dampers, lowSplit, highSplit;
    std::array<double, lines> lfoPhases {};
    gkp::dsp::OnePole lowCut1[2], lowCut2[2], highCut[2];
    gkp::dsp::Svf monoSide;
    gkp::dsp::Bell bell1[2], bell2[2];
    gkp::dsp::Svf bandwidth[2];
    gkp::dsp::PitchShifter shifter, reversers[2];
    gkp::dsp::Follower follower, duckFollower, gateFollower;
    gkp::dsp::Smoothed mixSmoothed, sizeSmoothed;
    float lengthsFor = -1, gateEnvelope = 0, gateAttack = 0.1f, gateRelease = 0.01f, held[2] {}, holdPhase = 0;
    int gateHold = 0;
    bool bySplit = false, fresh = true;

    void updateLengths (float size);
};

} // namespace chamber
