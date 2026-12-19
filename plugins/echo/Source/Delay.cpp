#include "Delay.h"

namespace echo
{

using namespace gkp::dsp;

namespace
{
    constexpr float diffuserMs[2] { 5.3f, 7.9f };
    constexpr float crossfadeMs = 50;

    /** The loop's limiter: untouched below half scale, then bending smoothly towards full
        scale, so feedback over 100% sings instead of running away, and stays under 0 dBFS. */
    float soften (float x)
    {
        const auto a = std::abs (x);
        return a <= 0.5f ? x : std::copysign (0.5f + 0.5f * std::tanh ((a - 0.5f) * 2), x);
    }
}

void Delay::prepare (double rate)
{
    sampleRate = rate;

    for (int c = 0; c < 2; ++c)
    {
        lines[c].prepare (static_cast<int> (rate * (maxSeconds + 0.1)));
        times[c].prepare (rate, 80);
        times[c].snap (static_cast<float> (s.timeSeconds * rate));
        lowCut[c].set (rate, s.lowCut);
        highCut[c].set (rate, s.highCut);
        shifters[c].prepare (static_cast<int> (0.2 * rate));
        shifters[c].setWindow (static_cast<float> (0.06 * rate));
        reversers[c].prepare (static_cast<int> (2 * maxReverseSeconds * rate));

        // Room for the smear at its largest (twice the lengths it always had).
        for (size_t i = 0; i < 2; ++i)
        {
            auto& a = diffusers[c][i];
            a.prepare (static_cast<int> (diffuserMs[i] * (1 + c * 0.13f) * 2.0f * 0.001f * rate) + 2, 0.4f);
            a.length = static_cast<int> (diffuserMs[i] * (1 + c * 0.13f) * 0.001f * rate);
        }
    }

    fresh = true;
    tapSpacing.prepare (rate, 80);
    tapSpacing.snap (static_cast<float> (s.tapSeconds * rate));
    fadeStep = static_cast<float> (1000.0 / (crossfadeMs * rate));
    gateCoefficient = static_cast<float> (1 - std::exp (-1000.0 / (5 * rate)));
    mixSmoothed.prepare (rate, 30);
    mixSmoothed.snap (s.mix);
    follower.prepare (rate, 5, 200);
    duckFollower.prepare (rate, 5, s.duckRelease * 1000);
    gateFollower.prepare (rate, 1, 60);
    reset();
}

void Delay::reset()
{
    for (auto& l : lines) l.clear();
    for (auto& side : diffusers) for (auto& a : side) a.line.clear();
    for (auto& p : shifters) p.clear();
    for (auto& p : reversers) p.clear();
    for (auto& f : tapFilters) f.reset();

    for (int c = 0; c < 2; ++c)
    {
        lowCut[c].reset(); highCut[c].reset(); tapeLoss[c].reset();
        lowRes[c].reset(); highRes[c].reset(); bells[c].reset();
        bbd[c][0].reset(); bbd[c][1].reset();
        dc[c] = {};
        held[c] = holdPhase[c] = 0;
    }

    follower.value = duckFollower.value = gateFollower.value = 0;
    gateGain = s.gate > 0 ? 0.0f : 1.0f;
}

void Delay::setSettings (const Settings& settings)
{
    s = settings;
    s.taps = juce::jlimit (0, maxTaps, s.taps);
    const auto tapMode = s.taps >= 2;
    const auto spacing = juce::jlimit (0.001f, maxSeconds / std::max (1, s.taps), s.tapSeconds);
    const auto left = juce::jlimit (0.001f, maxSeconds, tapMode ? spacing * static_cast<float> (s.taps) : s.timeSeconds);
    auto right = s.link ? (s.mode == dual || s.mode == midSide ? left * s.ratio : left) : s.rightSeconds;
    right = juce::jlimit (0.001f, maxSeconds, tapMode ? left : right);
    targets[0] = static_cast<float> (left * sampleRate);
    targets[1] = static_cast<float> (right * sampleRate);
    tapSpacing.set (static_cast<float> (spacing * sampleRate));

    for (int c = 0; c < 2; ++c)
    {
        times[c].set (targets[c]);

        // A jump, or the first block after starting: straight to the time, no glide into it.
        if (s.timeChange == 2 || fresh)
            times[c].snap (targets[c]);

        if (fresh)
        {
            fadeFrom[c] = fadeTo[c] = targets[c];
            fade[c] = 1;
        }
    }

    if (fresh)
    {
        tapSpacing.snap (static_cast<float> (spacing * sampleRate));
        mixSmoothed.snap (s.mix);
        gateGain = s.gate > 0 ? 0.0f : 1.0f;
        fresh = false;
    }

    mixSmoothed.set (s.mix);
    duckFollower.prepare (sampleRate, 5, std::max (1.0f, s.duckRelease * 1000));

    // Past 100%, or with anything in the loop that can lift it, the limiter keeps it in hand.
    limit = s.feedback > 1 || std::abs (s.pitch) > 0.01f || s.bellGain > 0.01f || s.filter == 1;

    const auto ageCut = 16000 - 12000 * s.age;
    const auto bbdCut = 9000 - 6000 * s.age;

    for (int c = 0; c < 2; ++c)
    {
        lowCut[c].set (sampleRate, s.lowCut);
        highCut[c].set (sampleRate, s.highCut);
        lowRes[c].set (sampleRate, s.lowCut, s.resonance * 0.9f);
        highRes[c].set (sampleRate, s.highCut, s.resonance * 0.9f);
        bells[c].set (sampleRate, s.bellFreq, s.bellGain);
        tapeLoss[c].set (sampleRate, ageCut);
        bbd[c][0].set (sampleRate, bbdCut, 0.1f);
        bbd[c][1].set (sampleRate, bbdCut * 1.3f, 0.1f);

        // The smear's size moves its lengths over two octaves around where they always were.
        const auto scale = std::pow (2.0f, (s.diffusionSize - 0.5f) * 2);

        for (size_t i = 0; i < 2; ++i)
        {
            auto& a = diffusers[c][i];
            a.gain = 0.6f * s.diffusion;
            a.length = juce::jlimit (1, a.line.size() - 2, static_cast<int> (diffuserMs[i] * (1 + c * 0.13f) * scale * 0.001f * sampleRate));
        }

        // Reversed in windows as long as the delay (up to four seconds).
        reversers[c].setWindow (2 * std::min (targets[c], static_cast<float> (maxReverseSeconds * sampleRate)));
    }

    for (int t = 0; t < maxTaps; ++t)
        tapFilters[static_cast<size_t> (t)].set (sampleRate, s.tapTone[static_cast<size_t> (t)]);
}

float Delay::shape (float x) const
{
    const auto drive = 1 + s.saturation * 4;

    switch (s.drive)
    {
        case 1:     // hard: clipped flat, the level kept
            return juce::jlimit (-1.0f, 1.0f, x * drive) / std::min (1.5f, drive) * (1 - 0.15f * s.saturation);
        case 2:     // tube: leaning to one side, so even harmonics come in
        {
            constexpr float bias = 0.3f;
            return (std::tanh (x * drive + bias) - std::tanh (bias)) / std::tanh (std::min (3.0f, drive)) * (1 - 0.15f * s.saturation);
        }
        case 3:     // fold: the peaks folded back in
            return std::sin (x * drive * 1.2f) / std::max (1.0f, std::min (1.6f, drive * 0.8f)) * (1 - 0.15f * s.saturation);
        default:    // soft
            return std::tanh (x * drive) / std::tanh (std::min (3.0f, drive)) * (1 - 0.15f * s.saturation);
    }
}

float Delay::colour (float x, int side)
{
    switch (s.character)
    {
        case 1:     // tape: the highs wear off, it leans and saturates, a little hiss
        {
            x = tapeLoss[side].lowpass (x);
            const auto k = 1 + s.age, bias = 0.15f * s.age;
            x = (std::tanh (k * x + bias) - std::tanh (bias)) / (k * (1 - std::tanh (bias) * std::tanh (bias)));
            return x + (noise.nextFloat() * 2 - 1) * 0.0003f * s.age;
        }
        case 2:     // analogue bucket brigade: darker, squeezed, its noise breathing with the signal
        {
            x = bbd[side][1].process (bbd[side][0].process (x, 0), 0);
            x = std::tanh (x * 1.5f) / 1.5f;
            return x + (noise.nextFloat() * 2 - 1) * (0.0002f + 0.002f * std::abs (x)) * s.age;
        }
        case 3:     // lo-fi: a lower rate and fewer bits
        {
            const auto rate = std::max (3000.0f, 24000 - 20000 * s.age);
            holdPhase[side] += rate / static_cast<float> (sampleRate);

            if (holdPhase[side] >= 1)
            {
                holdPhase[side] -= std::floor (holdPhase[side]);
                held[side] = x;
            }

            const auto steps = std::pow (2.0f, 15 - 10 * s.age);
            return std::round (held[side] * steps) / steps;
        }
        default:
            return x;
    }
}

float Delay::roundTrip (float x, int side)
{
    // What a repeat goes through on its way round: the filters, the tape, the smear.
    if (s.filter == 1)
    {
        x = lowRes[side].process (x, 1);
        x = highRes[side].process (x, 0);
    }
    else
    {
        x = lowCut[side].highpass (x);
        x = highCut[side].lowpass (x);
    }

    if (std::abs (s.bellGain) > 0.01f)
        x = bells[side].process (x);

    if (s.saturation > 0 || s.freeze)
        x = shape (x);

    if (s.diffusion > 0)
        for (auto& a : diffusers[side])
            x = a.process (x);

    x = colour (x, side);

    if (std::abs (s.pitch) > 0.01f)
        x = shifters[side].process (x, std::pow (2.0f, s.pitch / 12));

    return x;
}

float Delay::loop (float x, int side, float feedback)
{
    const auto y = roundTrip (x, side) * feedback;
    return limit ? soften (y) : y;
}

float Delay::readLine (int c, float sway)
{
    if (s.timeChange != 1)
        return lines[c].read (times[c].next() + sway);

    // Crossfade: the old time fades out as the new one fades in.
    if (fade[c] >= 1 && std::abs (targets[c] - fadeTo[c]) > 0.5f)
    {
        fadeFrom[c] = fadeTo[c];
        fadeTo[c] = targets[c];
        fade[c] = 0;
    }

    times[c].next();

    if (fade[c] >= 1)
        return lines[c].read (fadeTo[c] + sway);

    fade[c] = std::min (1.0f, fade[c] + fadeStep);
    const auto f = fade[c];
    return lines[c].read (fadeFrom[c] + sway) * std::cos (f * juce::MathConstants<float>::halfPi)
         + lines[c].read (fadeTo[c] + sway) * std::sin (f * juce::MathConstants<float>::halfPi);
}

void Delay::process (float& left, float& right)
{
    const auto dryL = left, dryR = right;
    const auto loudness = 0.5f * (std::abs (left) + std::abs (right));
    follower.process (loudness);
    const auto duckLevel = duckFollower.process (loudness);
    wowPhase = wrap (wowPhase + s.wowRate / sampleRate);
    flutterPhase = wrap (flutterPhase + 1.0 / sampleRate);
    const auto tape = s.character == 1;
    const auto wowSamples = (s.wow + (tape ? 0.15f * s.age : 0.0f)) * 6 * 0.001f * static_cast<float> (sampleRate);
    const auto flutterSamples = (s.flutter + (tape ? 0.3f * s.age : 0.0f)) * 0.4f * 0.001f * static_cast<float> (sampleRate);
    float wet[2];

    for (int c = 0; c < 2; ++c)
    {
        auto sway = static_cast<float> (std::sin (twoPi * wrap (wowPhase + c * 0.3))) * wowSamples
                  + static_cast<float> (std::sin (twoPi * wrap (wowPhase * 7.3 + c * 0.5))) * wowSamples * 0.15f;

        if (flutterSamples > 0)
            sway += (static_cast<float> (std::sin (twoPi * wrap (flutterPhase * 5.7 + c * 0.2)))
                     + 0.6f * static_cast<float> (std::sin (twoPi * wrap (flutterPhase * 9.3 + c * 0.7)))) * flutterSamples;

        wet[c] = readLine (c, sway);

        if (s.reverse)
            wet[c] = reversers[c].process (wet[c], -1);
    }

    // The input gate lets only what's loud enough into the delay.
    auto inGain = 1.0f;

    if (s.gate > 0)
    {
        const auto open = gateFollower.process (loudness) > s.gate;
        gateGain += ((open ? 1.0f : 0.0f) - gateGain) * gateCoefficient;
        inGain = gateGain;
    }

    const auto feedback = s.freeze ? 1.0f : s.feedback;
    const auto inL = s.freeze ? 0.0f : left * inGain, inR = s.freeze ? 0.0f : right * inGain;
    float push[2];

    switch (s.mode)
    {
        case pingPong:  // in on the left, each repeat crossing over
            push[0] = (inL + inR) * 0.5f + loop (wet[1], 0, feedback);
            push[1] = loop (wet[0], 1, feedback);
            break;
        case dual:      // two times, each side its own
            push[0] = inL + loop (wet[0], 0, feedback);
            push[1] = inR + loop (wet[1], 1, feedback);
            break;
        case midSide:   // the middle on one line, the sides on the other
            push[0] = (inL + inR) * 0.5f + loop (wet[0], 0, feedback);
            push[1] = (inL - inR) * 0.5f + loop (wet[1], 1, feedback);
            break;
        default:        // stereo, with some of each side feeding the other
            push[0] = inL + loop (wet[0] * (1 - s.crossfeed) + wet[1] * s.crossfeed, 0, feedback);
            push[1] = inR + loop (wet[1] * (1 - s.crossfeed) + wet[0] * s.crossfeed, 1, feedback);
            break;
    }

    if (s.taps >= 2)
    {
        // The taps, read along the line: each a beat-grid step later, swung or rushed.
        const auto spacing = tapSpacing.next();
        float outL = 0, outR = 0;

        for (int k = 0; k < s.taps; ++k)
        {
            const auto t = static_cast<size_t> (k);
            const auto swing = (k % 2 == 1 ? s.groove * 0.5f : 0.0f) + s.feel * 0.08f * static_cast<float> (k);
            const auto at = std::max (1.0f, spacing * (static_cast<float> (k + 1) + swing));
            auto x = s.mode == midSide ? lines[0].read (at) : 0.5f * (lines[0].read (at) + lines[1].read (at));

            if (s.tapTone[t] < 19900)
                x = tapFilters[t].lowpass (x);

            const auto gain = s.tapLevel[t] * (1 - s.taper * static_cast<float> (k) / static_cast<float> (s.taps));
            const auto [gl, gr] = panGains (s.tapPan[t] + (k % 2 == 0 ? -0.8f : 0.8f) * s.spread);
            outL += x * gain * gl;
            outR += x * gain * gr;
        }

        wet[0] = outL;
        wet[1] = outR;
    }
    else if (s.mode == midSide)
    {
        const auto mid = wet[0], side = wet[1];
        wet[0] = mid + side;
        wet[1] = mid - side;
    }

    for (int c = 0; c < 2; ++c)
        lines[c].push (flush (dc[c].process (push[c])));

    wet[0] = flush (wet[0]);
    wet[1] = flush (wet[1]);
    const auto mid = 0.5f * (wet[0] + wet[1]), side = 0.5f * (wet[0] - wet[1]) * s.width;
    wet[0] = mid + side;
    wet[1] = mid - side;

    // With the limiter in the loop, the repeats out stay under full scale too.
    if (limit)
    {
        wet[0] = soften (wet[0]);
        wet[1] = soften (wet[1]);
    }
    const auto duckGain = 1 - s.duck * juce::jlimit (0.0f, 1.0f, (duckLevel - s.duckThreshold) * 4);
    const auto mix = mixSmoothed.next();
    const auto wetGain = std::sin (mix * juce::MathConstants<float>::halfPi) * duckGain;
    const auto dryGain = std::cos (mix * juce::MathConstants<float>::halfPi);
    left = dryL * dryGain + wet[0] * wetGain;
    right = dryR * dryGain + wet[1] * wetGain;
}

} // namespace echo
