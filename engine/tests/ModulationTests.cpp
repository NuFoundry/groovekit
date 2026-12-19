// The shared modulation pieces (gkp::dsp) and the Simple Phaser and Simple Flanger built from them.

#include "TestHelpers.h"

#include "common/Dsp.h"
#include "common/Oversampler.h"
#include "compiler/EditCompiler.h"
#include "effects/BuiltinEffects.h"
#include "effects/Sweeps.h"
#include "session/Presets.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <fstream>

using namespace gk;
using Catch::Approx;
using model::BuiltinEffectKind;
using model::Json;
namespace dsp = gkp::dsp;

#if defined (__has_feature)
 #if __has_feature (address_sanitizer)
  #define GK_TEST_SANITIZED 1
 #endif
#endif
#if defined (__SANITIZE_ADDRESS__) || defined (_MSC_VER)
 #define GK_TEST_SANITIZED 1
#endif

namespace
{
   #if defined (GK_TEST_SANITIZED)
    constexpr bool optimisedDsp = false;
   #else
    constexpr bool optimisedDsp = true;
   #endif

    constexpr double pi = juce::MathConstants<double>::pi;

    /** Seeded white noise, the same every run. */
    std::vector<float> noise (int samples, float amplitude = 0.5f, int seed = 1)
    {
        juce::Random random (seed);
        std::vector<float> out (static_cast<size_t> (samples));

        for (auto& x : out)
            x = amplitude * (random.nextFloat() * 2 - 1);

        return out;
    }

    /** Seeded pink noise (equal energy per octave), at about -12 dBFS RMS. */
    std::vector<float> pink (int samples, int seed = 2)
    {
        juce::Random random (seed);
        std::vector<float> out (static_cast<size_t> (samples));
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;

        for (auto& x : out)
        {
            const auto w = random.nextFloat() * 2 - 1;
            b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
            b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
            x = static_cast<float> (0.05 * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362));
            b6 = w * 0.115926;
        }

        return out;
    }

    double rms (const std::vector<float>& x, size_t from = 0)
    {
        double sum = 0;
        for (auto i = from; i < x.size(); ++i) sum += static_cast<double> (x[i]) * x[i];
        return std::sqrt (sum / static_cast<double> (std::max<size_t> (1, x.size() - from)));
    }

    double db (double gain)     { return 20 * std::log10 (std::max (1.0e-12, gain)); }

    /** The magnitude of an impulse response at a frequency (one DFT bin, at any frequency). */
    double magnitudeAt (const std::vector<float>& ir, double hz, double rate)
    {
        double re = 0, im = 0;

        for (size_t n = 0; n < ir.size(); ++n)
        {
            const auto w = 2 * pi * hz * static_cast<double> (n) / rate;
            re += ir[n] * std::cos (w);
            im -= ir[n] * std::sin (w);
        }

        return std::hypot (re, im);
    }

    /** Local minima (notches, at least 20 dB down from the loudest point) or maxima of an
        impulse response's magnitude over a log grid between lo and hi Hz. */
    std::vector<double> extremes (const std::vector<float>& ir, double rate, double lo, double hi, bool minima)
    {
        constexpr int points = 1200;
        std::vector<double> hz (points), mag (points);

        for (int i = 0; i < points; ++i)
        {
            hz[static_cast<size_t> (i)] = lo * std::pow (hi / lo, i / (points - 1.0));
            mag[static_cast<size_t> (i)] = magnitudeAt (ir, hz[static_cast<size_t> (i)], rate);
        }

        const auto loudest = *std::max_element (mag.begin(), mag.end());
        std::vector<double> found;

        for (size_t i = 1; i + 1 < mag.size(); ++i)
        {
            const auto isExtreme = minima ? mag[i] < mag[i - 1] && mag[i] <= mag[i + 1] && mag[i] < loudest * 0.1
                                          : mag[i] > mag[i - 1] && mag[i] >= mag[i + 1];
            if (isExtreme)
                found.push_back (hz[i]);
        }

        return found;
    }

    /** The phaser at a held sweep (depth 0) as an impulse response. */
    std::vector<float> phaserResponse (double rate, int stages, float frequency, float feedback, int length = 16384)
    {
        effects::PhaserCore core;
        effects::PhaserCore::Settings s;
        s.depth = 0;
        s.frequency = frequency;
        s.feedback = feedback;
        s.stages = stages;
        core.prepare (rate);
        core.snap (s);

        std::vector<float> ir (static_cast<size_t> (length));

        for (size_t n = 0; n < ir.size(); ++n)
        {
            float l = n == 0 ? 1.0f : 0.0f, r = l;
            core.process (l, r, 0, s);
            ir[n] = l;
        }

        return ir;
    }

    std::vector<float> flangerResponse (double rate, float delayMs, float feedback, int length = 16384)
    {
        effects::FlangerCore core;
        effects::FlangerCore::Settings s;
        s.delayMs = delayMs;
        s.depth = 0;
        s.feedback = feedback;
        core.prepare (rate);
        core.snap (s);

        std::vector<float> ir (static_cast<size_t> (length));

        for (size_t n = 0; n < ir.size(); ++n)
        {
            float l = n == 0 ? 1.0f : 0.0f, r = l;
            core.process (l, r, 0, s);
            ir[n] = l;
        }

        return ir;
    }

    /** A Simple Phaser or Flanger in an Edit of its own at a tempo, fed buffers as if playing from
        a point in the song. */
    struct Harness
    {
        std::unique_ptr<tracktion::Edit> edit = tracktion::Edit::createSingleTrackEdit (test::getEngine());
        tracktion::Plugin::Ptr plugin;
        double rate;

        Harness (BuiltinEffectKind kind, std::map<std::string, double> params, double bpm = 120, double sampleRate = 48000)
            : rate (sampleRate)
        {
            edit->tempoSequence.getTempos()[0]->setBpm (bpm);
            model::BuiltinEffect effect;
            effect.id = "fx";
            effect.kind = kind;
            effect.params = std::move (params);
            plugin = effects::createEffect (*edit, effect);
            plugin->baseClassInitialise ({ tracktion::TimePosition(), rate, 512 });
        }

        ~Harness()  { plugin->baseClassDeinitialise(); }

        /** Plays `input` (the same on both sides) from `fromSeconds` in the song. */
        std::vector<float> play (const std::vector<float>& input, double fromSeconds = 0, bool playing = true, int channel = 0)
        {
            const auto total = static_cast<int> (input.size());
            juce::AudioBuffer<float> buffer (2, total);

            for (int ch = 0; ch < 2; ++ch)
                buffer.copyFrom (ch, 0, input.data(), total);

            for (int start = 0; start < total; start += 512)
            {
                const auto n = std::min (512, total - start);
                const auto time = tracktion::TimeRange (tracktion::TimePosition::fromSeconds (fromSeconds + start / rate),
                                                        tracktion::TimeDuration::fromSeconds (n / rate));
                tracktion::PluginRenderContext context (&buffer, juce::AudioChannelSet::stereo(), start, n, nullptr, 0.0,
                                                        time, playing, false, true, false);
                plugin->applyToBuffer (context);
            }

            std::vector<float> out (static_cast<size_t> (total));
            std::copy (buffer.getReadPointer (channel), buffer.getReadPointer (channel) + total, out.begin());
            return out;
        }
    };

    bool allNormal (const std::vector<float>& x)
    {
        return std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v) && std::fpclassify (v) != FP_SUBNORMAL; });
    }

    float maxStep (const std::vector<float>& x, size_t from = 1)
    {
        float most = 0;
        for (auto i = std::max<size_t> (1, from); i < x.size(); ++i) most = std::max (most, std::abs (x[i] - x[i - 1]));
        return most;
    }

    std::vector<float> sine (double hz, float amplitude, int samples, double rate = 48000)
    {
        std::vector<float> out (static_cast<size_t> (samples));
        for (size_t i = 0; i < out.size(); ++i) out[i] = amplitude * static_cast<float> (std::sin (2 * pi * hz * static_cast<double> (i) / rate));
        return out;
    }

    double syncIndex (const char* note)     { return dsp::findNote (note) + 1; }
}

