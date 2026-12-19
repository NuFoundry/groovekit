#include "Sweeps.h"

namespace gk::effects
{

using gkp::dsp::lfoShape;
using gkp::dsp::unipolar;

const std::vector<const char*>& sweepSyncNames()
{
    static const auto names = []
    {
        std::vector<const char*> list { "off" };

        for (auto& n : gkp::dsp::noteValues())
            list.push_back (n.name);

        return list;
    }();

    return names;
}

void Sweep::begin (const EffectPlugin::BlockTiming& t, double hz, int noteIndex)
{
    if (noteIndex >= 0)
    {
        // A note value: so many beats a cycle, counted from the song's start while it plays.
        const auto cycleBeats = gkp::dsp::noteBeats (noteIndex, t.song.beatsPerBar);
        const auto perSample = t.song.bpm / 60.0 / sampleRate / cycleBeats;
        phase.begin (perSample, t.song.playing ? std::optional<double> (t.song.beats / cycleBeats) : std::nullopt);
    }
    else
    {
        // Hz: on its own, but put where the song's time says when playback starts or jumps, so
        // every render sweeps the same way.
        phase.begin (hz / sampleRate, t.jumped ? std::optional<double> (t.seconds * hz) : std::nullopt);
    }
}

//==============================================================================
const std::vector<const char*>& PhaserCore::stageNames()
{
    static const std::vector<const char*> names { "2", "4", "6", "8", "12" };
    return names;
}

int PhaserCore::stagesFor (int choice)
{
    static const int stages[] { 2, 4, 6, 8, 12 };
    return stages[juce::jlimit (0, 4, choice)];
}

float PhaserCore::levelMatch (float feedback)
{
    // The input plus an all-pass (in a loop of gain f) averages (2 - f^2) / (1 - f^2) in power
    // over every phase the cascade can take, but it is loudest where the cascade turns a whole
    // turn (the lows, below the sweep, among them), (2 - f) / (1 - f), or with negative feedback
    // half a turn, |f| / (1 + f). Music's energy sits in the lows, so the gain leans from the
    // average towards that peak, the more the higher the feedback, which also keeps the
    // resonance from running over full scale.
    const auto f = juce::jlimit (-0.99f, 0.99f, feedback);
    const auto f2 = f * f;
    const auto average = std::sqrt ((1 - f2) / (2 - f2));
    const auto peak = 1 / std::max ((2 - f) / (1 - f), std::abs (f) / (1 + f));
    const auto lean = 0.25f + 0.75f * f2 * f2;
    return std::pow (average, 1 - lean) * std::pow (peak, lean);
}

float PhaserCore::cornerHz (float frequency, float depth, float position)
{
    return frequency * std::exp2 (depth * position);
}

void PhaserCore::prepare (double rate)
{
    sampleRate = rate;

    for (auto* s : { &depth, &frequency, &feedback, &stereo, &lowCut })
        s->prepare (rate, 20);

    fade.prepare (rate, 8);
    lowCutSet = -1;
    reset();
}

void PhaserCore::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        cascades[ch].reset();
        lastWet[ch] = 0;
        lows[ch].state = 0;
    }
}

void PhaserCore::snap (const Settings& s)
{
    depth.snap (s.depth);
    frequency.snap (s.frequency);
    feedback.snap (s.feedback);
    stereo.snap (s.stereoDegrees);
    lowCut.snap (s.lowCut);
    fade.snap (1);
    stagesFrom = stagesTo = s.stages;
}

