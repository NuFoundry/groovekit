#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

/** DSP pieces GrooveKit's plugins are built from. All per-sample, all plain. */
namespace gkp::dsp
{

constexpr double twoPi = juce::MathConstants<double>::twoPi;

/** PolyBLEP: the correction that rounds off a step at phase 0 so it doesn't alias. */
inline double blep (double t, double dt)
{
    if (t < dt)         { t /= dt; return t + t - t * t - 1; }
    if (t > 1 - dt)     { t = (t - 1) / dt; return t * t + t + t + 1; }
    return 0;
}

inline double wrap (double phase)       { return phase - std::floor (phase); }
inline double noteHz (double note)      { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
inline float softClip (float x)         { return std::tanh (x); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }

/** Zero for values too small to hear, so feedback paths never sink into denormals. */
inline float flush (float x)            { return std::abs (x) < 1.0e-15f ? 0.0f : x; }

/** Equal-power gains for a pan position (-1 to 1), 1 each in the centre. */
inline std::pair<float, float> panGains (float pan)
{
    const auto angle = (juce::jlimit (-1.0f, 1.0f, pan) + 1) * juce::MathConstants<float>::pi / 4;
    return { std::cos (angle) * juce::MathConstants<float>::sqrt2, std::sin (angle) * juce::MathConstants<float>::sqrt2 };
}

/** The classic shapes, band-limited: 0 sine, 1 triangle, 2 saw, 3 square, 4 pulse (width 0-1), 5 soft saw. */
inline float waveform (int shape, double phase, double increment, double width = 0.25)
{
    const auto t = wrap (phase);
    const auto dt = std::min (0.5, std::abs (increment));

    switch (shape)
    {
        case 0:  return static_cast<float> (std::sin (twoPi * t));
        case 1:  return static_cast<float> (t < 0.5 ? 4 * t - 1 : 3 - 4 * t);
        case 3:  return static_cast<float> ((t < 0.5 ? 1 : -1) + blep (t, dt) - blep (wrap (t + 0.5), dt));
        case 4:  { const auto w = juce::jlimit (0.05, 0.95, width); return static_cast<float> ((t < w ? 1 : -1) + blep (t, dt) - blep (wrap (t + 1 - w), dt)); }
        case 5:  return static_cast<float> (std::tanh (1.6 * (2 * t - 1 - blep (t, dt))) / std::tanh (1.6));
        default: return static_cast<float> (2 * t - 1 - blep (t, dt));
    }
}

/** A shape that morphs: 0 sine, 1 triangle, 2 saw, 3 square, 4 pulse; in between, a crossfade. */
inline float morph (double position, double phase, double increment, double width)
{
    const auto p = juce::jlimit (0.0, 4.0, position);
    const auto a = static_cast<int> (std::floor (p));
    const auto f = static_cast<float> (p - a);
    const auto first = waveform (a, phase, increment, width);
    return f < 0.001f ? first : lerp (first, waveform (std::min (4, a + 1), phase, increment, width), f);
}

//==============================================================================
/** Cytomic's trapezoidal state-variable filter, one 12 dB stage: 0 low-pass, 1 high-pass,
    2 band-pass, 3 notch, 4 peak. Set cutoff in Hz and resonance 0-1 before processing. */
struct Svf
{
    float ic1 = 0, ic2 = 0, g = 0.1f, k = 2;

    void set (double sampleRate, float hz, float resonance)
    {
        g = static_cast<float> (std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, sampleRate * 0.45, static_cast<double> (hz)) / sampleRate));
        k = 2.0f - 1.96f * juce::jlimit (0.0f, 1.0f, resonance);
    }

    float process (float x, int type)
    {
        const auto a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const auto v3 = x - ic2;
        const auto v1 = a1 * ic1 + a2 * v3;
        const auto v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;

        switch (type)
        {
            case 1:  return x - k * v1 - v2;
            case 2:  return v1 * k;
            case 3:  return x - k * v1;
            case 4:  return x - k * v1 - 2 * v2;
            default: return v2;
        }
    }

    void reset() { ic1 = ic2 = 0; }
};

/** A one-pole low-pass (or high-pass) for tone and damping. */
struct OnePole
{
    float z = 0, a = 0.1f;

    void set (double sampleRate, float hz)
    {
        a = static_cast<float> (1 - std::exp (-twoPi * juce::jlimit (1.0, sampleRate * 0.49, static_cast<double> (hz)) / sampleRate));
    }

    float lowpass (float x)    { z += a * (x - z); return z; }
    float highpass (float x)   { return x - lowpass (x); }
    void reset()               { z = 0; }
};

