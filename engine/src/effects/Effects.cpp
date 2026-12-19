#include "Effects.h"

namespace gk::effects
{

//==============================================================================
const std::vector<const char*>& timeNoteNames()
{
    static const auto names = []
    {
        std::vector<const char*> list { "off" };

        for (int i = 0; i < gkp::dsp::timeNoteCount; ++i)
            list.push_back (gkp::dsp::noteValues()[static_cast<size_t> (i)].name);

        return list;
    }();

    return names;
}

namespace
{
    /** How much the input ducks the wet sound: down by `duck` once it's past about -12 dBFS. */
    float duckGain (float duck, float level)
    {
        return 1 - duck * juce::jlimit (0.0f, 1.0f, level * 4);
    }
}

//==============================================================================
void DelayCore::prepare (double rate)
{
    sampleRate = rate;

    for (auto& line : lines)
        line.prepare (static_cast<int> (rate * (gkp::dsp::maxDelaySeconds + 0.1)));

    time.prepare (rate, 80);
    ducker.prepare (rate, 5, 250);
    reset();
}

void DelayCore::reset()
{
    for (auto& line : lines)
        line.clear();

    for (auto& f : lowCuts)  f.state = 0;
    for (auto& f : highCuts) f.state = 0;

    ducker.value = 0;
    time.reset();
}

void DelayCore::begin (const Settings& settings, bool jump)
{
    s = settings;
    time.set (juce::jlimit (1.0, gkp::dsp::maxDelaySeconds * sampleRate, s.seconds * sampleRate), jump);

    for (int ch = 0; ch < 2; ++ch)
    {
        lowCuts[ch].setCutoff (s.lowCut, sampleRate);
        highCuts[ch].setCutoff (s.highCut, sampleRate);
    }
}

void DelayCore::process (float& left, float& right)
{
    const auto d = time.next();
    const auto outL = lines[0].read (d), outR = lines[1].read (d);

    // The repeats are filtered on their way round.
    const auto fbL = gkp::dsp::flush (highCuts[0].lowpass (lowCuts[0].highpass (outL)) * s.feedback);
    const auto fbR = gkp::dsp::flush (highCuts[1].lowpass (lowCuts[1].highpass (outR)) * s.feedback);
    const auto gain = s.duck > 0 ? duckGain (s.duck, ducker.process (std::max (std::abs (left), std::abs (right)))) : 1.0f;

    if (s.pingPong)
    {
        // The input goes into the left line; each line feeds the other.
        lines[0].push (0.5f * (left + right) + fbR);
        lines[1].push (fbL);
    }
    else
    {
        lines[0].push (left + fbL);
        lines[1].push (right + fbR);
    }

    const auto mid = 0.5f * (outL + outR), side = 0.5f * (outL - outR) * s.width;
    left = (mid + side) * gain;
    right = (mid - side) * gain;
}

//==============================================================================
// Delay: note, timeMs, feedback, pingPong, lowCut, highCut, width, duck
const char* DelayPlugin::xmlTypeName = "groovekitDelay";

const std::vector<const char*>& DelayPlugin::oldSyncNames()
{
    static const std::vector<const char*> names { "off", "1/32", "1/16", "1/16.", "1/8T", "1/8", "1/8.", "1/4T", "1/4", "1/4.", "1/2", "1/1" };
    return names;
}

DelayPlugin::DelayPlugin (tracktion::PluginCreationInfo creation)
    : EffectPlugin (creation, model::BuiltinEffectKind::delay)
{
}

void DelayPlugin::initialise (const tracktion::PluginInitialisationInfo& info)
{
    core.prepare (info.sampleRate);
}

void DelayPlugin::applyToBuffer (const tracktion::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.destBuffer->getNumChannels() < 2)
        return;

    juce::ScopedNoDenormals noDenormals;

    // The note at the tempo where this block plays, so tempo changes are followed at once.
    const auto t = blockTiming (fc);
    DelayCore::Settings s;
    s.seconds = gkp::dsp::syncedSeconds (choice (0) - 1, value (1) / 1000.0, t.song.bpm, t.song.beatsPerBar);
    s.feedback = value (2) / 100.0f;
    s.pingPong = choice (3) == 1;
    s.lowCut = value (4);
    s.highCut = value (5);
    s.width = value (6) / 100.0f;
    s.duck = value (7) / 100.0f;
    core.begin (s, t.jumped);

    auto* left = fc.destBuffer->getWritePointer (0, fc.bufferStartSample);
    auto* right = fc.destBuffer->getWritePointer (1, fc.bufferStartSample);

    for (int i = 0; i < fc.bufferNumSamples; ++i)
        core.process (left[i], right[i]);
}