//==============================================================================
// Shared building blocks

TEST_CASE ("The note values reach 32 bars, at the end of the list")
{
    auto& list = dsp::noteValues();
    REQUIRE (list.size() == 32);
    CHECK (juce::String (list[30].name) == "16 bars");
    CHECK (juce::String (list[31].name) == "32 bars");
    CHECK (dsp::noteBeats (dsp::findNote ("32 bars")) == Approx (128));
    CHECK (dsp::noteBeats (dsp::findNote ("16 bars"), 3) == Approx (48));
    CHECK (dsp::noteSeconds (dsp::findNote ("1/1"), 120) == Approx (2));
    // The sweeps' sync choices are off, then every note value.
    CHECK (effects::sweepSyncNames().size() == list.size() + 1);
}

TEST_CASE ("Every LFO shape stays within -1 to 1, repeats each cycle and moves smoothly where it should")
{
    const auto shapes = static_cast<int> (dsp::lfoShapeNames().size());
    REQUIRE (shapes == 10);

    for (int shape = 0; shape < shapes; ++shape)
    {
        float lo = 1, hi = -1, step = 0, previous = dsp::lfoShape (shape, 0, 0);
        constexpr int perCycle = 4800;

        for (int i = 0; i < perCycle * 4; ++i)
        {
            const auto v = dsp::lfoShape (shape, (i % perCycle) / static_cast<double> (perCycle), i / perCycle);
            lo = std::min (lo, v);
            hi = std::max (hi, v);
            step = std::max (step, std::abs (v - previous));
            previous = v;
        }

        INFO ("shape " << dsp::lfoShapeNames()[static_cast<size_t> (shape)]);
        CHECK (lo >= -1.0f);
        CHECK (hi <= 1.0f);
        CHECK (hi - lo > 0.5f);

        // The deterministic shapes repeat each cycle.
        if (shape != 4 && shape != 5)
            CHECK (dsp::lfoShape (shape, 0.3, 0) == Approx (dsp::lfoShape (shape, 1.3, 1)).margin (1e-6));

        // Sine, triangle, smooth random and lamp have no steps: at 4800 points a cycle no move
        // is bigger than a sharp corner allows.
        if (shape == 0 || shape == 1 || shape == 5 || shape == 9)
            CHECK (step < 0.01f);
    }

    // Smoothing (a one-pole over the square) limits its steps.
    dsp::Smoothed smooth;
    smooth.prepare (48000, 5);
    float last = 0, most = 0;

    for (int i = 0; i < 48000; ++i)
    {
        smooth.set (dsp::lfoShape (3, i / 4800.0));
        const auto v = smooth.next();
        most = std::max (most, std::abs (v - last));
        last = v;
    }

    CHECK (most < 0.01f);
    CHECK (dsp::unipolar (-1) == 0.0f);
    CHECK (dsp::unipolar (1) == 1.0f);
}