struct DcBlocker
{
    float x1 = 0, y1 = 0;
    float process (float x) { const auto y = x - x1 + 0.995f * y1; x1 = x; y1 = y; return y; }
};

//==============================================================================
/** An ADSR with a curve: 0 linear, towards 1 more exponential (snappier decays). */
struct Envelope
{
    enum Stage { idle, attack, decay, sustain, release };

    Stage stage = idle;
    float value = 0, attackRate = 0, decayCoefficient = 0, releaseCoefficient = 0, sustainLevel = 0;
    double sampleRate = 48000;

    void prepare (double rate)  { sampleRate = rate; }

    void set (float a, float d, float s, float r, float curve = 0.6f)
    {
        attackRate = 1.0f / std::max (1.0f, static_cast<float> (a * sampleRate));
        const auto shape = juce::jmap (juce::jlimit (0.0f, 1.0f, curve), 3.0f, 8.0f);
        decayCoefficient = std::exp (-shape / std::max (1.0f, static_cast<float> (d * sampleRate)));
        releaseCoefficient = std::exp (-shape / std::max (1.0f, static_cast<float> (r * sampleRate)));
        sustainLevel = juce::jlimit (0.0f, 1.0f, s);
    }

    void noteOn()               { stage = attack; }
    void noteOff()              { if (stage != idle) stage = release; }
    void reset()                { stage = idle; value = 0; }
    bool isActive() const       { return stage != idle; }

    float next()
    {
        switch (stage)
        {
            case attack:
                value += attackRate;
                if (value >= 1) { value = 1; stage = decay; }
                break;
            case decay:
                value = sustainLevel + (value - sustainLevel) * decayCoefficient;
                if (value - sustainLevel < 0.0005f) { value = sustainLevel; stage = sustain; }
                break;
            case sustain:
                value = sustainLevel;
                break;
            case release:
                value *= releaseCoefficient;
                if (value < 0.0005f) { value = 0; stage = idle; }
                break;
            default:
                break;
        }

        return value;
    }
};

//==============================================================================
/** An LFO's value at a phase: see lfoShapeNames() for the shapes (below, with the other modulation pieces). */
inline float lfoShape (int shape, double phase, int64_t cycle = 0);

/** A free-running low-frequency oscillator, its shapes those of lfoShape(): 0 sine, 1 triangle,
    2 saw, 3 square, 4 sample and hold, 5 drifting random, 6 saw down, 7 and 8 exponential up and
    down, 9 lamp. For sweeps locked to the song, LockedPhase drives lfoShape() instead. */
struct Lfo
{
    double phase = 0;
    float held = 0, target = 0, drift = 0;
    juce::Random random;

    void reset (double startPhase = 0)   { phase = startPhase; held = target = drift = 0; }

    float next (double increment, int shape)
    {
        const auto previous = phase;
        phase = wrap (phase + increment);

        if (phase < previous || previous == 0.0)
        {
            held = random.nextFloat() * 2 - 1;
            target = random.nextFloat() * 2 - 1;
        }

        switch (shape)
        {
            case 4:  return held;
            case 5:  drift += (target - drift) * static_cast<float> (increment * 4); return drift;
            default: return lfoShape (shape, phase, 0);
        }
    }
};

//==============================================================================
/** A delay line read at fractional positions: linearly, or with a 4-point cubic (Hermite) that
    keeps the highs (about -0.5 dB at 10 kHz half-way between samples at 48 kHz, where linear
    loses 2 dB) and doesn't flutter when the read moves. One line for the engine's built-in
    effects and the plugins. */
struct DelayLine
{
    std::vector<float> buffer;
    int write = 0, mask = 3, length = 4;

    /** Room for reads up to maxSamples back; the storage rounds up to a power of two. */
    void prepare (int maxSamples)
    {
        length = std::max (4, maxSamples);
        buffer.assign (static_cast<size_t> (juce::nextPowerOfTwo (length)), 0.0f);
        mask = static_cast<int> (buffer.size()) - 1;
        write = 0;
    }

    void clear()    { std::fill (buffer.begin(), buffer.end(), 0.0f); }

    /** The longest delay prepared for (reads are kept within it). */
    int size() const { return length; }

    void push (float x)
    {
        buffer[static_cast<size_t> (write)] = x;
        write = (write + 1) & mask;
    }

    /** The sample pushed `delay` pushes ago: 1 is the newest. */
    float at (int delay) const      { return buffer[static_cast<size_t> ((write - delay) & mask)]; }