//==============================================================================
namespace
{
    // Mutually prime-ish lengths in ms at size 1, for an even, uncoloured tail.
    constexpr float baseLengthsMs[] { 29.7f, 37.1f, 41.1f, 43.7f, 47.9f, 53.3f, 59.9f, 67.1f };
    constexpr float diffuserMs[] { 4.7f, 3.6f, 12.7f, 9.3f };

    /** What each type does to the network: hall is the reverb as it always was; a room is
        smaller with strong early reflections, a plate small, dense and smeared at once with
        none, a chamber in between. */
    struct ReverbType
    {
        float lengths, diffusers, diffusionFloor, early;
    };

    constexpr ReverbType reverbTypes[] {
        { 1.0f, 1.0f, 0.0f, 0.0f },      // hall
        { 0.55f, 1.0f, 0.0f, 0.5f },     // room
        { 0.45f, 1.8f, 0.85f, 0.0f },    // plate
        { 0.75f, 1.2f, 0.0f, 0.3f },     // chamber
    };

    // Early reflections: taps off the pre-delay, in ms at size 1, alternating sides.
    constexpr float earlyMs[] { 7.1f, 11.3f, 16.9f, 23.7f, 31.3f, 41.9f };
    constexpr float earlyGains[] { 1.0f, 0.85f, 0.7f, 0.6f, 0.45f, 0.35f };
}

const std::vector<const char*>& ReverbCore::typeNames()
{
    static const std::vector<const char*> names { "hall", "room", "plate", "chamber" };
    return names;
}

void ReverbCore::prepare (double rate)
{
    sampleRate = rate;
    preDelay.prepare (static_cast<int> (rate * (maxPreDelaySeconds + 0.2)));

    for (auto& d : diffusers)
        d.prepare (static_cast<int> (rate * 0.03));

    for (auto& line : lines)
        line.prepare (static_cast<int> (rate * 0.21));

    ducker.prepare (rate, 5, 250);
    reset();
}

void ReverbCore::reset()
{
    preDelay.clear();

    for (auto& d : diffusers)   d.clear();
    for (auto& line : lines)    line.clear();
    for (auto& d : damping)     d.state = 0;
    for (auto& h : highCuts)    h.state = 0;

    lowCut.state = 0;
    ducker.value = 0;
    lastSize = -1;
    lastType = -1;
}

void ReverbCore::updateLines()
{
    const auto type = juce::jlimit (0, 3, s.type);

    if (s.size == lastSize && s.decay == lastDecay && s.damping == lastDamping && s.lowCut == lastLowCut
        && s.highCut == lastHighCut && type == lastType)
        return;

    lastSize = s.size;
    lastDecay = s.decay;
    lastDamping = s.damping;
    lastLowCut = s.lowCut;
    lastHighCut = s.highCut;
    lastType = type;

    const auto scale = (0.4f + 2.6f * s.size) * reverbTypes[type].lengths;   // 40% to 300% of the base lengths

    for (int l = 0; l < numLines; ++l)
    {
        lineLengths[l] = baseLengthsMs[l] * scale * 0.001f * static_cast<float> (sampleRate);
        // Each pass round a line loses its share of 60 dB over the decay time.
        gains[l] = std::pow (10.0f, -3.0f * lineLengths[l] / (s.decay * static_cast<float> (sampleRate)));
        damping[l].setCutoff (s.damping, sampleRate);
    }

    for (int d = 0; d < 4; ++d)
        diffuserSamples[d] = diffuserMs[d] * reverbTypes[type].diffusers * 0.001f * static_cast<float> (sampleRate);

    lowCut.setCutoff (s.lowCut, sampleRate);

    for (auto& h : highCuts)
        h.setCutoff (s.highCut, sampleRate);
}

void ReverbCore::begin (const Settings& settings)
{
    s = settings;
    s.decay = juce::jlimit (0.05f, 120.0f, s.decay);
    updateLines();
    preDelaySamples = std::max (1.0f, static_cast<float> (std::min (static_cast<double> (s.preDelaySeconds), maxPreDelaySeconds) * sampleRate));
}