namespace
{
    /** Plays a LockedPhase through a song in blocks (tempo by beat), from `fromSample`, and returns
        the phase at every sample. */
    std::vector<double> lockedRun (double cycleBeats, std::function<double (double seconds)> beatsAt, std::function<double (double)> bpmAt,
                                   int64_t fromSample, int samples, double rate = 48000)
    {
        dsp::LockedPhase phase;
        phase.prepare (rate);
        phase.reset (0.37);   // wherever it was left
        std::vector<double> out;

        for (int start = 0; start < samples; start += 512)
        {
            const auto seconds = static_cast<double> (fromSample + start) / rate;
            phase.begin (bpmAt (seconds) / 60.0 / rate / cycleBeats, beatsAt (seconds) / cycleBeats);

            for (int i = 0; i < std::min (512, samples - start); ++i)
                out.push_back (phase.next());
        }

        return out;
    }
}

TEST_CASE ("A synced LFO is at the same phase at the same bar in every render, after a seek and across a tempo change")
{
    constexpr double rate = 48000;

    for (const double bpm : { 90.0, 140.0 })
        for (const char* note : { "1/4", "1/1", "2 bars" })
        {
            INFO (bpm << " BPM, " << note);
            const auto cycle = dsp::noteBeats (dsp::findNote (note));
            const auto beats = [bpm] (double s) { return s * bpm / 60.0; };
            const auto tempo = [bpm] (double) { return bpm; };
            const auto samplesPerBar = 4 * 60.0 / bpm * rate;

            // From the start, and from a seek to just before bar 3.
            const auto a = lockedRun (cycle, beats, tempo, 0, static_cast<int> (samplesPerBar * 6));
            const auto seekTo = static_cast<int64_t> (samplesPerBar * 2.7);
            const auto b = lockedRun (cycle, beats, tempo, seekTo, static_cast<int> (samplesPerBar * 3));

            const auto increment = bpm / 60.0 / rate / cycle;

            for (int bar = 4; bar <= 5; ++bar)
            {
                const auto at = static_cast<int64_t> (std::llround (samplesPerBar * bar));
                auto expected = dsp::lockedPhase (bar * 4.0 + (static_cast<double> (at) - samplesPerBar * bar) / rate * bpm / 60.0, cycle);
                auto diffA = a[static_cast<size_t> (at)] - expected;
                auto diffB = b[static_cast<size_t> (at - seekTo)] - a[static_cast<size_t> (at)];
                diffA -= std::round (diffA);
                diffB -= std::round (diffB);
                CHECK (std::abs (diffA) <= increment);
                CHECK (std::abs (diffB) <= increment);
            }
        }

    // A tempo change from 120 to 90 at bar 2 (beat 8): the phase follows the beats.
    const auto beats = [] (double s) { return s < 4 ? s * 2 : 8 + (s - 4) * 1.5; };
    const auto tempo = [] (double s) { return s < 4 ? 120.0 : 90.0; };
    const auto run = lockedRun (4, beats, tempo, 0, static_cast<int> (rate * 12));

    for (const double bar : { 3.0, 4.0 })
    {
        const auto seconds = 4 + (bar * 4 - 8) / 1.5;
        const auto at = static_cast<size_t> (std::llround (seconds * rate));
        auto diff = run[at] - dsp::lockedPhase (beats (static_cast<double> (at) / rate), 4);
        diff -= std::round (diff);
        CHECK (std::abs (diff) <= 1.5 / rate / 4 * 1.01);
    }
}

TEST_CASE ("A locked LFO runs free while the song stands and glides to its place when playback starts")
{
    dsp::LockedPhase phase;
    phase.prepare (48000, 15);
    phase.reset (0);

    // Stopped: it runs on at its own rate.
    for (int i = 0; i < 4800; ++i)
        phase.next();

    phase.begin (1.0 / 48000, std::nullopt);
    CHECK (phase.current() == Approx (0).margin (1e-9));   // 4800 samples at 0 per sample
    phase.begin (1.0 / 4800, std::nullopt);

    for (int i = 0; i < 2400; ++i)
        phase.next();

    CHECK (phase.current() == Approx (0.5).margin (1e-6));

    // Playback starts where the song wants phase 0.9: no jump, a glide over 15 ms.
    phase.begin (1.0 / 4800, 0.9);
    double previous = phase.next(), most = 0;

    for (int i = 0; i < 2000; ++i)
    {
        const auto p = phase.next();
        auto d = p - previous;
        d -= std::round (d);
        most = std::max (most, std::abs (d));
        previous = p;
    }

    CHECK (most < 0.4 / 720 + 1.0 / 4800 + 1e-9);   // at most 0.4 cycles over 720 samples, plus its own motion
    CHECK (phase.remaining == 0);
}