    /** The sample delaySamples ago (at least 1), linear interpolation. */
    float read (float delaySamples) const
    {
        const auto d = juce::jlimit (1.0f, static_cast<float> (length - 2), delaySamples);
        const auto whole = static_cast<int> (d);
        const auto frac = d - static_cast<float> (whole);
        const auto a = at (whole), b = at (whole + 1);
        return a + (b - a) * frac;
    }

    /** The sample delaySamples ago (at least 1), 4-point cubic (Hermite) interpolation. Below 2
        there is no newer neighbour yet, so the curve leans on the nearest sample instead. */
    float readCubic (float delaySamples) const
    {
        const auto d = juce::jlimit (1.0f, static_cast<float> (length - 3), delaySamples);
        const auto whole = static_cast<int> (d);
        const auto f = d - static_cast<float> (whole);
        const auto y0 = at (whole), y1 = at (whole + 1), y2 = at (whole + 2);
        const auto ym1 = whole > 1 ? at (whole - 1) : y0;
        const auto c1 = 0.5f * (y1 - ym1);
        const auto c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const auto c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }

    float readInt (int delaySamples) const
    {
        return at (juce::jlimit (1, length - 1, delaySamples));
    }
};

/** A Schroeder all-pass: smears without colouring. */
struct Allpass
{
    DelayLine line;
    int length = 1;
    float gain = 0.5f;

    void prepare (int samples, float g)
    {
        length = std::max (1, samples);
        gain = g;
        line.prepare (length + 2);
    }

    float process (float x)
    {
        const auto delayed = line.readInt (length);
        const auto y = delayed - gain * x;
        line.push (x + gain * delayed);
        return y;
    }

    /** The true all-pass (process() lifts some frequencies a little): unity gain at every
        frequency, so it can sit inside a feedback loop. */
    float processExact (float x)
    {
        const auto delayed = line.readInt (length);
        const auto v = flush (x + gain * delayed);
        line.push (v);
        return delayed - gain * v;
    }
};

/** A level follower for ducking and meters. */
struct Follower
{
    float value = 0, attackCoefficient = 0, releaseCoefficient = 0;

    void prepare (double sampleRate, float attackMs = 5, float releaseMs = 200)
    {
        attackCoefficient = static_cast<float> (std::exp (-1000.0 / (attackMs * sampleRate)));
        releaseCoefficient = static_cast<float> (std::exp (-1000.0 / (releaseMs * sampleRate)));
    }

    float process (float x)
    {
        const auto level = std::abs (x);
        value = level > value ? attackCoefficient * value + (1 - attackCoefficient) * level : releaseCoefficient * value + (1 - releaseCoefficient) * level;
        return value;
    }
};

/** A parameter smoothed over a few milliseconds, so knobs don't zip. */
struct Smoothed
{
    float current = 0, target = 0, coefficient = 0.001f;

    void prepare (double sampleRate, float ms = 20)  { coefficient = static_cast<float> (1 - std::exp (-1000.0 / (ms * sampleRate))); }
    void set (float v)                                { target = v; }
    void snap (float v)                               { current = target = v; }
    float next()                                      { current += coefficient * (target - current); return current; }
};

//==============================================================================
/** A note length for a synced time: its name, and its length in beats (quarter notes) or, for
    the bars, in bars. "." is dotted, "T" triplet (3 in the time of 2: "1/16T" is the "1/24"),
    "Q" quintuplet (5 in the time of 4) and "S" septuplet (7 in the time of 4). */
struct NoteValue
{
    const char* name;
    double length;
    bool bars = false;
};

/** Every note length a synced time can take, shortest first: the one list of musical divisions
    the engine's built-in effects and GrooveKit's plugins share. Saved songs keep the index, so the
    list only ever grows at its end. */
inline const std::vector<NoteValue>& noteValues()
{
    static const std::vector<NoteValue> list {
        { "1/64T", 1.0 / 24 }, { "1/64", 1.0 / 16 }, { "1/32T", 1.0 / 12 }, { "1/64.", 3.0 / 32 }, { "1/32", 1.0 / 8 },
        { "1/16S", 1.0 / 7 }, { "1/16T", 1.0 / 6 }, { "1/32.", 3.0 / 16 }, { "1/16Q", 1.0 / 5 }, { "1/16", 1.0 / 4 },
        { "1/8S", 2.0 / 7 }, { "1/8T", 1.0 / 3 }, { "1/16.", 3.0 / 8 }, { "1/8Q", 2.0 / 5 }, { "1/8", 1.0 / 2 },
        { "1/4S", 4.0 / 7 }, { "1/4T", 2.0 / 3 }, { "1/8.", 3.0 / 4 }, { "1/4Q", 4.0 / 5 }, { "1/4", 1 },
        { "1/2T", 4.0 / 3 }, { "1/4.", 3.0 / 2 }, { "1/2", 2 }, { "1/1T", 8.0 / 3 }, { "1/2.", 3 },
        { "1/1", 4 }, { "1/1.", 6 }, { "2 bars", 2, true }, { "4 bars", 4, true }, { "8 bars", 8, true },
        { "16 bars", 16, true }, { "32 bars", 32, true },
    };
    return list;
}