void ReverbCore::process (float& left, float& right)
{
    const auto& type = reverbTypes[lastType];
    const auto diffusion = 0.75f * std::max (s.diffusion, type.diffusionFloor);
    const auto gain = s.duck > 0 ? duckGain (s.duck, ducker.process (std::max (std::abs (left), std::abs (right)))) : 1.0f;

    preDelay.push (lowCut.highpass (0.5f * (left + right)));
    auto x = preDelay.read (preDelaySamples);
    float earlyL = 0, earlyR = 0;

    if (type.early > 0)
    {
        const auto spacing = (0.4f + 2.6f * s.size) * 0.001f * static_cast<float> (sampleRate);

        for (int e = 0; e < 6; ++e)
            (e % 2 == 0 ? earlyL : earlyR) += preDelay.read (preDelaySamples + earlyMs[e] * spacing) * earlyGains[e] * type.early;
    }

    // Series allpasses smear the input into a dense cloud before the network.
    for (int d = 0; d < 4; ++d)
    {
        const auto delayed = diffusers[d].read (diffuserSamples[d]);
        const auto v = gkp::dsp::flush (x + diffusion * delayed);
        diffusers[d].push (v);
        x = delayed - diffusion * v;
    }

    float out[numLines];

    for (int l = 0; l < numLines; ++l)
        out[l] = gkp::dsp::flush (damping[l].lowpass (lines[l].read (lineLengths[l])) * gains[l]);

    // An 8x8 Hadamard mix (fast Walsh-Hadamard transform), scaled to stay lossless.
    float h[numLines];
    std::copy (out, out + numLines, h);

    for (int len = 1; len < numLines; len *= 2)
        for (int start = 0; start < numLines; start += 2 * len)
            for (int k = start; k < start + len; ++k)
            {
                const auto a = h[k], b = h[k + len];
                h[k] = a + b;
                h[k + len] = a - b;
            }

    constexpr float norm = 0.35355339f;   // 1 / sqrt(8)

    for (int l = 0; l < numLines; ++l)
        lines[l].push (h[l] * norm + (l % 2 == 0 ? x : -x) * 0.5f);

    auto l = out[0] + out[2] + out[4] + out[6] + earlyL;
    auto r = out[1] + out[3] + out[5] + out[7] + earlyR;

    // 20 kHz is off: the tail as it always was.
    if (s.highCut < 19999)
    {
        l = highCuts[0].lowpass (l);
        r = highCuts[1].lowpass (r);
    }

    const auto mid = 0.25f * (l + r), side = 0.25f * (l - r) * s.width;
    left = (mid + side) * gain;
    right = (mid - side) * gain;
}

//==============================================================================
// Reverb: preDelayMs, size, decay, damping, lowCut, width, diffusion, type, highCut, preDelayNote,
// decayNote, duck
const char* ReverbPlugin::xmlTypeName = "groovekitReverb";

ReverbPlugin::ReverbPlugin (tracktion::PluginCreationInfo creation)
    : EffectPlugin (creation, model::BuiltinEffectKind::reverb)
{
}

void ReverbPlugin::initialise (const tracktion::PluginInitialisationInfo& info)
{
    core.prepare (info.sampleRate);
}

void ReverbPlugin::applyToBuffer (const tracktion::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.destBuffer->getNumChannels() < 2)
        return;

    juce::ScopedNoDenormals noDenormals;

    // Synced times at the tempo where this block plays.
    const auto t = blockTiming (fc);
    ReverbCore::Settings s;
    s.preDelaySeconds = static_cast<float> (gkp::dsp::syncedSeconds (choice (9) - 1, value (0) / 1000.0, t.song.bpm, t.song.beatsPerBar,
                                                                     ReverbCore::maxPreDelaySeconds));
    s.size = value (1) / 100.0f;
    s.decay = static_cast<float> (gkp::dsp::syncedSeconds (choice (10) - 1, value (2), t.song.bpm, t.song.beatsPerBar, 120.0));
    s.damping = value (3);
    s.lowCut = value (4);
    s.width = value (5) / 100.0f;
    s.diffusion = value (6) / 100.0f;
    s.type = choice (7);
    s.highCut = value (8);
    s.duck = value (11) / 100.0f;
    core.begin (s);

    auto* left = fc.destBuffer->getWritePointer (0, fc.bufferStartSample);
    auto* right = fc.destBuffer->getWritePointer (1, fc.bufferStartSample);

    for (int i = 0; i < fc.bufferNumSamples; ++i)
        core.process (left[i], right[i]);
}

//==============================================================================
// Chorus: rate, depthMs, delayMs, feedback, width
const char* ChorusPlugin::xmlTypeName = "groovekitChorus";

ChorusPlugin::ChorusPlugin (tracktion::PluginCreationInfo creation)
    : EffectPlugin (creation, model::BuiltinEffectKind::chorus)
{
}

void ChorusPlugin::initialise (const tracktion::PluginInitialisationInfo& info)
{
    for (auto& line : lines)
        line.prepare (static_cast<int> (info.sampleRate * 0.05));

    phase = 0;
    feedbackState[0] = feedbackState[1] = 0;
}