void PhaserCore::process (float& left, float& right, double phase, const Settings& s)
{
    depth.set (s.depth);
    frequency.set (s.frequency);
    feedback.set (s.feedback);
    stereo.set (s.stereoDegrees);
    lowCut.set (s.lowCut);

    // A new stage count crossfades from the old one's output (both are taps of one cascade).
    if (s.stages != stagesTo)
    {
        for (int i = std::max (stagesFrom, stagesTo); i < s.stages; ++i)
            for (auto& c : cascades)
                c.stages[static_cast<size_t> (i)].reset();

        stagesFrom = stagesTo;
        stagesTo = s.stages;
        fade.snap (0);
        fade.set (1);
    }

    const auto blend = fade.next();

    if (stagesFrom != stagesTo && blend > 0.999f)
        stagesFrom = stagesTo;

    const auto d = depth.next(), fr = frequency.next(), fb = feedback.next();
    const auto offset = stereo.next() / 360.0;
    const auto lc = lowCut.next();

    if (std::abs (lc - lowCutSet) > 0.01f)
    {
        for (auto& l : lows)
            l.setCutoff (lc, sampleRate);

        lowCutSet = lc;
    }

    const auto split = lc > 20.5f;
    const auto gain = levelMatch (fb);
    const auto stages = std::max (stagesFrom, stagesTo);
    float* io[] { &left, &right };

    for (int ch = 0; ch < 2; ++ch)
    {
        // A triangle in octaves, from the bottom at phase 0.
        const auto position = unipolar (lfoShape (1, phase + (ch == 1 ? offset : 0.0)));
        const auto g = gkp::dsp::tptGain (sampleRate, cornerHz (fr, d, position));
        const auto x = *io[ch];
        const auto low = split ? lows[ch].lowpass (x) : 0.0f;
        const auto high = x - low;

        auto y = high + fb * lastWet[ch];
        float tapFrom = 0, tapTo = 0;

        for (int i = 0; i < stages; ++i)
        {
            y = cascades[ch].stages[static_cast<size_t> (i)].process (y, g);

            if (i + 1 == stagesFrom) tapFrom = y;
            if (i + 1 == stagesTo)   tapTo = y;
        }

        const auto wet = stagesFrom == stagesTo ? tapTo : gkp::dsp::lerp (tapFrom, tapTo, blend);
        lastWet[ch] = gkp::dsp::flush (wet);
        *io[ch] = low + gain * (high + wet);
    }
}

//==============================================================================
float FlangerCore::delayAt (float delayMs, float depth, float throughZero, float position)
{
    const auto top = std::min (maxDelayMs, delayMs * std::exp2 (depth));
    const auto normal = std::min (maxDelayMs, delayMs * std::exp2 (depth * position));

    if (throughZero <= 0)
        return normal;

    // Through zero: from ahead of the dry (by delayMs, at most zeroMs) to the same top, over the
    // same curve.
    const auto ahead = std::min (delayMs, zeroMs);
    const auto w = depth > 0.001f ? (std::exp2 (depth * position) - 1) / (std::exp2 (depth) - 1) : position;
    return gkp::dsp::lerp (normal, -ahead + (top + ahead) * w, std::min (1.0f, throughZero));
}

void FlangerCore::prepare (double rate)
{
    sampleRate = rate;
    zeroSamples = juce::roundToInt (zeroMs * 0.001 * rate);

    for (int ch = 0; ch < 2; ++ch)
    {
        wet[ch].prepare (static_cast<int> (std::ceil ((zeroMs + maxDelayMs) * 0.001 * rate)) + 8);
        dry[ch].prepare (zeroSamples + 4);
    }

    for (auto* s : { &depth, &feedback, &stereo, &lowCut, &throughZero })
        s->prepare (rate, 20);

    delay.prepare (rate, 40);
    lowCutSet = -1;
    reset();
}

void FlangerCore::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        wet[ch].clear();
        dry[ch].clear();
        lows[ch].state = lows[ch + 2].state = 0;
    }
}

void FlangerCore::snap (const Settings& s)
{
    delay.snap (s.delayMs);
    depth.snap (s.depth);
    feedback.snap (s.feedback);
    throughZero.snap (s.throughZero);
    stereo.snap (s.stereoDegrees);
    lowCut.snap (s.lowCut);
}

