#include "Flanger.h"

namespace reel
{

namespace
{
    /** A sixth-order (6-point Lagrange) read of the line, delaySamples ago: far cleaner than the
        cubic at a fast-moving read of high notes (the deep, fast sweeps), where the cubic's error
        turns into tones below the note. Near the newest samples, the cubic. */
    float readSmooth (const gkp::dsp::DelayLine& line, float delaySamples)
    {
        if (delaySamples < 3.0f)
            return line.readCubic (delaySamples);

        const auto d = std::min (delaySamples, static_cast<float> (line.size() - 4));
        const auto whole = static_cast<int> (d);
        const auto x = d - static_cast<float> (whole) + 2.0f;
        float out = 0;

        for (int k = 0; k < 6; ++k)
        {
            float w = 1;

            for (int j = 0; j < 6; ++j)
                if (j != k)
                    w *= (x - static_cast<float> (j)) / static_cast<float> (k - j);

            out += w * line.at (whole - 2 + k);
        }

        return out;
    }
}

float noteDelayMs (int midiNote)
{
    return static_cast<float> (1000.0 / gkp::dsp::noteHz (midiNote));
}

float sweepDelayMs (const Settings& s, float baseMs, float unit, float octaves)
{
    const auto u = juce::jlimit (0.0f, 1.0f, unit);
    const auto swept = juce::jlimit (0.01f, maxDelayMs, baseMs * std::exp2 (juce::jlimit (-12.0f, 12.0f, u * s.depth + octaves)));

    if (s.mode != throughZero)
        return swept;

    // From ahead of the dry (by pastZero of the headroom) at the bottom of the sweep, through
    // zero, up to where the classic sweep goes.
    const auto ahead = juce::jlimit (0.0f, 1.0f, s.pastZero) * static_cast<float> (headroomMs);
    return std::max (-static_cast<float> (headroomMs), swept - (baseMs + ahead) * (1 - u));
}

void Channel::prepare (double rate)
{
    sampleRate = rate;
    headroom = std::max (1, static_cast<int> (std::round (headroomMs * 0.001 * rate)));
    line.prepare (static_cast<int> ((maxDelayMs * 1.1 + headroomMs + 2) * 0.001 * rate) + 8);
    dry.prepare (headroom + 8);
    wetBand.prepare (rate);
    dryBand.prepare (rate);

    for (auto* s : { &feedback, &mix, &gain, &drive })
        s->prepare (rate, 20);

    reset();
}

void Channel::reset()
{
    line.prepare (line.size());
    dry.prepare (dry.size());
    wetBand.prepare (sampleRate);
    dryBand.prepare (sampleRate);

    for (auto* f : { &fbLow, &fbHigh, &colour1, &colour2, &loopColour })
        f->reset();

    loop = level = 0;
    bouncePhase = 0;
    primed = false;
}

void Channel::control (const Settings& s, float unit, float modOctaves, double sawPhase, int samples)
{
    const auto snap = ! primed;
    settings = s;

    wetBand.set (s.lowCut, s.highCut);
    dryBand.set (s.lowCut, s.highCut);
    fbLow.set (sampleRate, s.feedbackLowCut);
    fbHigh.set (sampleRate, std::min (s.feedbackHighCut, static_cast<float> (sampleRate * 0.45)));

    // The tape loses its highs as it ages; the bucket brigade is band-limited, more so with age.
    const auto colourHz = s.character == tape ? 16000.0f - 8000.0f * s.age : s.character == bbd ? 9000.0f - 5000.0f * s.age : 20000.0f;
    colour1.set (sampleRate, std::min (colourHz, static_cast<float> (sampleRate * 0.45)));
    colour2.set (sampleRate, std::min (colourHz, static_cast<float> (sampleRate * 0.45)));
    loopColour.set (sampleRate, std::min (colourHz, static_cast<float> (sampleRate * 0.45)));

    const auto m = juce::jlimit (-1.0f, 1.0f, s.mix);
    const auto madeUp = std::pow (1.0f / std::sqrt ((1 - std::abs (m)) * (1 - std::abs (m)) + m * m), 0.5f);
    made = madeUp;
    const auto out = juce::Decibels::decibelsToGain (s.outputDb);
    const auto fb = juce::jlimit (-0.99f, 0.99f, s.feedback);

    if (snap) { feedback.snap (fb); mix.snap (m); gain.snap (out); drive.snap (s.drive); }
    else      { feedback.set (fb); mix.set (m); gain.set (out); drive.set (s.drive); }

    // The manual delay (or the note's) glides to where it's set.
    const auto target = s.delayNote > 0 ? noteDelayMs (s.delayNote) : juce::jlimit (0.05f, 20.0f, s.delayMs);
    const auto k = snap || s.glideMs <= 0 ? 1.0f : static_cast<float> (1 - std::exp (-samples / (s.glideMs * 0.001 * sampleRate)));
    baseMs += k * (target - baseMs);

    // Tape bounce: a slow, uneven wobble of the reel on the sweep.
    auto wobble = 1.0f;

    if (s.bounce > 0)
    {
        bouncePhase += samples * 0.7 / sampleRate;
        const auto p = juce::MathConstants<double>::twoPi * bouncePhase;
        wobble = 1.0f + s.bounce * 0.05f * static_cast<float> (std::sin (p + 0.6 * std::sin (0.33 * p)));
    }

    std::array<float, 2> targetMs {}, targetFade { 1, 0 };

    if (s.mode == barberpole)
    {
        // Two delays half a cycle apart, each swept from long to short (the comb rising) and
        // faded out as it wraps: sin^2 + cos^2 keeps the sum's level steady.
        for (size_t i = 0; i < 2; ++i)
        {
            const auto phase = gkp::dsp::wrap (sawPhase + 0.5 * static_cast<double> (i));
            const auto along = static_cast<float> (s.down ? phase : 1 - phase);
            targetMs[i] = juce::jlimit (0.01f, maxDelayMs, baseMs * std::exp2 (along * s.depth + modOctaves)) * wobble;
            const auto bell = static_cast<float> (std::sin (juce::MathConstants<double>::pi * phase));
            targetFade[i] = bell * bell;
        }
    }
    else
    {
        targetMs[0] = sweepDelayMs (s, baseMs, unit, modOctaves) * wobble;
        targetMs[1] = targetMs[0];
    }

    currentMs = targetMs[0];

    for (size_t i = 0; i < 2; ++i)
    {
        // The wet's delay against the dry, in samples: down to the whole headroom ahead of it.
        const auto d = std::max (-static_cast<float> (headroom), static_cast<float> (targetMs[i] * 0.001 * sampleRate));
        const auto jump = std::abs (d - delay[i]) > 0.25f * static_cast<float> (sampleRate) * 0.001f * maxDelayMs;

        if (snap || jump)
        {
            delay[i] = d;
            delayStep[i] = 0;
        }
        else
        {
            delayStep[i] = (d - delay[i]) / static_cast<float> (samples);
        }

        if (snap) { fade[i] = targetFade[i]; fadeStep[i] = 0; }
        else      fadeStep[i] = (targetFade[i] - fade[i]) / static_cast<float> (samples);
    }

    primed = true;
}

float Channel::process (float x)
{
    // The dry path, held back by the headroom: its band and what stays out of the effect.
    dry.push (x);
    float restLate = 0;
    const auto dryLate = dryBand.process (dry.at (1 + headroom), restLate);

    float restNow = 0;
    const auto in = wetBand.process (x, restNow);
    const auto fb = feedback.next(), m = mix.next(), outGain = gain.next(), dr = drive.next();
    const auto taps = settings.mode == barberpole ? 2u : 1u;

    // The loop is as long as the wet's delay against the dry (never under a sample), so its
    // resonances sit where the comb's notches say, in every mode.
    float back = 0;

    for (size_t i = 0; i < taps; ++i)
    {
        delay[i] += delayStep[i];
        fade[i] += fadeStep[i];
        const auto tap = readSmooth (line, std::max (1.0f, std::abs (delay[i])));
        back += taps == 2 ? fade[i] * tap : tap;
    }

    // Low and high cut, the tape's or the brigade's darkening, then a soft clip that drive (and
    // the tape) push harder.
    auto y = settings.feedbackHighCut < 19999.0f ? fbHigh.lowpass (back) : back;
    y -= fbLow.lowpass (y) * (settings.feedbackLowCut > 20.5f ? 1.0f : 0.0f);

    if (settings.character != clean)
        y = loopColour.lowpass (y);

    loop = gkp::dsp::flush (gkp::mod::loopClip (y, std::min (1.0f, dr + (settings.character == tape ? 0.5f * settings.age : 0.0f))));
    line.push (gkp::dsp::flush (in + fb * loop));

    float w = 0;

    for (size_t i = 0; i < taps; ++i)
    {
        const auto tap = readSmooth (line, 1.0f + static_cast<float> (headroom) + delay[i]);
        w += taps == 2 ? fade[i] * tap : tap;
    }

    if (settings.character != clean)
    {
        w = colour2.lowpass (colour1.lowpass (w));

        if (settings.character == bbd)
        {
            // Clock noise under the sound, breathing with it as the compander's would.
            noise = noise * 1664525u + 1013904223u;
            const auto n = static_cast<float> (noise >> 8) / 8388608.0f - 1.0f;
            level += 0.001f * (std::abs (w) - level);
            w += n * (0.0003f + 0.003f * settings.age) * (0.2f + 4.0f * level);
        }
    }

    const auto out = (1 - std::abs (m)) * dryLate + m * w;
    return (restLate + out * made) * outGain;
}

void Flanger::prepare (double sampleRate)
{
    for (auto& c : channels)
        c.prepare (sampleRate);
}

void Flanger::reset()
{
    for (auto& c : channels)
        c.reset();
}

void Flanger::control (const Settings& s, std::array<float, 2> units, float modOctaves, std::array<double, 2> phases, bool newMidSide, int samples)
{
    if (newMidSide != midSide)
        reset();

    midSide = newMidSide;
    channels[0].control (s, units[0], modOctaves, phases[0], samples);
    // In mid/side the second channel carries the mid, held back as the dry is but not flanged.
    auto mid = s;
    mid.mix = 0;
    channels[1].control (midSide ? mid : s, midSide ? units[0] : units[1], modOctaves, phases[midSide ? 0 : 1], samples);
}

void Flanger::process (float& left, float& right)
{
    if (midSide)
    {
        // The sides flange; the mid passes held back (the second channel, at mix 0).
        const auto side = channels[0].process (0.5f * (left - right));
        const auto mid = channels[1].process (0.5f * (left + right));
        left = mid + side;
        right = mid - side;
        return;
    }

    left = channels[0].process (left);
    right = channels[1].process (right);
}

} // namespace reel