TEST_CASE ("The cubic delay line keeps the highs at half a sample, and modulated reads don't click")
{
    constexpr double rate = 48000;
    const auto measure = [&] (double hz, bool cubic)
    {
        dsp::DelayLine line;
        line.prepare (64);
        double sum = 0, ref = 0;

        for (int n = 0; n < 9600; ++n)
        {
            const auto x = static_cast<float> (std::sin (2 * pi * hz * n / rate));
            line.push (x);
            const auto y = cubic ? line.readCubic (10.5f) : line.read (10.5f);

            if (n > 100)
            {
                sum += y * y;
                ref += x * x;
            }
        }

        return db (std::sqrt (sum / ref));
    };

    for (const double hz : { 1000.0, 5000.0, 10000.0 })
    {
        INFO (hz << " Hz");
        // Within 0.55 dB up to 10 kHz (-0.53 dB at 10 kHz, the most a 4-point cubic can do
        // half-way between samples); linear loses about 2 dB there.
        CHECK (measure (hz, true) > -0.55);
        CHECK (measure (hz, true) <= 0.01);
    }

    CHECK (measure (10000, false) < -1.5);

    // At whole samples it is exact.
    dsp::DelayLine line;
    line.prepare (64);
    for (int n = 0; n < 64; ++n) line.push (static_cast<float> (n));
    CHECK (line.readCubic (5) == 59.0f);
    CHECK (line.read (5) == 59.0f);

    // A 1 kHz sine read through a sweeping delay: no sample jumps more than the sweep allows.
    line.prepare (2048);
    float previous = 0, most = 0;

    for (int n = 0; n < 48000; ++n)
    {
        line.push (static_cast<float> (0.5 * std::sin (2 * pi * 1000 * n / rate)));
        const auto d = 48.0f + 400.0f * static_cast<float> (0.5 + 0.5 * std::sin (2 * pi * 2 * n / rate));
        const auto y = line.readCubic (d);
        if (n > 1000) most = std::max (most, std::abs (y - previous));
        previous = y;
    }

    CHECK (most < 0.5f * 2 * static_cast<float> (pi) * 1000 / 48000 * 1.2f);
}

TEST_CASE ("The trapezoidal all-pass passes every frequency and is -90 degrees at its corner")
{
    constexpr double rate = 48000;

    for (const double corner : { 100.0, 1000.0, 8000.0 })
        for (const double hz : { 50.0, 500.0, corner, 5000.0, 15000.0 })
        {
            dsp::AllpassStage stage;
            const auto g = dsp::tptGain (rate, corner);
            double sum = 0, ref = 0, inPhase = 0, quadrature = 0;

            for (int n = 0; n < 48000; ++n)
            {
                const auto w = 2 * pi * hz * n / rate;
                const auto y = stage.process (static_cast<float> (std::sin (w)), g);

                if (n >= 24000)
                {
                    sum += y * y;
                    ref += std::sin (w) * std::sin (w);
                    inPhase += y * std::sin (w);
                    quadrature += y * std::cos (w);
                }
            }

            INFO (hz << " Hz through a corner at " << corner);
            CHECK (std::abs (db (std::sqrt (sum / ref))) < 0.01);

            if (hz == corner)
                CHECK (std::atan2 (quadrature, inPhase) * 180 / pi == Approx (-90).margin (0.5));
        }

    // The second-order one is flat too, and -180 degrees at its centre.
    dsp::AllpassStage2 stage;
    const auto g = dsp::tptGain (rate, 1000);
    double sum = 0, ref = 0, inPhase = 0;

    for (int n = 0; n < 48000; ++n)
    {
        const auto x = std::sin (2 * pi * 1000 * n / rate);
        const auto y = stage.process (static_cast<float> (x), g, 2);
        if (n >= 24000) { sum += y * y; ref += x * x; inPhase += y * x; }
    }

    CHECK (std::abs (db (std::sqrt (sum / ref))) < 0.01);
    CHECK (inPhase / ref == Approx (-1).margin (0.001));
}

TEST_CASE ("The envelope follower's attack and release take as long as set, and steps land on the grid")
{
    constexpr double rate = 48000;
    dsp::EnvelopeFollower follower;
    follower.set (rate, 10, 100);

    // To 63% of a step in the attack time, back to 37% in the release time (within 10%).
    int rise = -1, fall = -1;

    for (int n = 0; n < 48000; ++n)
    {
        const auto v = follower.process (n < 24000 ? 1.0f : 0.0f);
        if (rise < 0 && v >= 1 - std::exp (-1.0f)) rise = n;
        if (n >= 24000 && fall < 0 && v <= std::exp (-1.0f)) fall = n - 24000;
    }

    CHECK (rise == Approx (480).epsilon (0.1));
    CHECK (fall == Approx (4800).epsilon (0.1));

    dsp::LevelTrigger trigger;
    CHECK (trigger.process (0.6f, 0.5f));
    CHECK_FALSE (trigger.process (0.7f, 0.5f));
    CHECK_FALSE (trigger.process (0.3f, 0.5f));
    CHECK (trigger.process (0.2f, 0.5f) == false);
    CHECK (trigger.process (0.8f, 0.5f));

    dsp::StepSequence steps;
    steps.count = 4;
    steps.values = { -1, -0.5f, 0.5f, 1 };

    for (int i = 0; i < 4; ++i)
    {
        CHECK (steps.at ((i + 0.01) / 4) == steps.values[static_cast<size_t> (i)]);
        CHECK (steps.at ((i + 0.99) / 4) == steps.values[static_cast<size_t> (i)]);
    }

    // Swing: the second step of a pair starts late; glide moves into the next step.
    steps.swing = 1;
    CHECK (steps.at (1.2 / 4) == -1.0f);
    CHECK (steps.at (1.4 / 4) == -0.5f);
    steps.swing = 0;
    steps.glide = 0.5f;
    CHECK (steps.at (0.75 / 4) == Approx (-0.75));
}