void FlangerCore::process (float& left, float& right, double phase, const Settings& s)
{
    delay.set (s.delayMs);
    depth.set (s.depth);
    feedback.set (s.feedback);
    throughZero.set (s.throughZero);
    stereo.set (s.stereoDegrees);
    lowCut.set (s.lowCut);

    const auto d = delay.next(), dp = depth.next(), fb = feedback.next(), tz = throughZero.next();
    const auto offset = stereo.next() / 360.0;
    const auto lc = lowCut.next();

    if (std::abs (lc - lowCutSet) > 0.01f)
    {
        for (auto& l : lows)
            l.setCutoff (lc, sampleRate);

        lowCutSet = lc;
    }

    const auto split = lc > 20.5f;
    const auto gain = PhaserCore::levelMatch (fb);
    const auto samplesPerMs = static_cast<float> (sampleRate * 0.001);
    float* io[] { &left, &right };

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto position = unipolar (lfoShape (1, phase + (ch == 1 ? offset : 0.0)));
        const auto ms = delayAt (d, dp, tz, position);
        const auto x = *io[ch];

        // The wet hears the input now; the dry (and the lows) come out zeroMs later, as the wet
        // can be up to that far ahead of it.
        const auto highNow = split ? x - lows[ch].lowpass (x) : x;
        dry[ch].push (x);
        const auto late = dry[ch].at (zeroSamples + 1);
        const auto lowLate = split ? lows[ch + 2].lowpass (late) : 0.0f;
        const auto highLate = late - lowLate;

        // The comb's loop is the swept delay itself (at least a sample; through zero, its size
        // either side of the dry), not the dry's lateness.
        const auto loop = wet[ch].readCubic (std::max (1.0f, std::abs (ms) * samplesPerMs));
        wet[ch].push (gkp::dsp::flush (highNow + fb * loop));
        const auto w = wet[ch].readCubic (1 + static_cast<float> (zeroSamples) + ms * samplesPerMs);

        *io[ch] = lowLate + gain * (highLate + (s.invertWet ? -w : w));
    }
}

//==============================================================================
// Phaser: rate, sync, depth, frequency, feedback, stages, stereo, lowCut
const char* PhaserPlugin::xmlTypeName = "groovekitPhaser";

PhaserPlugin::PhaserPlugin (tracktion::PluginCreationInfo creation)
    : EffectPlugin (creation, model::BuiltinEffectKind::phaser)
{
}

PhaserCore::Settings PhaserPlugin::settings() const
{
    PhaserCore::Settings s;
    s.depth = value (2);
    s.frequency = value (3);
    s.feedback = value (4);
    s.stages = PhaserCore::stagesFor (choice (5));
    s.stereoDegrees = value (6);
    s.lowCut = value (7);
    return s;
}

void PhaserPlugin::initialise (const tracktion::PluginInitialisationInfo& info)
{
    core.prepare (info.sampleRate);
    core.snap (settings());
    sweep.prepare (info.sampleRate);
}

void PhaserPlugin::applyToBuffer (const tracktion::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.destBuffer->getNumChannels() < 2)
        return;

    juce::ScopedNoDenormals noDenormals;
    const auto sync = choice (1);
    sweep.begin (blockTiming (fc), value (0), sync > 0 ? sync - 1 : -1);
    const auto s = settings();

    auto* left = fc.destBuffer->getWritePointer (0, fc.bufferStartSample);
    auto* right = fc.destBuffer->getWritePointer (1, fc.bufferStartSample);

    for (int i = 0; i < fc.bufferNumSamples; ++i)
        core.process (left[i], right[i], sweep.phase.next(), s);
}

//==============================================================================
// Flanger: rate, sync, delayMs, depth, feedback, throughZero, stereo, lowCut
const char* FlangerPlugin::xmlTypeName = "groovekitFlanger";

FlangerPlugin::FlangerPlugin (tracktion::PluginCreationInfo creation)
    : EffectPlugin (creation, model::BuiltinEffectKind::flanger)
{
}

FlangerCore::Settings FlangerPlugin::settings() const
{
    FlangerCore::Settings s;
    s.delayMs = value (2);
    s.depth = value (3);
    s.feedback = value (4) / 100.0f;
    s.throughZero = static_cast<float> (choice (5));
    s.stereoDegrees = value (6);
    s.lowCut = value (7);
    return s;
}

void FlangerPlugin::initialise (const tracktion::PluginInitialisationInfo& info)
{
    core.prepare (info.sampleRate);
    core.snap (settings());
    sweep.prepare (info.sampleRate);
}

double FlangerPlugin::getLatencySeconds()
{
    return sampleRate > 0 ? core.latencySamples() / sampleRate : FlangerCore::zeroMs / 1000.0;
}

void FlangerPlugin::applyToBuffer (const tracktion::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.destBuffer->getNumChannels() < 2)
        return;

    juce::ScopedNoDenormals noDenormals;
    const auto sync = choice (1);
    sweep.begin (blockTiming (fc), value (0), sync > 0 ? sync - 1 : -1);
    const auto s = settings();

    auto* left = fc.destBuffer->getWritePointer (0, fc.bufferStartSample);
    auto* right = fc.destBuffer->getWritePointer (1, fc.bufferStartSample);

    for (int i = 0; i < fc.bufferNumSamples; ++i)
        core.process (left[i], right[i], sweep.phase.next(), s);
}

} // namespace gk::effects
