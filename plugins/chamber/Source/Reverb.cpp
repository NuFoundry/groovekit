#include "Reverb.h"

namespace chamber
{

using namespace gkp::dsp;

namespace
{
    // Mutually prime-ish lengths in milliseconds, spread over a few octaves so no mode rings out.
    constexpr float baseMs[Reverb::lines] { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.9f, 71.3f, 79.7f };
    constexpr float diffuserMs[4] { 4.76f, 3.58f, 12.73f, 9.30f };
    constexpr float smearMs[Reverb::lines] { 1.31f, 1.73f, 2.29f, 2.87f, 3.11f, 3.67f, 4.27f, 4.73f };
    constexpr float earlyMs[6] { 7, 11, 17, 23, 31, 41 };
    constexpr float earlyGain[6] { 0.8f, 0.7f, 0.6f, 0.5f, 0.4f, 0.3f };
    constexpr float maxLength = 2.5f, maxEarly = 2.0f;

    /** Each algorithm: how long its lines are, how far and loud its reflections, how much more
        smear, movement and density, a narrower bandwidth, and whether it's grainy or shimmers. */
    constexpr float noBandwidth = 0;

    float decayGain (float lengthSamples, double rate, float decay)
    {
        return std::pow (10.0f, -3.0f * lengthSamples / static_cast<float> (rate) / std::max (0.05f, decay));
    }
}

void Reverb::prepare (double rate)
{
    sampleRate = rate;
    const auto earlyRoom = earlyMs[5] * 1.5f * 1.11f * maxEarly * 2.0f * 0.001f;

    for (int c = 0; c < 2; ++c)
    {
        predelay[c].prepare (static_cast<int> (rate * (maxPredelaySeconds + earlyRoom + 0.05)));
        reversers[c].prepare (static_cast<int> (2 * maxReverseSeconds * rate));

        for (size_t i = 0; i < 4; ++i)
            diffusers[c][i].prepare (static_cast<int> (diffuserMs[i] * (1 + c * 0.07f) * 0.001f * rate), 0.5f);
    }

    for (size_t i = 0; i < lines; ++i)
    {
        // Room for the longest algorithm at the largest size, and the modulation's sway.
        network[i].prepare (static_cast<int> ((baseMs[i] * 2.0f * maxLength * 1.02f + 4.0f) * 0.001f * rate) + 64);
        smear[i].prepare (static_cast<int> (smearMs[i] * 0.001f * rate), 0);
        lfoPhases[i] = i / static_cast<double> (lines);
    }

    shifter.prepare (static_cast<int> (0.2 * rate));
    shifter.setWindow (static_cast<float> (0.08 * rate));
    follower.prepare (rate, 5, 250);
    duckFollower.prepare (rate, 5, s.duckRelease * 1000);
    gateFollower.prepare (rate, 1, 50);
    // The gate opens in a millisecond and shuts in ten, all the way.
    gateAttack = static_cast<float> (1000.0 / (1 * rate));
    gateRelease = static_cast<float> (1000.0 / (10 * rate));
    mixSmoothed.prepare (rate, 30);
    sizeSmoothed.prepare (rate, 120);
    sizeSmoothed.snap (s.size);
    mixSmoothed.snap (s.mix);
    lengthsFor = s.size;
    fresh = true;
    updateLengths (s.size);
    reset();
}

void Reverb::reset()
{
    for (auto& p : predelay) p.clear();
    for (auto& side : diffusers) for (auto& a : side) a.line.clear();
    for (auto& n : network) n.clear();
    for (auto& a : smear) a.line.clear();
    for (auto& d : dampers) d.reset();
    for (auto& d : lowSplit) d.reset();
    for (auto& d : highSplit) d.reset();
    for (auto& v : damped) v = 0;
    for (auto& r : reversers) r.clear();
    shifter.clear();
    monoSide.reset();

    for (int c = 0; c < 2; ++c)
    {
        lowCut1[c].reset(); lowCut2[c].reset(); highCut[c].reset();
        bell1[c].reset(); bell2[c].reset(); bandwidth[c].reset();
        held[c] = 0;
    }

    follower.value = duckFollower.value = gateFollower.value = 0;
    gateEnvelope = 0;
    gateHold = 0;
}

void Reverb::updateLengths (float size)
{
    const auto scale = (0.4f + 1.6f * juce::jlimit (0.0f, 1.0f, size)) * shape.length;
    const auto decay = s.decay;

    for (size_t i = 0; i < lines; ++i)
    {
        lengths[i] = baseMs[i] * scale * 0.001f * static_cast<float> (sampleRate);
        // Down 60 dB after `decay` seconds, whatever the line's length; the lows and highs after
        // their multiples of it.
        gains[i] = s.freeze ? 1.0f : decayGain (lengths[i], sampleRate, decay);
        lowGains[i] = s.freeze ? 1.0f : decayGain (lengths[i], sampleRate, decay * s.lowMult);
        highGains[i] = s.freeze ? 1.0f : decayGain (lengths[i], sampleRate, decay * s.highMult);
    }
}

void Reverb::setSettings (const Settings& settings)
{
    static constexpr Shape shapes[] {
        { 1.0f,  1.0f, 1.0f, 0.0f,  1.0f, 0.0f,  noBandwidth, false, false },   // chamber: as it always was
        { 0.55f, 0.6f, 1.3f, 0.0f,  0.6f, 0.1f,  noBandwidth, false, false },   // room
        { 1.5f,  1.5f, 0.8f, 0.1f,  1.3f, 0.15f, noBandwidth, false, false },   // hall
        { 0.8f,  1.0f, 0.0f, 0.2f,  1.2f, 0.4f,  noBandwidth, false, false },   // plate: no reflections, dense at once
        { 1.1f,  1.0f, 0.8f, 0.0f,  0.5f, 0.1f,  9000,        true,  false },   // vintage digital: narrow and grainy
        { 1.4f,  1.2f, 0.5f, 0.1f,  1.2f, 0.2f,  noBandwidth, false, true  },   // shimmer
        { 2.5f,  2.0f, 0.4f, 0.15f, 1.8f, 0.3f,  noBandwidth, false, false },   // huge
    };

    s = settings;
    shape = shapes[juce::jlimit (0, static_cast<int> (std::size (shapes)) - 1, s.algorithm)];
    mixSmoothed.set (s.mix);
    sizeSmoothed.set (s.size);

    if (fresh)
    {
        sizeSmoothed.snap (s.size);
        mixSmoothed.snap (s.mix);
        lengthsFor = s.size;
        fresh = false;
    }

    updateLengths (lengthsFor < 0 ? s.size : lengthsFor);
    bySplit = std::abs (s.lowMult - 1) > 0.001f || std::abs (s.highMult - 1) > 0.001f;
    duckFollower.prepare (sampleRate, 5, std::max (1.0f, s.duckRelease * 1000));

    const auto smearGain = juce::jlimit (0.0f, 0.7f, 0.6f * (s.density + shape.density));

    for (size_t i = 0; i < lines; ++i)
    {
        dampers[i].set (sampleRate, s.freeze ? 20000.0f : s.damping);
        lowSplit[i].set (sampleRate, s.lowCross);
        highSplit[i].set (sampleRate, s.highCross);
        smear[i].gain = smearGain;
    }

    monoSide.set (sampleRate, std::max (20.0f, s.monoBass), 0.3f);

    for (int c = 0; c < 2; ++c)
    {
        lowCut1[c].set (sampleRate, s.lowCut);
        lowCut2[c].set (sampleRate, s.lowCut);
        highCut[c].set (sampleRate, s.highCut);
        bell1[c].set (sampleRate, s.bell1Freq, s.bell1Gain);
        bell2[c].set (sampleRate, s.bell2Freq, s.bell2Gain);
        bandwidth[c].set (sampleRate, shape.bandwidth > 0 ? shape.bandwidth : 20000.0f, 0.1f);
        reversers[c].setWindow (static_cast<float> (2 * std::min (s.lengthSeconds, maxReverseSeconds) * sampleRate));

        for (auto& a : diffusers[c])
            a.gain = juce::jlimit (0.0f, 0.8f, 0.3f + 0.45f * s.diffusion + shape.diffusion);
    }
}

void Reverb::process (float& left, float& right)
{
    const auto dryL = left, dryR = right;
    const auto loudness = 0.5f * (std::abs (left) + std::abs (right));
    follower.process (loudness);
    const auto duckLevel = duckFollower.process (loudness);
    const auto size = sizeSmoothed.next();

    if (std::abs (size - lengthsFor) > 0.002f)
    {
        lengthsFor = size;
        updateLengths (size);
    }

    // Pre-delay, then the early reflections and the diffused input.
    const auto rate = static_cast<float> (sampleRate);
    const auto pre = static_cast<float> (std::min (s.predelayMs * 0.001, static_cast<double> (maxPredelaySeconds)) * sampleRate) + 1;
    const auto earlyScale = shape.early * std::pow (2.0f, (s.earlySize - 0.5f) * 2);
    predelay[0].push (s.freeze ? 0.0f : left);
    predelay[1].push (s.freeze ? 0.0f : right);
    float in[2], earlyOut[2] {};

    for (int c = 0; c < 2; ++c)
    {
        in[c] = predelay[c].read (pre);

        if (shape.earlyGain > 0)
        {
            for (size_t t = 0; t < 6; ++t)
            {
                // The shape: at the middle as they always were, falling steeply below it, rising (building) above it.
                const auto steep = 0.9f * std::pow (0.55f, static_cast<float> (t));
                const auto gain = std::abs (s.earlyShape - 0.5f) < 0.0001f ? earlyGain[t]
                                : s.earlyShape < 0.5f ? lerp (steep, earlyGain[t], s.earlyShape * 2)
                                                      : lerp (earlyGain[t], earlyGain[5 - t], (s.earlyShape - 0.5f) * 2);
                earlyOut[c] += predelay[c].read (pre + earlyMs[t] * (0.5f + size) * (1 + c * 0.11f) * earlyScale * 0.001f * rate) * gain;
            }

            earlyOut[c] *= 0.25f * shape.earlyGain;
        }

        auto x = in[c];

        for (auto& a : diffusers[c])
            x = a.process (x);

        in[c] = x;
    }

    // The network: read each line (swaying a little), damp it, feed the mix of all back in.
    std::array<float, lines> out {};
    float sum = 0;
    const auto smearing = smear[0].gain > 0;

    for (size_t i = 0; i < lines; ++i)
    {
        lfoPhases[i] = wrap (lfoPhases[i] + s.modRate / sampleRate);
        const auto sway = static_cast<float> (std::sin (twoPi * lfoPhases[i])) * s.modDepth * shape.modulation * 1.5f * 0.001f * rate;
        out[i] = dampers[i].lowpass (network[i].read (lengths[i] + sway));

        if (smearing)
            out[i] = smear[i].processExact (out[i]);

        sum += out[i];
    }

    // The shimmer: the tail pitched up (or down) and fed back in, softly limited.
    if (shape.shimmer && ! s.freeze && s.shimmer > 0)
    {
        static constexpr float ratios[] { 2.0f, 1.4983f, 2.9966f, 0.5f };
        const auto ratio = ratios[juce::jlimit (0, 3, s.shimmerInterval)];
        const auto pitched = std::tanh (shifter.process (sum * 0.125f, ratio) * s.shimmer * 1.2f);
        in[0] += pitched;
        in[1] += pitched;
    }

    const auto reflect = 2.0f / lines * sum;

    for (size_t i = 0; i < lines; ++i)
    {
        const auto v = out[i] - reflect;
        float y;

        if (bySplit)
        {
            const auto low = lowSplit[i].lowpass (v), belowHigh = highSplit[i].lowpass (v);
            y = low * lowGains[i] + (belowHigh - low) * gains[i] + (v - belowHigh) * highGains[i];
        }
        else
        {
            y = v * gains[i];
        }

        network[i].push (flush (in[i % 2] * 0.5f + y));
    }

    float wetL = 0, wetR = 0;

    for (size_t i = 0; i < lines; ++i)
        (i % 2 == 0 ? wetL : wetR) += out[i];

    wetL = wetL * 0.35f * s.late + earlyOut[0] * s.early;
    wetR = wetR * 0.35f * s.late + earlyOut[1] * s.early;

    // The gate: open while the input is loud enough and for its length after.
    if (s.gate)
    {
        if (gateFollower.process (loudness) > s.gateThreshold)
            gateHold = static_cast<int> (s.lengthSeconds * rate);

        const auto target = gateHold > 0 ? 1.0f : 0.0f;
        gateHold = std::max (0, gateHold - 1);
        gateEnvelope = target > gateEnvelope ? std::min (1.0f, gateEnvelope + gateAttack) : std::max (0.0f, gateEnvelope - gateRelease);
    }

    const auto lofiRate = 22000.0f / rate;
    holdPhase += lofiRate;
    const auto sampleNow = holdPhase >= 1;

    if (sampleNow)
        holdPhase -= std::floor (holdPhase);

    for (int c = 0; c < 2; ++c)
    {
        auto& w = c == 0 ? wetL : wetR;
        w = lowCut2[c].highpass (lowCut1[c].highpass (w));
        w = highCut[c].lowpass (w);

        if (std::abs (s.bell1Gain) > 0.01f) w = bell1[c].process (w);
        if (std::abs (s.bell2Gain) > 0.01f) w = bell2[c].process (w);

        if (shape.bandwidth > 0)
            w = bandwidth[c].process (w, 0);

        if (shape.lofi)
        {
            // An early digital unit's lower rate and twelve bits.
            if (sampleNow)
                held[c] = w;

            w = std::round (held[c] * 2048.0f) / 2048.0f;
        }

        if (s.gate)
            w *= gateEnvelope;

        if (s.reverse)
            w = reversers[c].process (w, -1);
    }

    // The bass in the middle: the sides lose what's under the frequency.
    if (s.monoBass >= 20)
    {
        const auto mid = 0.5f * (wetL + wetR), side = monoSide.process (0.5f * (wetL - wetR), 1);
        wetL = mid + side;
        wetR = mid - side;
    }

    // Width, ducking and the mix.
    wetL = flush (wetL);
    wetR = flush (wetR);
    const auto mid = 0.5f * (wetL + wetR), side = 0.5f * (wetL - wetR) * s.width;
    wetL = mid + side;
    wetR = mid - side;
    const auto duckGain = 1 - s.duck * juce::jlimit (0.0f, 1.0f, duckLevel * 4);
    const auto mix = mixSmoothed.next();
    const auto wetGain = std::sin (mix * juce::MathConstants<float>::halfPi) * duckGain;
    const auto dryGain = std::cos (mix * juce::MathConstants<float>::halfPi);
    left = dryL * dryGain + wetL * wetGain;
    right = dryR * dryGain + wetR * wetGain;
}

} // namespace chamber