TEST_CASE ("A burst then a minute of silence leaves no denormal, NaN or infinity in a cascade or a feedback delay")
{
    constexpr double rate = 48000;
    dsp::AllpassCascade<12> cascade;
    dsp::DelayLine line;
    line.prepare (4800);
    const auto burst = noise (4800, 1);
    float feedback = 0, last = 0;
    const auto g = dsp::tptGain (rate, 300);

    for (int n = 0; n < 60 * 48000; ++n)
    {
        const auto x = n < 4800 ? burst[static_cast<size_t> (n)] : 0.0f;
        last = cascade.process (x + 0.9f * feedback, 12, g);
        feedback = dsp::flush (last);
        const auto d = line.readCubic (1000.5f);
        line.push (dsp::flush (x + 0.95f * d));
    }

    for (auto& s : cascade.stages)
    {
        CHECK (std::isfinite (s.s));
        CHECK (std::fpclassify (s.s) != FP_SUBNORMAL);
    }

    CHECK (std::isfinite (last));
    CHECK (std::all_of (line.buffer.begin(), line.buffer.end(), [] (float v) { return std::isfinite (v) && std::fpclassify (v) != FP_SUBNORMAL; }));
}

TEST_CASE ("The oversampler runs a block at two and four times the rate and reports its latency")
{
    for (const int factor : { 1, 2, 4 })
    {
        dsp::Oversampler oversampler;
        oversampler.prepare (factor, 256);
        CHECK (oversampler.getFactor() == factor);
        CHECK ((factor == 1 ? oversampler.latencySamples() == 0 : oversampler.latencySamples() > 0));

        juce::AudioBuffer<float> buffer (2, 1000);
        buffer.clear();
        size_t seen = 0;
        juce::dsp::AudioBlock<float> block (buffer);
        oversampler.process (block, [&] (juce::dsp::AudioBlock<float>& up) { seen += up.getNumSamples(); });
        CHECK (seen == static_cast<size_t> (1000 * factor));
    }
}

//==============================================================================
// Simple Phaser

TEST_CASE ("The Simple Phaser's notches for 4 and 12 stages sit where the stages put them, at every sample rate")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
        for (const int stages : { 4, 12 })
        {
            INFO (stages << " stages at " << rate);
            constexpr float corner = 1000;
            const auto notches = extremes (phaserResponse (rate, stages, corner, 0), rate, 20, 20000, true);
            REQUIRE (notches.size() == static_cast<size_t> (stages / 2));

            // Each stage turns -2 atan (tan (pi f / fs) / g): the sum is an odd multiple of 180
            // degrees at the notches.
            const auto g = dsp::tptGain (rate, corner);

            for (int k = 0; k < stages / 2; ++k)
            {
                const auto predicted = rate / pi * std::atan (g * std::tan ((2 * k + 1) * pi / (2 * stages)));
                CHECK (notches[static_cast<size_t> (k)] == Approx (predicted).epsilon (0.02));
            }
        }
}

TEST_CASE ("The Simple Phaser's feedback moves its peaks as predicted")
{
    constexpr double rate = 48000;
    const auto g = dsp::tptGain (rate, 1000);

    // The loop has a sample's delay, so the peaks are where the cascade's turn plus that
    // sample's is a whole turn (positive feedback) or half a turn (negative).
    const auto turn = [&] (double hz) { return 4 * -2 * std::atan (std::tan (pi * hz / rate) / g) - 2 * pi * hz / rate; };
    const auto solve = [&] (double target)
    {
        double lo = 20, hi = 20000;
        for (int i = 0; i < 100; ++i) { const auto mid = std::sqrt (lo * hi); (turn (mid) > target ? lo : hi) = mid; }
        return lo;
    };

    const auto between = solve (-2 * pi);
    const auto up = extremes (phaserResponse (rate, 4, 1000, 0.7f), rate, 100, 15000, false);
    REQUIRE (! up.empty());
    CHECK (std::any_of (up.begin(), up.end(), [&] (double hz) { return std::abs (hz / between - 1) < 0.02; }));

    const auto notch = solve (-pi);
    const auto down = extremes (phaserResponse (rate, 4, 1000, -0.7f), rate, 100, 15000, false);
    CHECK (std::any_of (down.begin(), down.end(), [&] (double hz) { return std::abs (hz / notch - 1) < 0.02; }));
}

TEST_CASE ("The Simple Phaser keeps the level when switched on, and stays stable and under full scale at full feedback")
{
    const auto in = pink (48000 * 10);
    const auto out = Harness (BuiltinEffectKind::phaser, {}).play (in);
    WARN ("Simple Phaser at its defaults changes pink noise by " << db (rms (out, 4800) / rms (in, 4800)) << " dB");
    CHECK (std::abs (db (rms (out, 4800) / rms (in, 4800))) < 1);

    for (const double feedback : { 0.99, -0.99 })
    {
        const auto loud = noise (48000 * 4, 1);
        const auto y = Harness (BuiltinEffectKind::phaser, { { "feedback", feedback }, { "stages", 4 }, { "rate", 2 } }).play (loud);
        CHECK (allNormal (y));
        float peak = 0;
        for (auto v : y) peak = std::max (peak, std::abs (v));
        WARN ("Simple Phaser, full-scale noise at feedback " << feedback << ": peak " << db (peak) << " dBFS");
        CHECK (peak < 1);
    }
}