/** How many of the note values the delays' and reverbs' times offer (up to 8 bars). Their choice
    parameters were made with this many, and a plugin's choice is saved as a share of its range,
    so they keep it; the sweeps (to 32 bars) take the whole list. */
constexpr int timeNoteCount = 30;

/** The note values' names: all of them, or the first `count`. */
inline juce::StringArray noteNames (int count = -1)
{
    juce::StringArray names;
    for (auto& n : noteValues())
        if (count < 0 || names.size() < count)
            names.add (n.name);
    return names;
}

/** Where a name sits in noteValues(), or -1. The older list's "2/1" is two bars. */
inline int findNote (const juce::String& name)
{
    return noteNames().indexOf (name == "2/1" ? juce::String ("2 bars") : name);
}

/** A note value from any way of writing it, or -1: its name ("1/8.", "1/16T", "2 bars"), the
    counting name of a tuplet (1/n for any n: "1/24" is 1/16T, "1/12" 1/8T, "1/48" 1/32T, "1/20"
    1/16Q, "1/28" 1/16S), words ("1/8 dotted", "1/16 triplet", "1/4 quintuplet", "1/8 septuplet",
    "1 bar", "bar"), "d" or "t" for dotted and triplet, "n/1" for n bars, any case and spacing. */
inline int parseNote (const juce::String& text)
{
    auto t = text.trim().toLowerCase().replace ("dotted", ".").replace ("triplet", "t").replace ("quintuplet", "q")
                 .replace ("septuplet", "s").removeCharacters (" _-");

    if (t.isEmpty())
        return -1;

    // Bars: "2 bars", "1bar", "bar", "4/1".
    if (t.endsWith ("bars") || t.endsWith ("bar"))
    {
        const auto count = t.upToFirstOccurrenceOf ("bar", false, false);

        if (! count.containsOnly ("0123456789"))   // "1/2 bar", "1.5 bars"
            return -1;

        const auto n = count.isEmpty() ? 1 : count.getIntValue();
        return n == 1 ? findNote ("1/1") : findNote (juce::String (n) + " bars");
    }

    if (! t.startsWith ("1/"))
    {
        if (t.endsWith ("/1") && t.dropLastCharacters (2).containsOnly ("0123456789"))
            return t == "1/1" ? findNote ("1/1") : findNote (t.dropLastCharacters (2) + " bars");

        return -1;
    }

    auto rest = t.substring (2);
    auto factor = 1.0;

    if (rest.endsWith (".") || rest.endsWith ("d"))   { factor = 1.5; rest = rest.dropLastCharacters (1); }
    else if (rest.endsWith ("t"))                     { factor = 2.0 / 3; rest = rest.dropLastCharacters (1); }
    else if (rest.endsWith ("q"))                     { factor = 4.0 / 5; rest = rest.dropLastCharacters (1); }
    else if (rest.endsWith ("s"))                     { factor = 4.0 / 7; rest = rest.dropLastCharacters (1); }

    if (rest.isEmpty() || ! rest.containsOnly ("0123456789"))
        return -1;

    const auto beats = 4.0 / rest.getIntValue() * factor;
    const auto& list = noteValues();

    for (size_t i = 0; i < list.size(); ++i)
        if (! list[i].bars && std::abs (list[i].length - beats) < 1.0e-9)
            return static_cast<int> (i);

    return -1;
}

/** A tuplet's counting name ("1/24" for 1/16T, "1/20" for 1/16Q), or empty for the others. */
inline juce::String countingName (int index)
{
    const auto& list = noteValues();

    if (index < 0 || index >= static_cast<int> (list.size()) || list[static_cast<size_t> (index)].bars)
        return {};

    const juce::String name (list[static_cast<size_t> (index)].name);

    if (! (name.endsWithChar ('T') || name.endsWithChar ('Q') || name.endsWithChar ('S')))
        return {};

    const auto n = juce::roundToInt (4.0 / list[static_cast<size_t> (index)].length);
    return std::abs (4.0 / n - list[static_cast<size_t> (index)].length) < 1.0e-9 ? "1/" + juce::String (n) : juce::String();
}

