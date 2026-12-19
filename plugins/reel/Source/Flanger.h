#pragma once

#include "SweepModulation.h"

/** Reel Flanger's sound: a short delay swept in octaves of its comb, classic, through zero (the
    wet passing the dry, which is held back a fixed 3 ms for it) or endless (two delays sweeping
    half a cycle apart, each faded out as it wraps); a comb tuned to a note; feedback with low and
    high cut and drive; tape and bucket-brigade character; stereo and band limits. Fed one stereo
    sample at a time, with its modulation (gkp::mod) worked out by the processor every control
    tick. */
namespace reel
{

enum Mode { classic, throughZero, barberpole };
enum Character { clean, tape, bbd };

/** How far the dry sound is held back, so the wet can pass it: the same in every mode, so the
    latency never changes with the mode. */
constexpr double headroomMs = 3.0;

/** The longest delay a sweep reaches. */
constexpr float maxDelayMs = 40.0f;

struct Settings
{
    int mode = classic;
    bool down = false;          // barberpole: the comb falls instead of rising
    int character = clean;

    float delayMs = 1;          // the shortest delay of the sweep (its highest notches)
    int delayNote = 0;          // 0 off, else the MIDI note (12 = C0) the comb is tuned to
    float depth = 3;            // octaves the sweep reaches up from the delay
    float pastZero = 0.3f;      // through zero: how far the wet goes ahead of the dry (share of 3 ms)
    float glideMs = 50;         // a moved delay glides there, like a hand on the reel

    float feedback = 0.5f;      // -0.99 to 0.99
    float feedbackLowCut = 20, feedbackHighCut = 20000;
    float drive = 0;

    float bounce = 0, age = 0;

    float lowCut = 20, highCut = 20000;
    float mix = 0.5f;           // -1 to 1: negative inverts the wet
    float outputDb = 0;
};

/** The delay a note tunes the comb to, ms (its period: the comb rings at the note). */
float noteDelayMs (int midiNote);

/** The delay (ms, wet against dry) for a sweep position: `unit` the LFO from 0 to 1, `octaves` the
    envelope's and steps' part. Negative in through-zero mode, when the wet is ahead. */
float sweepDelayMs (const Settings&, float baseMs, float unit, float octaves);

/** One side's flanger. */
class Channel
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Every control tick: the settings, the LFO from 0 to 1, the envelope's and steps' part
        (octaves), the LFO's phase (the endless sweep's saw), and the samples to the next tick,
        over which the delay glides. */
    void control (const Settings&, float unit, float modOctaves, double sawPhase, int samples);

    float process (float x);

    /** The delay the wet has against the dry now, ms (for the picture and the agent). */
    float delayNowMs() const    { return currentMs; }
    int headroomSamples() const { return headroom; }

private:
    double sampleRate = 48000;
    gkp::dsp::DelayLine line, dry;
    gkp::mod::BandSplit wetBand, dryBand;
    gkp::dsp::OnePole fbLow, fbHigh, colour1, colour2, loopColour;
    gkp::dsp::Smoothed feedback, mix, gain, drive;
    float made = 1;     // the make-up for the notches' loss at the mix
    std::array<float, 2> delay {}, delayStep {}, fade {}, fadeStep {};
    float baseMs = 1, currentMs = 1, loop = 0, level = 0;
    double bouncePhase = 0;
    int headroom = 144;
    uint32_t noise = 22222;
    Settings settings;
    bool primed = false;
};

class Flanger
{
public:
    void prepare (double sampleRate);
    void reset();
    void control (const Settings&, std::array<float, 2> units, float modOctaves, std::array<double, 2> phases, bool midSide, int samples);
    void process (float& left, float& right);

    Channel& channel (int side)     { return channels[static_cast<size_t> (side)]; }

private:
    std::array<Channel, 2> channels;
    bool midSide = false;
};

} // namespace reel