TEST_CASE ("The Simple Phaser's synced sweep lands on the bar the same way in two renders, at 90 and 140 BPM")
{
    for (const double bpm : { 90.0, 140.0 })
    {
        INFO (bpm << " BPM");
        const auto bar = 4 * 60.0 / bpm;
        const auto input = noise (static_cast<int> (48000 * bar * 3), 0.5f, 7);
        const std::map<std::string, double> params { { "sync", syncIndex ("1/1") }, { "feedback", 0.5 }, { "stereo", 90 } };

        // One render from the start, another starting at bar 2 (a seek), fed the same sound from there.
        const auto a = Harness (BuiltinEffectKind::phaser, params, bpm).play (input);
        const auto offset = static_cast<size_t> (std::llround (48000 * bar));
        const std::vector<float> tail (input.begin() + static_cast<std::ptrdiff_t> (offset), input.end());
        const auto b = Harness (BuiltinEffectKind::phaser, params, bpm).play (tail, static_cast<double> (offset) / 48000);

        // From bar 3 on, after the glide and the filters have settled, they are the same.
        double diff = 0, level = 0;
        for (size_t i = offset; i < a.size(); ++i)
        {
            if (i < 2 * offset) continue;
            diff += std::pow (a[i] - b[i - offset], 2);
            level += std::pow (a[i], 2);
        }

        CHECK (db (std::sqrt (diff / level)) < -60);

        // A different tempo's sweep is somewhere else.
        const auto other = Harness (BuiltinEffectKind::phaser, params, bpm + 20).play (input);
        double apart = 0;
        for (size_t i = 2 * offset; i < a.size(); ++i) apart += std::pow (a[i] - other[i], 2);
        CHECK (db (std::sqrt (apart / level)) > -30);
    }
}

TEST_CASE ("The Simple Phaser's stereo setting offsets the right side's sweep")
{
    const auto input = noise (48000 * 2, 0.5f, 3);
    const auto l0 = Harness (BuiltinEffectKind::phaser, { { "rate", 1 }, { "stereo", 0 } }).play (input, 0, true, 0);
    const auto r0 = Harness (BuiltinEffectKind::phaser, { { "rate", 1 }, { "stereo", 0 } }).play (input, 0, true, 1);
    CHECK (l0 == r0);

    const auto l90 = Harness (BuiltinEffectKind::phaser, { { "rate", 1 }, { "stereo", 90 } }).play (input, 0, true, 0);
    const auto r90 = Harness (BuiltinEffectKind::phaser, { { "rate", 1 }, { "stereo", 90 } }).play (input, 0, true, 1);
    double diff = 0, level = 0;
    for (size_t i = 4800; i < l90.size(); ++i) { diff += std::pow (l90[i] - r90[i], 2); level += std::pow (l90[i], 2); }
    CHECK (db (std::sqrt (diff / level)) > -20);

    // The offset is a quarter cycle: the right side now is the left side a quarter second on (1 Hz).
    // The sweep sets the corner, so compare the corners the two sides are at.
    CHECK (effects::PhaserCore::cornerHz (100, 5, dsp::unipolar (dsp::lfoShape (1, 0.25))) == Approx (100 * std::exp2 (2.5)));
}

TEST_CASE ("Automating any Simple Phaser or Flanger parameter, at any speed, doesn't click")
{
    const auto input = sine (110, 0.5f, 48000 * 2);

    for (const auto kind : { BuiltinEffectKind::phaser, BuiltinEffectKind::flanger })
    {
        auto& info = effects::getEffectInfo (kind);
        const auto quiet = Harness (kind, {}).play (input);
        const auto baseline = maxStep (quiet, 4800);

        for (auto& p : info.params)
        {
            INFO (model::toString (kind) << " " << p.id);
            REQUIRE (p.isAutomatable());

            Harness h (kind, {});
            auto param = h.plugin->getAutomatableParameterByID (p.tracktionParam);
            REQUIRE (param != nullptr);

            // Jumps between its ends every 2400 samples (the fastest automation can move).
            std::vector<float> out;
            for (int part = 0; part < 20; ++part)
            {
                param->setParameter (static_cast<float> (part % 2 == 0 ? p.max : p.min), juce::sendNotificationSync);
                const std::vector<float> piece (input.begin() + part * 2400, input.begin() + (part + 1) * 2400);
                const auto y = h.play (piece, part * 2400 / 48000.0);
                out.insert (out.end(), y.begin(), y.end());
            }

            CHECK (allNormal (out));
            CHECK (maxStep (out, 4800) < std::max (0.12f, 3 * baseline));
        }
    }
}

TEST_CASE ("The Simple Phaser and Flanger leave no NaN, infinity or denormal after a burst and silence, and fit the CPU budget")
{
    for (const auto kind : { BuiltinEffectKind::phaser, BuiltinEffectKind::flanger })
    {
        auto input = noise (48000, 1);
        input.resize (48000 * 61, 0.0f);
        Harness h (kind, { { "feedback", kind == BuiltinEffectKind::phaser ? 0.99 : 95.0 } });
        const auto out = h.play (input);
        CHECK (allNormal (out));
        CHECK (std::abs (out.back()) < 1.0e-6f);

        // Per stereo instance, against one core: the budget is 0.5%. The DSP is optimised even in
        // Debug, except with MSVC and the sanitizers, where it is only checked loosely. The best
        // of three runs, as other work on the machine only ever slows it.
        const auto tenSeconds = noise (48000 * 10, 0.5f);
        double best = 1.0e9;

        for (int run = 0; run < 3; ++run)
        {
            Harness timed (kind, {});
            const auto start = std::chrono::steady_clock::now();
            timed.play (tenSeconds);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
        }

        const auto percent = 100 * best / 10;
        WARN (model::toString (kind) << ": " << percent << "% of one core (48 kHz, stereo)");
        CHECK (percent < (optimisedDsp ? 0.5 : 5));
    }
}