void ChorusPlugin::applyToBuffer (const tracktion::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.destBuffer->getNumChannels() < 2)
        return;

    const auto rate = value (0);
    const auto depth = value (1) * 0.001f * static_cast<float> (sampleRate);
    const auto base = value (2) * 0.001f * static_cast<float> (sampleRate);
    const auto feedback = value (3) / 100.0f;
    const auto width = value (4) / 100.0f;
    const auto step = rate / sampleRate;
    constexpr int voices = 3;

    auto* left = fc.destBuffer->getWritePointer (0, fc.bufferStartSample);
    auto* right = fc.destBuffer->getWritePointer (1, fc.bufferStartSample);

    for (int i = 0; i < fc.bufferNumSamples; ++i)
    {
        float out[2] {};

        for (int ch = 0; ch < 2; ++ch)
        {
            for (int v = 0; v < voices; ++v)
            {
                // Voices a third of a cycle apart; the right side a quarter cycle on.
                const auto p = phase + v / static_cast<double> (voices) + (ch == 1 ? 0.25 * width : 0.0);
                const auto lfo = static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * p));
                out[ch] += lines[ch].read (base + depth * 0.5f * (1.0f + lfo));
            }

            out[ch] /= static_cast<float> (voices);
        }

        lines[0].push (left[i] + feedbackState[0] * feedback);
        lines[1].push (right[i] + feedbackState[1] * feedback);
        feedbackState[0] = out[0];
        feedbackState[1] = out[1];

        left[i] = out[0];
        right[i] = out[1];

        phase += step;

        if (phase >= 1.0)
            phase -= 1.0;
    }
}

//==============================================================================
// Distortion: type, driveDb, tone, outputDb
const char* DistortionPlugin::xmlTypeName = "groovekitDistortion";

const std::vector<const char*>& DistortionPlugin::typeNames()
{
    static const std::vector<const char*> names { "soft", "hard", "tube", "fold", "crush" };
    return names;
}

float DistortionPlugin::shape (int type, float x, float driveDb)
{
    return shape (type, x, juce::Decibels::decibelsToGain (driveDb), crushLevels (driveDb));
}

float DistortionPlugin::crushLevels (float driveDb)
{
    // Fewer steps the harder it's driven: 2^12 down to 2^2.
    return std::exp2 (juce::jmap (driveDb, 0.0f, 48.0f, 12.0f, 2.0f));
}

float DistortionPlugin::shape (int type, float x, float drive, float levels)
{
    const auto in = x * drive;

    switch (type)
    {
        case 1:     return juce::jlimit (-1.0f, 1.0f, in);
        case 2:     return std::tanh (in + 0.25f) - std::tanh (0.25f);   // asymmetric, for even harmonics
        case 3:     return std::sin (juce::MathConstants<float>::halfPi * in);                                   // folds back past full scale
        case 4:     return std::round (juce::jlimit (-1.0f, 1.0f, x) * levels) / levels;
        default:    return std::tanh (in);
    }
}

DistortionPlugin::DistortionPlugin (tracktion::PluginCreationInfo creation)
    : EffectPlugin (creation, model::BuiltinEffectKind::distortion)
{
}

void DistortionPlugin::initialise (const tracktion::PluginInitialisationInfo& info)
{
    maxBlock = info.blockSizeSamples;
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampling->initProcessing (static_cast<size_t> (std::max (1, maxBlock)));

    for (auto& t : tone)
        t.state = 0;
}

double DistortionPlugin::getLatencySeconds()
{
    return oversampling != nullptr && sampleRate > 0 ? oversampling->getLatencyInSamples() / sampleRate : 0.0;
}

void DistortionPlugin::applyToBuffer (const tracktion::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || oversampling == nullptr || fc.destBuffer->getNumChannels() < 2)
        return;

    const auto type = choice (0);
    const auto driveDb = value (1);
    const auto drive = juce::Decibels::decibelsToGain (driveDb);
    const auto levels = crushLevels (driveDb);
    const auto output = juce::Decibels::decibelsToGain (value (3));

    for (auto& t : tone)
        t.setCutoff (value (2), sampleRate);

    // Blocks longer than prepared for go through in parts.
    for (int start = 0; start < fc.bufferNumSamples; start += maxBlock)
    {
        const auto n = std::min (maxBlock, fc.bufferNumSamples - start);
        float* channels[] { fc.destBuffer->getWritePointer (0, fc.bufferStartSample + start),
                            fc.destBuffer->getWritePointer (1, fc.bufferStartSample + start) };
        juce::dsp::AudioBlock<float> block (channels, 2, static_cast<size_t> (n));
        auto up = oversampling->processSamplesUp (block);

        for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
        {
            auto* d = up.getChannelPointer (ch);

            for (size_t i = 0; i < up.getNumSamples(); ++i)
                d[i] = shape (type, d[i], drive, levels);
        }

        oversampling->processSamplesDown (block);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                channels[ch][i] = tone[ch].lowpass (channels[ch][i]) * output;
    }
}

} // namespace gk::effects
