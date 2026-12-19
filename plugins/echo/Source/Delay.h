#pragma once

#include "Dsp.h"

#include <array>

namespace echo
{

constexpr int maxTaps = 16;

enum Mode { stereo, pingPong, dual, midSide };

/** The longest delay a line holds, and the longest reversed window. Synced times longer than
    this (eight bars below 96 BPM, say) are held at it. */
constexpr float maxSeconds = 20.0f;
constexpr float maxReverseSeconds = 4.0f;

struct Settings
{
    static constexpr std::array<float, maxTaps> filled (float v)
    {
        std::array<float, maxTaps> a {};
        for (auto& x : a) x = v;
        return a;
    }

    int mode = 0;                       // stereo, ping-pong, dual, mid/side
    float timeSeconds = 0.375f, rightSeconds = 0.375f;
    bool link = true;                   // the right side's time from the left's (times ratio in dual and mid/side)
    float ratio = 1, feedback = 0.45f, crossfeed = 0, lowCut = 120, highCut = 6000, saturation = 0.2f;
    float wow = 0.15f, wowRate = 0.5f, diffusion = 0, duck = 0, width = 1, mix = 0.3f;
    bool freeze = false;

    int timeChange = 0;                 // glide, crossfade, jump
    int character = 0;                  // digital, tape, analogue, lo-fi
    float age = 0.3f, flutter = 0;
    int filter = 0;                     // gentle (6 dB) or resonant (12 dB)
    float resonance = 0.3f, bellFreq = 1000, bellGain = 0;
    int drive = 0;                      // soft, hard, tube, fold
    float diffusionSize = 0.5f, pitch = 0;
    bool reverse = false;
    float duckThreshold = 0, duckRelease = 0.2f, gate = 0;     // thresholds as gains; 0 is off
    int taps = 0;                       // 2 or more: the repeats are taps
    float tapSeconds = 0.125f, groove = 0, feel = 0, taper = 0.5f, spread = 0.5f;
    std::array<float, maxTaps> tapLevel = filled (1), tapPan = filled (0), tapTone = filled (20000);
};

/** The delay: a line each side read at a time that glides, crossfades or jumps when changed (and
    sways with wow and flutter), the repeats filtered, saturated, smeared, coloured by a character
    and pitched or reversed on their way round, a limiter in the loop once it could run away;
    stereo, bouncing between the sides, two times, or mid and side. With taps, the repeats are up
    to sixteen taps on the beat grid, each with its level, pan and tone, the pattern going round.
    The wet signal is widened, ducked under the input and mixed in. */
class Delay
{
public:
    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings&);
    void process (float& left, float& right);

    float inputLevel() const    { return follower.value; }

private:
    double sampleRate = 48000;
    Settings s;
    gkp::dsp::DelayLine lines[2];
    gkp::dsp::Smoothed times[2], mixSmoothed, tapSpacing;
    float targets[2] {}, fadeFrom[2] {}, fadeTo[2] {}, fade[2] { 1, 1 }, fadeStep = 0.001f;
    gkp::dsp::OnePole lowCut[2], highCut[2], tapeLoss[2];
    gkp::dsp::Svf lowRes[2], highRes[2], bbd[2][2];
    gkp::dsp::Bell bells[2];
    std::array<gkp::dsp::Allpass, 2> diffusers[2];
    gkp::dsp::PitchShifter shifters[2], reversers[2];
    std::array<gkp::dsp::OnePole, maxTaps> tapFilters;
    double wowPhase = 0, flutterPhase = 0;
    gkp::dsp::Follower follower, duckFollower, gateFollower;
    float gateGain = 1, gateCoefficient = 0.01f, holdPhase[2] {}, held[2] {};
    gkp::dsp::DcBlocker dc[2];
    juce::Random noise { 1234 };
    bool limit = false, fresh = true;

    float roundTrip (float x, int side);
    float loop (float x, int side, float feedback);
    float colour (float x, int side);
    float shape (float x) const;
    float readLine (int side, float sway);
};

} // namespace echo