//==============================================================================
// Simple Flanger

TEST_CASE ("The Simple Flanger's comb sits at 1 / (2 d), its feedback rings where predicted")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
    {
        INFO (rate);
        const auto notches = extremes (flangerResponse (rate, 1, 0), rate, 100, 4000, true);
        REQUIRE (! notches.empty());
        CHECK (notches[0] == Approx (500).epsilon (0.02));
        CHECK (notches[1] == Approx (1500).epsilon (0.02));
    }

    // Positive feedback: peaks at multiples of 1 / d; negative at odd multiples of 1 / (2 d).
    const auto metallic = extremes (flangerResponse (48000, 1, 0.7f), 48000, 300, 3000, false);
    CHECK (std::any_of (metallic.begin(), metallic.end(), [] (double hz) { return std::abs (hz / 1000 - 1) < 0.02; }));
    // Only there: the loop is the comb's 1 ms, not the 3 ms the dry is late by.
    CHECK (metallic.size() <= 3);
    CHECK (std::none_of (metallic.begin(), metallic.end(), [] (double hz) { return std::abs (hz / 750 - 1) < 0.05; }));
    const auto hollow = extremes (flangerResponse (48000, 1, -0.7f), 48000, 300, 3000, false);
    CHECK (std::any_of (hollow.begin(), hollow.end(), [] (double hz) { return std::abs (hz / 500 - 1) < 0.02; }));
    CHECK (std::any_of (hollow.begin(), hollow.end(), [] (double hz) { return std::abs (hz / 1500 - 1) < 0.02; }));
}

TEST_CASE ("The Simple Flanger goes through zero: latency reported, the dry aligned, and a deep cancel without a click")
{
    constexpr double rate = 48000;
    effects::FlangerCore core;
    core.prepare (rate);
    CHECK (core.latencySamples() == 144);

    Harness h (BuiltinEffectKind::flanger, { { "throughZero", 1 } });
    CHECK (h.plugin->getLatencySeconds() == Approx (0.003));

    // An impulse with the sweep held at 1 ms: the dry comes out exactly the latency late, the
    // wet 1 ms after it.
    effects::FlangerCore::Settings s;
    s.depth = 0;
    s.feedback = 0;
    core.snap (s);
    std::vector<float> ir;
    for (int n = 0; n < 400; ++n) { float l = n == 0 ? 1.0f : 0.0f, r = l; core.process (l, r, 0, s); ir.push_back (l); }
    const auto loudest = std::max_element (ir.begin(), ir.end()) - ir.begin();
    CHECK (loudest == 144);
    CHECK (ir[144 + 48] == Approx (ir[144]));

    // Through zero, held at the zero point (depth 0: from -1 ms to +1 ms, zero half-way up, a
    // quarter into the triangle), the wet inverted: the two cancel.
    s.throughZero = 1;
    s.invertWet = true;
    core.prepare (rate);
    core.snap (s);
    const auto input = noise (48000, 0.5f, 9);
    std::vector<float> out;
    for (auto x : input) { float l = x, r = x; core.process (l, r, 0.25, s); out.push_back (l); }
    CHECK (db (rms (out, 4800) / rms (input, 4800)) < -40);

    // Sweeping through zero, not inverted: no click.
    s.invertWet = false;
    s.depth = 2;
    core.prepare (rate);
    core.snap (s);
    const auto low = sine (200, 0.5f, 96000);
    std::vector<float> swept;
    for (size_t n = 0; n < low.size(); ++n) { float l = low[n], r = l; core.process (l, r, static_cast<double> (n) / 48000, s); swept.push_back (l); }
    CHECK (maxStep (swept, 4800) < 0.05f);
    CHECK (allNormal (swept));
}

TEST_CASE ("The Simple Flanger keeps the level, stays under full scale at full feedback, and lands on the bar")
{
    const auto in = pink (48000 * 10);
    const auto out = Harness (BuiltinEffectKind::flanger, {}).play (in);
    // Its output is 3 ms late (the latency): compare levels, not samples.
    WARN ("Simple Flanger at its defaults changes pink noise by " << db (rms (out, 4800) / rms (in, 4800)) << " dB");
    CHECK (std::abs (db (rms (out, 4800) / rms (in, 4800))) < 1);

    for (const double feedback : { 95.0, -95.0 })
    {
        const auto y = Harness (BuiltinEffectKind::flanger, { { "feedback", feedback } }).play (noise (48000 * 4, 1));
        float peak = 0;
        for (auto v : y) peak = std::max (peak, std::abs (v));
        WARN ("Simple Flanger, full-scale noise at feedback " << feedback << "%: peak " << db (peak) << " dBFS");
        CHECK (allNormal (y));
        CHECK (peak < 1);
    }

    for (const double bpm : { 90.0, 140.0 })
    {
        const auto bar = 4 * 60.0 / bpm;
        const auto input = noise (static_cast<int> (48000 * bar * 3), 0.5f, 11);
        const std::map<std::string, double> params { { "sync", syncIndex ("1/1") } };
        const auto a = Harness (BuiltinEffectKind::flanger, params, bpm).play (input);
        const auto offset = static_cast<size_t> (std::llround (48000 * bar));
        const std::vector<float> tail (input.begin() + static_cast<std::ptrdiff_t> (offset), input.end());
        const auto b = Harness (BuiltinEffectKind::flanger, params, bpm).play (tail, static_cast<double> (offset) / 48000);
        double diff = 0, level = 0;
        for (size_t i = 2 * offset; i < a.size(); ++i) { diff += std::pow (a[i] - b[i - offset], 2); level += std::pow (a[i], 2); }
        CHECK (db (std::sqrt (diff / level)) < -60);
    }
}