/** A note length in beats (quarter notes), with bars as long as the time signature makes them. */
inline double noteBeats (int index, double beatsPerBar = 4)
{
    const auto& list = noteValues();
    const auto& n = list[static_cast<size_t> (juce::jlimit (0, static_cast<int> (list.size()) - 1, index))];
    return n.bars ? n.length * beatsPerBar : n.length;
}

/** A note length in seconds at a tempo, with bars as long as the time signature makes them. */
inline double noteSeconds (int index, double bpm, double beatsPerBar = 4)
{
    return noteBeats (index, beatsPerBar) * 60.0 / std::max (1.0, bpm);
}

/** The older list of divisions some plugins keep for their saved settings (Sextet's delay and
    LFOs, Echo's first "Division"): names only, their lengths from noteValues(), with "2/1" for
    two bars. */
struct Division
{
    const char* name;
    float beats;
};

inline const std::vector<Division>& divisions()
{
    static const auto list = []
    {
        std::vector<Division> l;

        for (const auto* name : { "1/32", "1/16T", "1/16", "1/16.", "1/8T", "1/8", "1/8.", "1/4T", "1/4", "1/4.", "1/2T", "1/2", "1/2.", "1/1", "2/1" })
            l.push_back ({ name, static_cast<float> (noteBeats (findNote (name))) });

        return l;
    }();

    return list;
}

inline juce::StringArray divisionNames()
{
    juce::StringArray names;
    for (auto& d : divisions()) names.add (d.name);
    return names;
}

//==============================================================================
/** The slowest tempo a song can have (the project schema's minimum). */
constexpr double slowestBpm = 20;

/** How much a delay line holds, in seconds, for times that follow the tempo: every note value up
    to a bar fits at the slowest tempo (a bar at 20 BPM is 12 s), and two bars from 24 BPM up, eight
    bars from 96 BPM up. A longer synced time is held at this; the parameters' descriptions say so.
    Buffers are prepared for it plus a little, at any sample rate. */
constexpr double maxDelaySeconds = 20;

/** A time that may follow the tempo: note value `noteIndex` (into noteValues()) at the tempo and
    bar length where the block plays, or, for -1, `freeSeconds`; held at most at `longest`. */
inline double syncedSeconds (int noteIndex, double freeSeconds, double bpm, double beatsPerBar, double longest = maxDelaySeconds)
{
    const auto seconds = noteIndex >= 0 ? noteSeconds (noteIndex, bpm, beatsPerBar) : freeSeconds;
    return std::min (longest, std::max (0.0, seconds));
}


/** A bell (peaking) filter, the classic biquad: boost or cut around a frequency. */
struct Bell
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void set (double sampleRate, float hz, float gainDb, float q = 0.9f)
    {
        const auto a = std::pow (10.0, gainDb / 40.0);
        const auto w = twoPi * juce::jlimit (20.0, sampleRate * 0.45, static_cast<double> (hz)) / sampleRate;
        const auto alpha = std::sin (w) / (2.0 * std::max (0.1f, q));
        const auto a0 = 1 + alpha / a;
        b0 = static_cast<float> ((1 + alpha * a) / a0);
        b1 = static_cast<float> (-2 * std::cos (w) / a0);
        b2 = static_cast<float> ((1 - alpha * a) / a0);
        a1 = b1;
        a2 = static_cast<float> ((1 - alpha / a) / a0);
    }

    float process (float x)
    {
        const auto y = b0 * x + z1;
        z1 = flush (b1 * x - a1 * y + z2);
        z2 = flush (b2 * x - a2 * y);
        return y;
    }

    void reset()    { z1 = z2 = 0; }
};

/** A pitch shifter of two read heads sweeping through a short delay, each faded in and out so
    one is always in the middle of its sweep. A ratio of 2 is an octave up, 0.5 an octave down,
    and -1 plays the sound backwards in windows of the window's length (reverse). */
struct PitchShifter
{
    DelayLine line;
    double phase = 0;
    float window = 2048;

    void prepare (int maxWindowSamples)     { line.prepare (maxWindowSamples + 8); phase = 0; }
    void setWindow (float samples)          { window = juce::jlimit (16.0f, static_cast<float> (line.size() - 8), samples); }
    void clear()                            { line.clear(); phase = 0; }

