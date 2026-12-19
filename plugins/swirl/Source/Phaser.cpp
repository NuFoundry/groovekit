#include "Phaser.h"

namespace swirl
{

using gkp::dsp::hashed;
using gkp::dsp::tptGain;

float sweepFrequency (float centreHz, float octaves, double sampleRate)
{
    const auto top = static_cast<float> (std::min (20000.0, sampleRate * 0.45));
    return juce::jlimit (20.0f, top, centreHz * std::exp2 (juce::jlimit (-16.0f, 16.0f, octaves)));
}

void Channel::prepare (double rate)
{
    sampleRate = rate;
    band.prepare (rate);
    tone.set (rate, 1000);

    for (auto* s : { &feedback, &mix, &gain, &drive })
        s->prepare (rate, 20);

    fadeLength = std::max (1, static_cast<int> (0.02 * rate));
    reset();
}

void Channel::reset()
{
    for (auto& s : a) s.reset();
    for (auto& s : b) s.reset();
    for (auto& s : notchStages) s.reset();
    for (auto& s : poleStages) s.reset();

    band.prepare (sampleRate);
    tone.reset();
    feedbackSample = 0;
    fadeLeft = 0;
    primed = false;
}

void Channel::setGains (float* current, float* step, const float* target, int count, int samples, bool snap, bool wraps)
{
    for (int i = 0; i < count; ++i)
    {
        // An endless notch wrapping from the top to the bottom (where it is silent) is taken at
        // once rather than swept through; every other move glides, however far.
        const auto far = wraps && (target[i] > current[i] * 2.2f || target[i] < current[i] * 0.45f);

        if (snap || far)
        {
            current[i] = target[i];
            step[i] = 0;
        }
        else
        {
            step[i] = (target[i] - current[i]) / static_cast<float> (samples);
        }
    }
}

void Channel::control (const Settings& s, float lfoOctaves, float modOctaves, double sawPhase, int samples)
{
    const auto snap = ! primed;
    const auto newStages = juce::jlimit (2, maxStages, s.stages - s.stages % 2);
    const auto newNotches = juce::jlimit (1, maxNotches, s.notches);

    if (snap)
    {
        mode = fromMode = s.mode;
        stages = fromStages = newStages;
        notches = fromNotches = newNotches;
    }
    else if (s.mode != mode || newStages != stages || newNotches != notches)
    {
        // Crossfade from what plays now; a mode not heard until now starts from silence.
        fromMode = mode;
        fromStages = stages;
        fromNotches = notches;

        if (s.mode != mode)
        {
            if (s.mode == notch)        for (auto& st : notchStages) st.reset();
            if (s.mode == barberpole)   for (auto& st : poleStages) st.reset();
            if (s.mode == dual)         for (auto& st : b) st.reset();
            if (s.mode != notch && s.mode != barberpole && mode != classic && mode != dual)
                for (auto& st : a) st.reset();
        }

        mode = s.mode;
        stages = newStages;
        notches = newNotches;
        fadeLeft = fadeLength;
    }

    settings = s;
    band.set (s.lowCut, s.highCut);

    const auto fb = juce::jlimit (-0.99f, 0.99f, s.feedback);
    const auto m = juce::jlimit (-1.0f, 1.0f, s.mix);
    // The notches take power away (half of it at an even mix); a little of it is made up.
    const auto madeUp = std::pow (1.0f / std::sqrt ((1 - std::abs (m)) * (1 - std::abs (m)) + m * m), 0.5f);
    made = madeUp;
    const auto out = juce::Decibels::decibelsToGain (s.outputDb);

    if (snap)
    {
        feedback.snap (fb); mix.snap (m); gain.snap (out); drive.snap (s.drive);
    }
    else
    {
        feedback.set (fb); mix.set (m); gain.set (out); drive.set (s.drive);
    }

    // The lamp lights at once and fades slowly: the sweep rises fast and falls late.
    auto octaves = lfoOctaves + modOctaves;

    if (s.character == lamp)
    {
        const auto up = octaves > lampOctaves;
        const auto seconds = up ? 0.005 : 0.08 + 0.3 * s.age;
        const auto k = static_cast<float> (1 - std::exp (-samples / (seconds * sampleRate)));
        lampOctaves = snap ? octaves : lampOctaves + k * (octaves - lampOctaves);
        octaves = lampOctaves;
    }

    const auto centre = sweepFrequency (s.frequency, octaves, sampleRate);
    currentHz = centre;

    // Each stage's corner: spread apart, and (vintage, lamp) a little uneven, as parts were.
    const auto spreadOctaves = 2.0f * juce::jlimit (-1.0f, 1.0f, s.spread);
    const auto unevenness = s.character == vintage ? 0.25f * s.age + 0.05f : s.character == lamp ? 0.3f + 0.2f * s.age : 0.0f;
    std::array<float, maxStages> target {};

    const auto chain = [&] (float centreHz, float* current, float* step)
    {
        const auto count = maxStages;

        for (int i = 0; i < count; ++i)
        {
            const auto n = std::max (stages, fromStages);
            const auto position = n > 1 ? static_cast<float> (std::min (i, n - 1)) / static_cast<float> (n - 1) - 0.5f : 0.0f;
            const auto corner = centreHz * std::exp2 (spreadOctaves * position + unevenness * hashed (i + 17));
            target[static_cast<size_t> (i)] = tptGain (sampleRate, corner);
        }

        setGains (current, step, target.data(), count, samples, snap, false);
    };

    chain (centre, gainA.data(), stepA.data());

    if (mode == dual || fromMode == dual)
    {
        const auto ratio = s.depth > 0.01f ? s.depthB / s.depth : 0.0f;
        chain (sweepFrequency (s.frequency * 1.5f, lfoOctaves * ratio + modOctaves, sampleRate), gainB.data(), stepB.data());
    }

    // Notch filters: one per notch, (1 + spread) octaves apart around the centre.
    q = 0.4f + (1 - juce::jlimit (0.0f, 1.0f, s.width)) * 4.0f;
    std::array<float, maxNotches> notchTarget {}, depthTarget {};

    if (mode == notch || fromMode == notch)
    {
        const auto n = std::max (notches, fromNotches);
        const auto spacing = 1.0f + juce::jlimit (-1.0f, 1.0f, s.spread) * 0.9f;

        for (int k = 0; k < maxNotches; ++k)
            notchTarget[static_cast<size_t> (k)] = tptGain (sampleRate, sweepFrequency (centre, spacing * (static_cast<float> (std::min (k, n - 1)) - 0.5f * static_cast<float> (n - 1)), sampleRate));

        setGains (gainN.data(), stepN.data(), notchTarget.data(), maxNotches, samples, snap, false);
    }

    // The endless sweep: notches spread evenly in octaves over the depth, all rising (or falling)
    // with the saw, each faded in at the bottom and out at the top under a fixed bell.
    if (mode == barberpole || fromMode == barberpole)
    {
        const auto n = std::max (notches, fromNotches);
        const auto span = std::max (1.0f, s.depth);
        const auto bottom = s.frequency * std::exp2 (-0.5f * span + modOctaves);
        const auto saw = static_cast<float> (s.down ? 1 - gkp::dsp::wrap (sawPhase) : gkp::dsp::wrap (sawPhase));

        for (int k = 0; k < maxNotches; ++k)
        {
            const auto p = std::fmod (static_cast<float> (k) + saw, static_cast<float> (n));
            const auto i = static_cast<size_t> (k);
            notchTarget[i] = tptGain (sampleRate, sweepFrequency (bottom, p * span / static_cast<float> (n), sampleRate));
            const auto bell = std::sin (juce::MathConstants<float>::pi * p / static_cast<float> (n));
            depthTarget[i] = k < n ? bell * bell : 0.0f;
        }

        for (int k = 0; k < maxNotches; ++k)
        {
            const auto i = static_cast<size_t> (k);
            stepDepth[i] = snap ? 0.0f : (depthTarget[i] - depthN[i]) / static_cast<float> (samples);
            if (snap) depthN[i] = depthTarget[i];
        }

        setGains (gainP.data(), stepP.data(), notchTarget.data(), maxNotches, samples, snap, true);
    }

    primed = true;
}

float Channel::process (float x)
{
    float rest = 0;
    const auto input = band.process (x, rest);
    const auto fb = feedback.next(), m = mix.next(), outGain = gain.next(), dr = drive.next();

    auto in = input + fb * feedbackSample;

    if (settings.character != clean)
    {
        // Soft stages: the operational amplifiers round the loudest peaks a little.
        in = gkp::mod::loopClip (in, 0.3f * settings.age);
    }

    const auto usesA = [] (int md) { return md == classic || md == dual; };
    const auto fading = fadeLeft > 0;

    // Each chain runs once, every stage's output kept, so the old and new sounds (a changed stage
    // count or mode) can both be heard during the crossfade.
    if (usesA (mode) || (fading && usesA (fromMode)))
    {
        const auto n = std::max (usesA (mode) ? stages : 0, fading && usesA (fromMode) ? fromStages : 0);
        auto v = in;

        for (int i = 0; i < n; ++i)
        {
            const auto si = static_cast<size_t> (i);
            gainA[si] += stepA[si];
            v = a[si].process (v, gainA[si]);
            outA[si] = v;
        }
    }

    if (mode == dual || (fading && fromMode == dual))
    {
        const auto n = mode == dual ? stages : fromStages;
        auto v = settings.parallel ? in : outA[static_cast<size_t> (n - 1)];

        for (int i = 0; i < std::max (n, fading && fromMode == dual ? fromStages : 0); ++i)
        {
            const auto si = static_cast<size_t> (i);
            gainB[si] += stepB[si];
            v = b[si].process (v, gainB[si]);
            outB[si] = v;
        }
    }

    if (mode == notch || (fading && fromMode == notch))
    {
        auto v = in;

        for (int k = 0; k < std::max (mode == notch ? notches : 0, fading && fromMode == notch ? fromNotches : 0); ++k)
        {
            const auto i = static_cast<size_t> (k);
            gainN[i] += stepN[i];
            v = notchStages[i].process (v, gainN[i], q);
            outN[i] = v;
        }
    }

    if (mode == barberpole || (fading && fromMode == barberpole))
    {
        auto v = in;

        for (int k = 0; k < std::max (mode == barberpole ? notches : 0, fading && fromMode == barberpole ? fromNotches : 0); ++k)
        {
            const auto i = static_cast<size_t> (k);
            gainP[i] += stepP[i];
            depthN[i] += stepDepth[i];
            // A notch as deep as its depth: half of it through an all-pass, which cancels at its centre.
            v += 0.5f * depthN[i] * (poleStages[i].process (v, gainP[i], q) - v);
            outP[i] = v;
        }
    }

    const auto wetOf = [&] (int md, int count, int notchCount)
    {
        switch (md)
        {
            case notch:         return outN[static_cast<size_t> (notchCount - 1)];
            case dual:          return settings.parallel ? 0.5f * (outA[static_cast<size_t> (count - 1)] + outB[static_cast<size_t> (count - 1)])
                                                         : outB[static_cast<size_t> (count - 1)];
            // Wet such that an even mix gives the notched sound itself.
            case barberpole:    return 2.0f * outP[static_cast<size_t> (notchCount - 1)] - in;
            default:            return outA[static_cast<size_t> (count - 1)];
        }
    };

    auto w = wetOf (mode, stages, notches);

    if (fading)
    {
        const auto t = 1.0f - static_cast<float> (fadeLeft) / static_cast<float> (fadeLength);
        w = gkp::dsp::lerp (wetOf (fromMode, fromStages, fromNotches), w, t);

        if (--fadeLeft == 0)
        {
            fromMode = mode;
            fromStages = stages;
            fromNotches = notches;
        }
    }

    // The loop: tone (towards a low- or high-pass, never louder) and the clip that drive pushes.
    const auto lp = tone.lowpass (w);
    const auto t = settings.feedbackTone;
    auto loop = t < 0 ? gkp::dsp::lerp (w, lp, -t) : gkp::dsp::lerp (w, w - lp, t);
    feedbackSample = gkp::dsp::flush (gkp::mod::loopClip (loop, dr));

    const auto out = (1 - std::abs (m)) * input + m * w;
    // The output gain on everything; the make-up only on the band the notches take from.
    return (rest + out * made) * outGain;
}

void Phaser::prepare (double sampleRate)
{
    for (auto& c : channels)
        c.prepare (sampleRate);
}

void Phaser::reset()
{
    for (auto& c : channels)
        c.reset();
}

void Phaser::control (const Settings& s, std::array<float, 2> lfoOctaves, float modOctaves, std::array<double, 2> phases, bool newMidSide, int samples)
{
    if (newMidSide != midSide)
        reset();

    midSide = newMidSide;
    channels[0].control (s, lfoOctaves[0], modOctaves, phases[0], samples);

    if (! midSide)
        channels[1].control (s, lfoOctaves[1], modOctaves, phases[1], samples);
}

void Phaser::process (float& left, float& right)
{
    if (midSide)
    {
        const auto mid = 0.5f * (left + right);
        const auto side = channels[0].process (0.5f * (left - right));
        left = mid + side;
        right = mid - side;
        return;
    }

    left = channels[0].process (left);
    right = channels[1].process (right);
}

} // namespace swirl