//==============================================================================
// The effects in songs

TEST_CASE ("The phaser and flanger are in the catalogue, every parameter automatable, with their presets")
{
    for (const auto kind : { BuiltinEffectKind::phaser, BuiltinEffectKind::flanger })
    {
        auto& info = effects::getEffectInfo (kind);
        CHECK (info.params.size() == 8);

        for (auto& p : info.params)
            CHECK (p.isAutomatable());
    }

    auto json = effects::catalogueToJson();
    CHECK (json["phaser"]["params"]["sync"]["choices"][0] == "off");
    CHECK (json["flanger"]["params"]["sync"]["default"] == syncIndex ("1/1"));

    // Every factory preset loads into the effect.
    auto edit = tracktion::Edit::createSingleTrackEdit (test::getEngine());
    const auto& presets = presets::factory();

    for (const auto* kind : { "phaser", "flanger" })
    {
        REQUIRE (presets.contains (kind));
        CHECK (presets[kind].size() == 8);

        for (auto& preset : presets[kind])
        {
            INFO (kind << ": " << preset["name"].get<std::string>());
            model::BuiltinEffect effect;
            effect.id = "fx";
            effect.kind = juce::String (kind) == "phaser" ? BuiltinEffectKind::phaser : BuiltinEffectKind::flanger;

            for (auto& [id, value] : preset["params"].items())
                effect.params[id] = value.get<double>();

            CHECK_NOTHROW (effects::createEffect (*edit, effect));
        }
    }

    // Today's two phaser presets are as they were.
    CHECK (presets["phaser"][0] == Json::parse (R"({ "name": "Slow sweep", "params": { "depth": 5, "rate": 0.2, "feedback": 0.6 } })"));
    CHECK (presets["phaser"][1] == Json::parse (R"({ "name": "Fast", "params": { "depth": 4, "rate": 2, "feedback": 0.5 } })"));
}

TEST_CASE ("A song saved with the old phaser loads into the Simple Phaser, bypass and all")
{
    // Rate 0 held the old phaser still; the new one's slowest sweep is 0.01 Hz.
    const auto file = test::tempDir() / "old-phaser.json";
    {
        std::ofstream out (file);
        out << R"({ "schemaVersion": 5, "tempo": 120, "channels": [], "patterns": [],
                    "playlist": { "rows": [], "clips": [] },
                    "mixer": { "inserts": [ { "id": "master" }, { "id": "bus", "effects": [
                        { "type": "builtin", "id": "ph", "kind": "phaser", "params": { "depth": 5, "rate": 0, "feedback": 0.7 } },
                        { "type": "builtin", "id": "off", "kind": "phaser", "bypass": true, "params": { "depth": 3, "rate": 1.5, "feedback": 0.2 } } ] } ] } })";
    }

    const auto project = model::loadProject (file);
    auto compiled = compileProject (test::getEngine(), project, { test::tempDir(), tracktion::Edit::forRendering });
    auto* plugin = compiled.plugins.at ("effect:bus/ph");
    CHECK (plugin->getPluginType() == "groovekitPhaser");
    CHECK (plugin->getAutomatableParameterByID ("rate")->getCurrentValue() == Approx (0.01));
    CHECK (plugin->getAutomatableParameterByID ("depth")->getCurrentValue() == Approx (5));
    CHECK (plugin->getAutomatableParameterByID ("feedback")->getCurrentValue() == Approx (0.7));
    // What it didn't have takes the defaults that sound like it: 4 stages from 100 Hz, mono.
    CHECK (plugin->getAutomatableParameterByID ("stages")->getCurrentValue() == Approx (1));
    CHECK (plugin->getAutomatableParameterByID ("frequency")->getCurrentValue() == Approx (100));
    CHECK (plugin->getAutomatableParameterByID ("stereo")->getCurrentValue() == Approx (0));
    CHECK (plugin->getAutomatableParameterByID ("sync")->getCurrentValue() == Approx (0));

    CHECK_FALSE (compiled.plugins.at ("effect:bus/off")->isEnabled());
    CHECK (plugin->isEnabled());
}

TEST_CASE ("The Simple Phaser re-prepared at another sample rate keeps its notches")
{
    Harness h (BuiltinEffectKind::phaser, { { "depth", 0 }, { "frequency", 1000 }, { "feedback", 0 } }, 120, 44100);
    h.plugin->baseClassDeinitialise();
    h.rate = 96000;
    h.plugin->baseClassInitialise ({ tracktion::TimePosition(), 96000, 512 });

    std::vector<float> impulse (16384, 0.0f);
    impulse[0] = 1;
    const auto ir = h.play (impulse);
    const auto notches = extremes (ir, 96000, 20, 20000, true);
    REQUIRE (notches.size() == 2);
    const auto g = dsp::tptGain (96000, 1000);
    CHECK (notches[0] == Approx (96000 / pi * std::atan (g * std::tan (pi / 8))).epsilon (0.02));
}