    float process (float x, float ratio)
    {
        line.push (x);
        phase = wrap (phase + (1.0 - ratio) / window);
        const auto other = wrap (phase + 0.5);
        const auto g1 = static_cast<float> (std::sin (juce::MathConstants<double>::pi * phase));
        const auto g2 = static_cast<float> (std::sin (juce::MathConstants<double>::pi * other));
        return line.read (static_cast<float> (phase) * window + 1) * g1 + line.read (static_cast<float> (other) * window + 1) * g2;
    }
};

//==============================================================================
// Modulation: what the phasers and flangers (and anything else that sweeps) are built from.

/** An LFO's shapes, by index (saved songs keep it, so the list only grows at its end):
    0 sine, 1 triangle, 2 saw up, 3 square, 4 sample and hold, 5 smooth random, 6 saw down,
    7 exponential up (slow, then fast), 8 exponential down, 9 lamp (fast up, slow down, as a
    lamp and photocell lag). A triangle driving a sweep in octaves is the classic phaser's
    "triangle in octaves". */
inline const std::vector<const char*>& lfoShapeNames()
{
    static const std::vector<const char*> names { "sine", "triangle", "saw up", "square", "sample and hold", "smooth random",
                                                  "saw down", "exponential up", "exponential down", "lamp" };
    return names;
}

/** A value from -1 to 1 for a whole number, the same on every run: the random shapes' steps, so
    a locked random sweep plays the same in every render. */
inline float hashed (int64_t n)
{
    auto x = static_cast<uint64_t> (n) * 0x9E3779B97F4A7C15ull;
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27; x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return static_cast<float> (static_cast<double> (x >> 11) / static_cast<double> (1ull << 53) * 2.0 - 1.0);
}

/** An LFO's value (-1 to 1) at a phase (0-1) in cycle number `cycle` (the random shapes step
    with it). Every shape stays within -1 to 1. */
inline float lfoShape (int shape, double phase, int64_t cycle)
{
    const auto t = wrap (phase);
    constexpr double k = 4.0;
    const auto expo = [&] (double u) { return (std::exp (k * u) - 1) / (std::exp (k) - 1); };

    switch (shape)
    {
        case 1:  return static_cast<float> (t < 0.5 ? 4 * t - 1 : 3 - 4 * t);
        case 2:  return static_cast<float> (2 * t - 1);
        case 3:  return t < 0.5 ? 1.0f : -1.0f;
        case 4:  return hashed (cycle);
        case 5:  { const auto u = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t);
                   return static_cast<float> (hashed (cycle) + (hashed (cycle + 1) - hashed (cycle)) * u); }
        case 6:  return static_cast<float> (1 - 2 * t);
        case 7:  return static_cast<float> (2 * expo (t) - 1);
        case 8:  return static_cast<float> (2 * expo (1 - t) - 1);
        case 9:
        {
            // Up over the first fifth, then a slow fall, as a lamp's light lingers in a photocell.
            constexpr double rise = 0.2;
            const auto u = t < rise ? std::sin (juce::MathConstants<double>::halfPi * t / rise)
                                    : (std::exp (-k * (t - rise) / (1 - rise)) - std::exp (-k)) / (1 - std::exp (-k));
            return static_cast<float> (2 * u - 1);
        }
        default: return static_cast<float> (std::sin (twoPi * t));
    }
}

/** -1 to 1 into 0 to 1, for sweeps that only go one way from where they start. */
inline float unipolar (float bipolar)   { return 0.5f * (bipolar + 1); }

/** Where the song is at the start of a block, for anything that moves with it. */
struct SongPosition
{
    double beats = 0;           // quarter notes from the song's start
    double bpm = 120;           // the tempo there
    double beatsPerBar = 4;
    bool playing = false;
};

/** Where the host's play head says this block plays: the tempo there (120 if it gives none), the
    bar's length in quarter notes and, while playing, the position. GrooveKit's plugins read it
    every block, so their synced times follow the song's tempo and its changes. */
inline SongPosition hostPosition (juce::AudioPlayHead* head)
{
    SongPosition song;

    if (head == nullptr)
        return song;

    if (auto position = head->getPosition())
    {
        if (auto bpm = position->getBpm(); bpm && *bpm > 0)
            song.bpm = std::max (1.0, *bpm);

        if (auto signature = position->getTimeSignature(); signature && signature->denominator > 0)
            song.beatsPerBar = signature->numerator * 4.0 / signature->denominator;

        if (auto ppq = position->getPpqPosition(); ppq && position->getIsPlaying())
        {
            song.beats = *ppq;
            song.playing = true;
        }
    }

    return song;
}

/** A delay time in samples that follows its target: straight to it when the delay starts (or
    playback starts or jumps), so the first repeat is on time, and gliding there over a few tens
    of milliseconds when it changes, like a tape machine's heads, so it doesn't click. */
struct DelayTime
{
    double current = 0, target = 0, coefficient = 0.001;
    bool fresh = true;

    void prepare (double sampleRate, double glideMs = 80)  { coefficient = 1 - std::exp (-1000.0 / (glideMs * sampleRate)); fresh = true; }
    void reset()                                            { fresh = true; }

    /** Once a block: where it should be; jump to go there at once. */
    void set (double samples, bool jump = false)
    {
        target = samples;

        if (fresh || jump)
            current = samples;

        fresh = false;
    }

    /** In doubles, so it arrives: a float would stop short of a long time by a fraction of a sample. */
    float next()
    {
        current += coefficient * (target - current);

        if (std::abs (target - current) < 1.0e-4)
            current = target;

        return static_cast<float> (current);
    }
};

/** The phase (0-1) a cycle of cycleBeats is at, at a position in beats, plus an offset in
    cycles: the same at the same point of the song on every playback, loop and render. */
inline double lockedPhase (double beats, double cycleBeats, double offset = 0)
{
    return wrap (beats / std::max (1.0e-6, cycleBeats) + offset);
}

/** An LFO's phase that runs on its own while the song stands, and is locked to the song while it
    plays: each block it is told where it should be (see lockedPhase), and when that is more than
    a hair from where it is (playback starting, a seek, a loop, a new division) it glides there
    over a few milliseconds instead of jumping, so the sweep doesn't click. */
struct LockedPhase
{
    double phase = 0, increment = 0, offset = 0, step = 0;
    int64_t cycle = 0;
    int remaining = 0, glideSamples = 480;

    void prepare (double sampleRate, double glideMs = 15)   { glideSamples = std::max (1, static_cast<int> (glideMs * 0.001 * sampleRate)); }
    void reset (double startPhase = 0)                       { phase = wrap (startPhase); cycle = 0; offset = step = 0; remaining = 0; }

    /** Once per block: how far it moves each sample (cycles), and, while the song plays, where the
        song says it is now (in cycles since the song's start, so the random shapes step on the
        same cycles every time); nothing to run free. */
    void begin (double cyclesPerSample, std::optional<double> songCycles)
    {
        increment = cyclesPerSample;

        if (! songCycles)
            return;

        const auto target = wrap (*songCycles);
        auto diff = wrap (phase + offset) - target;
        diff -= std::round (diff);
        phase = target;
        cycle = static_cast<int64_t> (std::floor (*songCycles));

        if (std::abs (diff) < 1.0e-3)
        {
            offset = 0;
            remaining = 0;
            return;
        }

        offset = diff;

        if (remaining == 0)
            remaining = glideSamples;

        step = offset / remaining;
    }

    /** The phase now (0-1), then a sample on. */
    double next()
    {
        const auto out = wrap (phase + offset);
        phase += increment;

        if (phase >= 1)         { phase -= std::floor (phase); ++cycle; }
        else if (phase < 0)     { phase -= std::floor (phase); --cycle; }

        if (remaining > 0 && --remaining == 0)
            offset = 0;
        else if (remaining > 0)
            offset -= step;

        return out;
    }

    double current() const      { return wrap (phase + offset); }
};

//==============================================================================
/** The gain a trapezoidal (TPT) filter stage takes for a corner frequency: tan(pi f / fs). */
inline float tptGain (double sampleRate, double hz)
{
    return static_cast<float> (std::tan (juce::MathConstants<double>::pi * juce::jlimit (1.0, sampleRate * 0.49, hz) / sampleRate));
}

/** A first-order all-pass, trapezoidal (topology-preserving), so its corner can move every sample
    without zipper noise: every frequency passes at the same level, shifted from 0 (lows) through
    -90 degrees at the corner to -180 (Nyquist). A phaser's stage. */
struct AllpassStage
{
    float s = 0;

    float process (float x, float g)
    {
        const auto v = (x - s) * g / (1 + g);
        const auto low = v + s;
        s = flush (low + v);
        return 2 * low - x;
    }

    void reset()    { s = 0; }
};

/** A second-order all-pass (a trapezoidal state-variable filter's all-pass output): -180 degrees at
    its centre, reached faster the higher q is, so it puts one notch of its own width in a phaser. */
struct AllpassStage2
{
    float ic1 = 0, ic2 = 0;

    float process (float x, float g, float q)
    {
        const auto k = 1 / std::max (0.05f, q);
        const auto a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const auto v3 = x - ic2;
        const auto v1 = a1 * ic1 + a2 * v3;
        const auto v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flush (2 * v1 - ic1);
        ic2 = flush (2 * v2 - ic2);
        return x - 2 * k * v1;
    }

    void reset()    { ic1 = ic2 = 0; }
};

/** A cascade of first-order all-passes: N stages give N/2 notches when added to the input.
    `spread` (octaves between the lowest and highest stage's corner) spaces the notches unevenly;
    0 puts every stage on one corner, as the classic phasers do. */
template <int maxStages>
struct AllpassCascade
{
    std::array<AllpassStage, maxStages> stages {};

    float process (float x, int count, float g)
    {
        for (int i = 0; i < std::min (count, maxStages); ++i)
            x = stages[static_cast<size_t> (i)].process (x, g);

        return x;
    }

    /** With a gain per stage (from tptGain at each stage's corner). */
    float process (float x, int count, const float* gains)
    {
        for (int i = 0; i < std::min (count, maxStages); ++i)
            x = stages[static_cast<size_t> (i)].process (x, gains[i]);

        return x;
    }

    /** The stages' corners for a centre and a spread in octaves, lowest first. */
    static void corners (float centreHz, float spreadOctaves, int count, float* out)
    {
        for (int i = 0; i < count; ++i)
            out[i] = centreHz * std::exp2 (count > 1 ? spreadOctaves * (static_cast<float> (i) / static_cast<float> (count - 1) - 0.5f) : 0.0f);
    }

    void reset()    { for (auto& s : stages) s.reset(); }
};

//==============================================================================
/** An envelope follower with its own attack and release (release also from a division, as
    seconds the caller works out), for sweeps that open with the playing. */
struct EnvelopeFollower
{
    float value = 0, attackCoefficient = 0, releaseCoefficient = 0;

    void set (double sampleRate, float attackMs, float releaseMs)
    {
        attackCoefficient = static_cast<float> (std::exp (-1000.0 / (std::max (0.01f, attackMs) * sampleRate)));
        releaseCoefficient = static_cast<float> (std::exp (-1000.0 / (std::max (0.01f, releaseMs) * sampleRate)));
    }

    float process (float x)
    {
        const auto level = std::abs (x);
        const auto c = level > value ? attackCoefficient : releaseCoefficient;
        value = flush (c * value + (1 - c) * level);
        return value;
    }

    void reset()    { value = 0; }
};

/** A trigger for an envelope: fires once when a level goes over the threshold, and again only
    after it has fallen to half of it. */
struct LevelTrigger
{
    bool armed = true;

    bool process (float level, float threshold)
    {
        if (armed && level > threshold)     { armed = false; return true; }
        if (! armed && level < 0.5f * threshold)  armed = true;
        return false;
    }
};

/** A step modulator: up to 16 values (-1 to 1) played one per step, locked like an LFO (the
    phase runs once through all the steps), with glide into the next step and swing (every second
    step starts late, at 1 up to a triplet feel). */
struct StepSequence
{
    std::array<float, 16> values {};
    int count = 8;
    float glide = 0;    // the share of a step spent moving to the next (0-1)
    float swing = 0;    // 0 straight, 1 a triplet feel

    /** The value at a phase (0-1) through the whole sequence. */
    float at (double phase) const
    {
        const auto n = juce::jlimit (1, 16, count);
        const auto position = wrap (phase) * n;
        auto index = static_cast<int> (std::floor (position));
        auto within = static_cast<float> (position - index);

        // In each pair of steps the second starts later, by up to a third of a step; a last
        // step without a partner stays straight.
        const auto late = juce::jlimit (0.0f, 1.0f, swing) / 3.0f;
        const auto pairStart = index - index % 2;

        if (late > 0 && pairStart + 1 < n)
        {
            const auto p = static_cast<float> (index - pairStart) + within;
            index = p < 1 + late ? pairStart : pairStart + 1;
            within = p < 1 + late ? p / (1 + late) : (p - 1 - late) / (1 - late);
        }

        const auto current = values[static_cast<size_t> (index % n)];
        const auto nextValue = values[static_cast<size_t> ((index + 1) % n)];
        const auto g = juce::jlimit (0.0f, 1.0f, glide);

        if (g <= 0 || within < 1 - g)
            return current;

        return lerp (current, nextValue, (within - (1 - g)) / g);
    }
};

} // namespace gkp::dsp
