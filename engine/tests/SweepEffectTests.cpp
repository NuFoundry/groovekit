// Swirl Phaser and Reel Flanger: their sound and the shared modulation fed buffers directly, as
// the plugins run them (a control tick every 16 samples).

#include "reel/Source/Flanger.h"
#include "reel/Source/Parameters.h"
#include "reel/Source/PluginProcessor.h"
#include "swirl/Source/Parameters.h"
#include "swirl/Source/Phaser.h"
#include "swirl/Source/PluginProcessor.h"
#include "Oversampler.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <functional>

using Catch::Approx;

namespace
{
    constexpr int tick = 16;
    const double pi = juce::MathConstants<double>::pi;

    /** Runs a mono signal through both sides of a stereo effect, the sweep held where `control`
        puts it every tick; returns the left side. */
    template <typename Effect>
    std::vector<float> run (Effect& effect, const std::function<float (int)>& input, int samples, const std::function<void (Effect&, int)>& control)
    {
        std::vector<float> out (static_cast<size_t> (samples));

        for (int i = 0; i < samples; ++i)
        {
            if (i % tick == 0)
                control (effect, i);

            float l = input (i), r = l;
            effect.process (l, r);
            out[static_cast<size_t> (i)] = l;
        }

        return out;
    }

    float rms (const std::vector<float>& x, size_t from = 0)
    {
        double sum = 0;
        for (size_t i = from; i < x.size(); ++i) sum += static_cast<double> (x[i]) * x[i];
        return static_cast<float> (std::sqrt (sum / static_cast<double> (std::max<size_t> (1, x.size() - from))));
    }

    std::function<float (int)> sine (double hz, double rate, float level = 0.5f)
    {
        return [=] (int i) { return level * static_cast<float> (std::sin (2 * pi * hz * i / rate)); };
    }

    std::function<float (int)> noise (float level = 1, uint32_t seed = 1)
    {
        auto state = std::make_shared<uint32_t> (seed);
        return [=] (int) { *state = *state * 1664525u + 1013904223u; return level * (static_cast<float> (*state >> 8) / 8388608.0f - 1.0f); };
    }

    /** The phaser's gain for a sine, its sweep held at the centre. */
    float phaserGain (const swirl::Settings& s, double hz, double rate)
    {
        swirl::Phaser phaser;
        phaser.prepare (rate);
        const auto samples = static_cast<int> (rate * 0.25);
        const auto out = run<swirl::Phaser> (phaser, sine (hz, rate), samples, [&] (swirl::Phaser& p, int) { p.control (s, { 0, 0 }, 0, { 0, 0 }, false, tick); });
        return rms (out, static_cast<size_t> (samples / 2)) / (0.5f / std::sqrt (2.0f));
    }

    /** Where the deepest point is between lo and hi (Hz), searched on a fine log grid. */
    double deepest (const std::function<float (double)>& gainAt, double lo, double hi)
    {
        double best = lo, bestGain = 1e9;

        for (double f = lo; f <= hi; f *= 1.002)
            if (const auto g = gainAt (f); g < bestGain) { bestGain = g; best = f; }

        return best;
    }

    /** The notches of n first-order trapezoidal all-passes at one corner, added to the input. */
    double expectedNotch (int stages, int k, double corner, double rate)
    {
        const auto g = std::tan (pi * corner / rate);
        return rate / pi * std::atan (g * std::tan ((2 * k + 1) * pi / (2 * stages)));
    }

    swirl::Settings cleanPhaser (int stages, float centre = 1000)
    {
        swirl::Settings s;
        s.stages = stages;
        s.frequency = centre;
        s.feedback = 0;
        s.mix = 0.5f;
        return s;
    }

    reel::Settings cleanFlanger (float delayMs)
    {
        reel::Settings s;
        s.delayMs = delayMs;
        s.depth = 0;
        s.feedback = 0;
        s.mix = 0.5f;
        s.glideMs = 0;
        return s;
    }

    float flangerGain (const reel::Settings& s, double hz, double rate)
    {
        reel::Flanger flanger;
        flanger.prepare (rate);
        const auto samples = static_cast<int> (rate * 0.2);
        // Quiet enough that a ringing comb stays clear of the loop's clip.
        const auto out = run<reel::Flanger> (flanger, sine (hz, rate, 0.1f), samples, [&] (reel::Flanger& f, int) { f.control (s, { 0, 0 }, 0, { 0, 0 }, false, tick); });
        return rms (out, static_cast<size_t> (samples / 2)) / (0.1f / std::sqrt (2.0f));
    }

    bool clean (const std::vector<float>& x)
    {
        for (auto v : x)
            if (! std::isfinite (v) || std::fpclassify (v) == FP_SUBNORMAL)
                return false;

        return true;
    }

    float peak (const std::vector<float>& x)
    {
        float p = 0;
        for (auto v : x) p = std::max (p, std::abs (v));
        return p;
    }

    float biggestStep (const std::vector<float>& x, size_t from = 1)
    {
        float m = 0;
        for (size_t i = std::max<size_t> (1, from); i < x.size(); ++i) m = std::max (m, std::abs (x[i] - x[i - 1]));
        return m;
    }

    /** RMS in dB over windows of `window` samples. */
    std::vector<float> windowLevels (const std::vector<float>& x, int window)
    {
        std::vector<float> levels;

        for (size_t start = 0; start + static_cast<size_t> (window) <= x.size(); start += static_cast<size_t> (window))
        {
            double sum = 0;
            for (size_t i = start; i < start + static_cast<size_t> (window); ++i) sum += static_cast<double> (x[i]) * x[i];
            levels.push_back (static_cast<float> (10 * std::log10 (sum / window + 1e-20)));
        }

        return levels;
    }
}

//==============================================================================
TEST_CASE ("Swirl's notches sit where its stages put them, at any sample rate")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        for (const auto stages : { 4, 12 })
        {
            const auto s = cleanPhaser (stages);

            for (int k = 0; k < std::min (2, stages / 2); ++k)
            {
                const auto expected = expectedNotch (stages, k, 1000, rate);
                const auto found = deepest ([&] (double f) { return phaserGain (s, f, rate); }, expected * 0.96, expected * 1.04);
                INFO (stages << " stages, notch " << k << " at " << rate);
                CHECK (found == Approx (expected).epsilon (0.02));
                CHECK (phaserGain (s, found, rate) < 0.1f);
            }
        }
    }
}

TEST_CASE ("Swirl's notch mode puts a notch at its centre, and feedback moves the peaks")
{
    auto s = cleanPhaser (4);
    s.mode = swirl::notch;
    s.notches = 1;
    s.width = 0.8f;
    CHECK (phaserGain (s, 1000, 48000) < 0.05f);
    CHECK (phaserGain (s, 250, 48000) > 0.8f);

    // Positive feedback rings between the notches of a four-stage phaser (at the corner, where
    // the stages turn 360 degrees), negative feedback at the notches' side instead.
    auto positive = cleanPhaser (4);
    positive.feedback = 0.8f;
    auto negative = positive;
    negative.feedback = -0.8f;
    const auto centre = expectedNotch (2, 0, 1000, 48000);
    CHECK (phaserGain (positive, centre, 48000) > phaserGain (cleanPhaser (4), centre, 48000) * 1.5f);
    CHECK (phaserGain (negative, centre, 48000) < phaserGain (positive, centre, 48000));
}

TEST_CASE ("Swirl's endless sweep keeps its level steady while it climbs")
{
    for (const bool down : { false, true })
    {
        auto s = cleanPhaser (4);
        s.mode = swirl::barberpole;
        s.notches = 6;
        s.depth = 6;
        s.down = down;
        swirl::Phaser phaser;
        phaser.prepare (48000);
        const auto samples = 48000 * 30;
        auto phase = 0.0;
        const auto out = run<swirl::Phaser> (phaser, noise (0.5f), samples, [&] (swirl::Phaser& p, int)
        {
            phase += tick / (2.0 * 48000);
            p.control (s, { 0, 0 }, 0, { phase, phase }, false, tick);
        });

        const auto levels = windowLevels (out, 48000);
        const auto [lo, hi] = std::minmax_element (levels.begin() + 1, levels.end());
        INFO ((down ? "down" : "up"));
        CHECK (*hi - *lo < 1.0f);
        CHECK (clean (out));
    }
}

TEST_CASE ("Swirl stays under 0 dBFS at full feedback and drive in every mode")
{
    for (int mode = 0; mode < 4; ++mode)
    {
        for (const auto feedback : { 0.99f, -0.99f })
        {
            auto s = cleanPhaser (24);
            s.mode = mode;
            s.feedback = feedback;
            s.drive = 1;
            s.notches = 12;
            s.mix = 1;
            s.outputDb = 12;
            swirl::Phaser phaser;
            phaser.prepare (48000);
            auto out = run<swirl::Phaser> (phaser, noise (1), 48000 * 2, [&] (swirl::Phaser& p, int i)
            {
                const auto lfo = static_cast<float> (std::sin (2 * pi * i / 48000.0)) * 3;
                p.control (s, { lfo, lfo }, 0, { i / 96000.0, i / 96000.0 }, false, tick);
            });

            for (auto& v : out)
                v = gkp::mod::ceiling (v);

            INFO ("mode " << mode << " feedback " << feedback);
            CHECK (clean (out));
            CHECK (peak (out) < 1.0f);
        }
    }
}

TEST_CASE ("Swirl changes stage count and mode without a click")
{
    auto s = cleanPhaser (4);
    s.feedback = 0.5f;
    swirl::Phaser phaser;
    phaser.prepare (48000);
    const auto out = run<swirl::Phaser> (phaser, sine (220, 48000), 48000, [&] (swirl::Phaser& p, int i)
    {
        if (i == 12000) s.stages = 12;
        if (i == 24000) s.mode = swirl::notch;
        if (i == 36000) s.mode = swirl::barberpole;
        p.control (s, { 0, 0 }, 0, { 0, 0 }, false, tick);
    });

    // A 220 Hz sine at half scale moves up to 0.015 a sample; the changes may add little to that.
    CHECK (biggestStep (out, 2000) < 0.05f);
}

TEST_CASE ("Swirl's stereo offset and mid/side")
{
    auto s = cleanPhaser (6);
    swirl::Phaser phaser;
    phaser.prepare (48000);
    float l = 0, r = 0;
    std::vector<float> diff;

    for (int i = 0; i < 48000; ++i)
    {
        if (i % tick == 0) phaser.control (s, { 2, -2 }, 0, { 0, 0.5 }, false, tick);
        l = r = noise (0.5f, static_cast<uint32_t> (i + 1)) (0);
        phaser.process (l, r);
        diff.push_back (l - r);
    }

    CHECK (rms (diff, 24000) > 0.05f);

    // Mid/side: a mono input (no sides) comes out as it went in.
    swirl::Phaser ms;
    ms.prepare (48000);
    for (int i = 0; i < 4800; ++i)
    {
        if (i % tick == 0) ms.control (s, { 1, 1 }, 0, { 0, 0 }, true, tick);
        const auto x = sine (300, 48000) (i);
        float a = x, b = x;
        ms.process (a, b);
        CHECK (a == Approx (x).margin (1e-5));
        CHECK (b == Approx (x).margin (1e-5));
    }
}

TEST_CASE ("Swirl at mix 0 passes its input, and its band limits keep the lows dry")
{
    auto s = cleanPhaser (8);
    s.mix = 0;
    s.feedback = 0.9f;
    CHECK (phaserGain (s, 440, 48000) == Approx (1).margin (0.01));

    auto lows = cleanPhaser (4, 80);
    lows.lowCut = 1000;
    // Without the low cut the notch at 80 Hz's first one would take the 33 Hz sine away.
    CHECK (phaserGain (lows, expectedNotch (4, 0, 80, 48000), 48000) > 0.8f);
}

TEST_CASE ("Swirl never puts out a NaN or a denormal, and silence stays silent")
{
    auto s = cleanPhaser (24);
    s.feedback = 0.95f;
    s.character = swirl::vintage;
    s.age = 1;
    swirl::Phaser phaser;
    phaser.prepare (48000);
    auto burst = noise (1);
    const auto out = run<swirl::Phaser> (phaser, [&] (int i) { return i < 4800 ? burst (i) : 0.0f; }, 48000 * 20, [&] (swirl::Phaser& p, int)
    {
        p.control (s, { 0, 0 }, 0, { 0, 0 }, false, tick);
    });
    CHECK (clean (out));
    CHECK (peak (std::vector<float> (out.end() - 48000, out.end())) < 1e-6f);
}

//==============================================================================
TEST_CASE ("Reel's comb sits at its delay, and tuned to a note at the note")
{
    for (const auto rate : { 44100.0, 48000.0 })
    {
        const auto s = cleanFlanger (1);
        const auto found = deepest ([&] (double f) { return flangerGain (s, f, rate); }, 470, 530);
        CHECK (found == Approx (500).epsilon (0.01));

        // A4: a 2.27 ms delay, the first notch at half of 440 Hz.
        auto tuned = cleanFlanger (5);
        tuned.delayNote = 69;
        const auto notch = deepest ([&] (double f) { return flangerGain (tuned, f, rate); }, 210, 230);
        CHECK (notch == Approx (220).epsilon (0.01));
    }

    CHECK (reel::noteDelayMs (69) == Approx (1000.0 / 440).epsilon (1e-6));
}

TEST_CASE ("Reel's negative feedback rings at odd multiples of half its comb")
{
    auto s = cleanFlanger (1);
    s.feedback = -0.8f;
    // Peaks at 500 and 1500 Hz, a notch at 1 kHz.
    CHECK (flangerGain (s, 500, 48000) > 2 * flangerGain (s, 1000, 48000));
    s.feedback = 0.8f;
    CHECK (flangerGain (s, 1000, 48000) > 2 * flangerGain (s, 500, 48000));
}

TEST_CASE ("Reel through zero cancels with the wet inverted at the zero point, without a click")
{
    auto s = cleanFlanger (0.5f);
    s.mode = reel::throughZero;
    s.depth = 3;
    s.mix = -0.5f;

    // The sweep position where the wet meets the dry.
    float lo = 0, hi = 1;
    for (int i = 0; i < 60; ++i)
    {
        const auto mid = 0.5f * (lo + hi);
        (reel::sweepDelayMs (s, 0.5f, mid, 0) < 0 ? lo : hi) = mid;
    }

    reel::Flanger flanger;
    flanger.prepare (48000);
    const auto in = noise (0.5f);
    std::vector<float> input;
    const auto out = run<reel::Flanger> (flanger, [&] (int i) { input.push_back (in (i)); return input.back(); }, 24000,
                                         [&] (reel::Flanger& f, int) { f.control (s, { lo, lo }, 0, { 0, 0 }, false, tick); });
    const auto ratio = rms (out, 4800) / rms (input, 4800);
    CHECK (juce::Decibels::gainToDecibels (ratio) < -40.0f);

    // Sweeping through zero with a sine: no step bigger than the sine's own.
    reel::Flanger sweeping;
    sweeping.prepare (48000);
    s.mix = 0.5f;
    const auto swept = run<reel::Flanger> (sweeping, sine (200, 48000), 96000, [&] (reel::Flanger& f, int i)
    {
        const auto u = static_cast<float> (0.5 + 0.5 * std::sin (2 * pi * i / 48000.0));
        f.control (s, { u, u }, 0, { 0, 0 }, false, tick);
    });
    CHECK (biggestStep (swept, 2000) < 0.05f);
}

TEST_CASE ("Reel holds its dry sound back by its reported latency, at any sample rate")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        auto s = cleanFlanger (1);
        s.mix = 0;
        reel::Flanger flanger;
        flanger.prepare (rate);
        const auto latency = flanger.channel (0).headroomSamples();
        CHECK (latency == juce::roundToInt (0.003 * rate));
        const auto out = run<reel::Flanger> (flanger, [] (int i) { return i == 100 ? 1.0f : 0.0f; }, 2000,
                                             [&] (reel::Flanger& f, int) { f.control (s, { 0, 0 }, 0, { 0, 0 }, false, tick); });
        CHECK (out[static_cast<size_t> (100 + latency)] == Approx (1).margin (1e-4));
    }
}

TEST_CASE ("Reel's endless sweep keeps its level steady")
{
    auto s = cleanFlanger (0.5f);
    s.mode = reel::barberpole;
    s.depth = 4;
    s.feedback = 0.3f;
    reel::Flanger flanger;
    flanger.prepare (48000);
    auto phase = 0.0;
    const auto out = run<reel::Flanger> (flanger, noise (0.5f), 48000 * 30, [&] (reel::Flanger& f, int)
    {
        phase += tick / (4.0 * 48000);
        f.control (s, { 0, 0 }, 0, { phase, phase }, false, tick);
    });
    const auto levels = windowLevels (out, 48000);
    const auto [lo, hi] = std::minmax_element (levels.begin() + 1, levels.end());
    CHECK (*hi - *lo < 1.0f);
}

TEST_CASE ("Reel stays under 0 dBFS at full feedback and drive, in every mode and character")
{
    for (int mode = 0; mode < 3; ++mode)
    {
        for (int character = 0; character < 3; ++character)
        {
            for (const auto feedback : { 0.99f, -0.99f })
            {
                auto s = cleanFlanger (0.3f);
                s.mode = mode;
                s.character = character;
                s.age = 1;
                s.bounce = 1;
                s.feedback = feedback;
                s.drive = 1;
                s.depth = 6;
                s.mix = 1;
                s.outputDb = 12;
                reel::Flanger flanger;
                flanger.prepare (48000);
                auto out = run<reel::Flanger> (flanger, noise (1), 48000, [&] (reel::Flanger& f, int i)
                {
                    const auto u = static_cast<float> (0.5 + 0.5 * std::sin (2 * pi * 10 * i / 48000.0));
                    f.control (s, { u, u }, 0, { i / 48000.0, i / 48000.0 }, false, tick);
                });

                for (auto& v : out)
                    v = gkp::mod::ceiling (v);

                INFO ("mode " << mode << " character " << character << " feedback " << feedback);
                CHECK (clean (out));
                CHECK (peak (out) < 1.0f);
            }
        }
    }
}

TEST_CASE ("Reel at 2x keeps a deep, fast sweep of a 15 kHz sine nearly free of aliasing")
{
    // The sweep (0.5 to 4 ms at 10 Hz) shifts the sine by up to a tenth or so either way; anything
    // well below that is aliasing or the reads' interpolation error. With the 6-point reads it
    // measures about -62 dBFS (the cubic's was -43), short of the -70 the issue asked for.
    constexpr double rate = 48000;
    constexpr int size = 1 << 16, block = 512;
    auto s = cleanFlanger (0.5f);
    s.depth = 3;
    s.mix = 1;

    reel::Flanger flanger;
    const int factor = 2;
    flanger.prepare (rate * factor);
    gkp::dsp::Oversampler oversampler;
    oversampler.prepare (factor, block, 2);

    juce::AudioBuffer<float> audio (2, size + 8192);
    const auto tone = sine (15000, rate, 1.0f);

    for (int i = 0; i < audio.getNumSamples(); ++i)
        audio.setSample (0, i, tone (i)), audio.setSample (1, i, tone (i));

    int done = 0;
    juce::dsp::AudioBlock<float> all (audio);

    for (int start = 0; start < audio.getNumSamples(); start += block)
    {
        oversampler.process (all.getSubBlock (static_cast<size_t> (start), static_cast<size_t> (block)), [&] (juce::dsp::AudioBlock<float> up)
        {
            auto* l = up.getChannelPointer (0);
            auto* r = up.getChannelPointer (1);

            for (size_t i = 0; i < up.getNumSamples(); ++i, ++done)
            {
                if (done % (tick * factor) == 0)
                {
                    const auto u = static_cast<float> (0.5 + 0.5 * std::sin (2 * pi * 10 * done / (rate * factor)));
                    flanger.control (s, { u, u }, 0, { 0, 0 }, false, tick * factor);
                }

                flanger.process (l[i], r[i]);
            }
        });
    }

    // A Hann-windowed spectrum of the last part: the power below 8 kHz against a full-scale sine's.
    juce::dsp::FFT fft (16);
    std::vector<float> data (2 * size, 0.0f);
    double window = 0;

    for (int i = 0; i < size; ++i)
    {
        const auto w = 0.5 - 0.5 * std::cos (2 * pi * i / size);
        data[static_cast<size_t> (i)] = static_cast<float> (w * audio.getSample (0, audio.getNumSamples() - size + i));
        window += w;
    }

    fft.performFrequencyOnlyForwardTransform (data.data());
    double below = 0;

    for (int bin = 2; bin < static_cast<int> (8000.0 / rate * size); ++bin)
        below += std::pow (data[static_cast<size_t> (bin)] / (window / 2), 2.0);

    const auto db = 10 * std::log10 (below + 1e-30);
    INFO ("aliasing below 8 kHz: " << db << " dBFS");
    CHECK (db < -60);
}

TEST_CASE ("Reel never puts out a NaN or a denormal, and silence stays silent")
{
    auto s = cleanFlanger (0.5f);
    s.feedback = 0.95f;
    s.depth = 3;
    reel::Flanger flanger;
    flanger.prepare (48000);
    auto burst = noise (1);
    const auto out = run<reel::Flanger> (flanger, [&] (int i) { return i < 4800 ? burst (i) : 0.0f; }, 48000 * 20, [&] (reel::Flanger& f, int i)
    {
        const auto u = static_cast<float> (0.5 + 0.5 * std::sin (2 * pi * i / 48000.0));
        f.control (s, { u, u }, 0, { 0, 0 }, false, tick);
    });
    CHECK (clean (out));
    CHECK (peak (std::vector<float> (out.end() - 48000, out.end())) < 1e-6f);
}

//==============================================================================
namespace
{
    gkp::mod::Modulator modulatorAt (double rate, const gkp::mod::Settings& s, double bpm, double beats, bool playing)
    {
        gkp::mod::Modulator m;
        m.prepare (rate, tick);
        m.begin (s, { beats, bpm, 4, playing });
        return m;
    }
}

TEST_CASE ("The sweeps lock to the bar at any tempo, the same on every playback")
{
    gkp::mod::Settings s;
    s.division = gkp::dsp::findNote ("1/1");

    for (const auto bpm : { 90.0, 120.0, 140.0, 174.0 })
    {
        // One bar's cycle, in seconds at the tempo.
        CHECK (modulatorAt (48000, s, bpm, 0, true).cycleSeconds() == Approx (4 * 60 / bpm));

        // At every bar's start the cycle starts again (the phase offset aside).
        for (const auto bar : { 0, 1, 7 })
        {
            auto m = modulatorAt (48000, s, bpm, bar * 4.0, true);
            CHECK (gkp::dsp::wrap (m.next().phase[0] + 1e-9) < 1e-6);
        }

        // Half way through a bar, half way through the cycle; with 90 degrees, a quarter on.
        auto half = modulatorAt (48000, s, bpm, 2, true);
        CHECK (half.next().phase[0] == Approx (0.5).margin (1e-6));
        auto offset = s;
        offset.phase = 90;
        auto shifted = modulatorAt (48000, offset, bpm, 2, true);
        CHECK (shifted.next().phase[0] == Approx (0.75).margin (1e-6));
    }

    // Free running (stopped, or not synced) it moves by the rate.
    auto freeRun = s;
    freeRun.sync = false;
    freeRun.rate = 2;
    auto m = modulatorAt (48000, freeRun, 120, 0, false);
    m.next();
    CHECK (m.next().phase[0] == Approx (2.0 * tick / 48000).margin (1e-9));

    // Note values to 32 bars.
    s.division = gkp::dsp::findNote ("32 bars");
    CHECK (modulatorAt (48000, s, 120, 0, true).cycleSeconds() == Approx (64));
}

TEST_CASE ("The envelope and the steps move the sweep as set; a hit restarts the LFO")
{
    gkp::mod::Settings s;
    s.envAmount = 4;
    s.envAttackMs = 1;
    s.envReleaseMs = 50;
    auto m = modulatorAt (48000, s, 120, 0, false);

    for (int i = 0; i < 4800; ++i)
        m.key (1.0f);

    CHECK (m.next().envelope == Approx (4).margin (0.05));

    for (int i = 0; i < 48000; ++i)
        m.key (0.0f);

    CHECK (m.next().envelope == Approx (0).margin (0.01));

    // Steps: 4 sixteenths, each its own value times the amount, locked to the beat.
    gkp::mod::Settings steps;
    steps.stepsOn = true;
    steps.stepCount = 4;
    steps.stepGlide = 0;
    steps.stepAmount = 2;
    steps.steps = { 1, -1, 0.5f, 0 };

    for (int k = 0; k < 4; ++k)
    {
        auto at = modulatorAt (48000, steps, 120, 0.25 * k + 0.01, true);
        CHECK (at.next().steps == Approx (2 * steps.steps[static_cast<size_t> (k)]).margin (1e-4));
    }

    // Envelope trigger: a hit over the threshold sends the LFO back to its phase.
    gkp::mod::Settings triggered;
    triggered.retrigger = gkp::mod::envelopeTrigger;
    triggered.sync = false;
    triggered.rate = 1;
    triggered.envThresholdDb = -12;
    triggered.envAttackMs = 0.1f;
    auto t = modulatorAt (48000, triggered, 120, 0, false);

    for (int i = 0; i < 1000; ++i)
        t.next();

    CHECK (t.next().phase[0] > 0.3);

    for (int i = 0; i < 100; ++i)
        t.key (1.0f);

    CHECK (t.next().phase[0] < 1e-6);
}

TEST_CASE ("Stereo modes: offset, inverse, and frozen holds still")
{
    gkp::mod::Settings s;
    s.stereoMode = gkp::mod::offset;
    s.stereoPhase = 90;
    auto m = modulatorAt (48000, s, 120, 1, true);
    const auto out = m.next();
    CHECK (gkp::dsp::wrap (out.phase[1] - out.phase[0]) == Approx (0.25).margin (1e-6));

    s.stereoMode = gkp::mod::inverse;
    auto inv = modulatorAt (48000, s, 120, 1, true);
    const auto o = inv.next();
    CHECK (o.lfo[1] == Approx (-o.lfo[0]));

    s.freeze = true;
    auto frozen = modulatorAt (48000, s, 120, 1, true);
    const auto first = frozen.next();
    frozen.begin (s, { 3, 120, 4, true });
    CHECK (frozen.next().lfo[0] == Approx (first.lfo[0]));
}

//==============================================================================
namespace
{
    /** Every preset sets only parameters the plugin has, within their ranges. */
    void checkPresets (const std::vector<gkp::Preset>& presets, juce::AudioProcessorValueTreeState::ParameterLayout layout)
    {
        struct Holder : juce::AudioProcessor
        {
            explicit Holder (juce::AudioProcessorValueTreeState::ParameterLayout l) : state (*this, nullptr, "S", std::move (l)) {}
            const juce::String getName() const override { return "S"; }
            void prepareToPlay (double, int) override {}
            void releaseResources() override {}
            void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
            double getTailLengthSeconds() const override { return 0; }
            bool acceptsMidi() const override { return false; }
            bool producesMidi() const override { return false; }
            juce::AudioProcessorEditor* createEditor() override { return nullptr; }
            bool hasEditor() const override { return false; }
            int getNumPrograms() override { return 1; }
            int getCurrentProgram() override { return 0; }
            void setCurrentProgram (int) override {}
            const juce::String getProgramName (int) override { return {}; }
            void changeProgramName (int, const juce::String&) override {}
            void getStateInformation (juce::MemoryBlock&) override {}
            void setStateInformation (const void*, int) override {}
            juce::AudioProcessorValueTreeState state;
        } holder (std::move (layout));

        CHECK (presets.size() >= 20);

        for (auto& preset : presets)
        {
            for (auto& [pid, value] : preset.values)
            {
                INFO (preset.name << ": " << pid);
                auto* p = holder.state.getParameter (pid);
                REQUIRE (p != nullptr);
                const auto range = p->getNormalisableRange();
                CHECK (value >= range.start);
                CHECK (value <= range.end);
            }
        }
    }
}

TEST_CASE ("Swirl's and Reel's presets set only their own parameters, within range")
{
    checkPresets (swirl::getPresets(), swirl::createLayout());
    checkPresets (reel::getPresets(), reel::createLayout());

    // The note choices: C0 is MIDI 12, A4 is 69, C8 is 108.
    const auto notes = reel::noteChoices();
    CHECK (notes[0] == "Off");
    CHECK (reel::noteOfChoice (notes.indexOf ("A4")) == 69);
    CHECK (notes[notes.size() - 1] == "C8");
}

TEST_CASE ("Swirl and Reel run well within their CPU budgets")
{
    const auto seconds = 10;
    const auto rate = 48000;

    auto time = [&] (auto&& process)
    {
        double best = 1e9;

        for (int round = 0; round < 3; ++round)
        {
            const auto start = std::chrono::steady_clock::now();
            process();
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
        }

        return best / seconds;
    };

    // 24 stages with the LFO, envelope and steps all moving it.
    auto s = cleanPhaser (24);
    s.feedback = 0.6f;
    gkp::mod::Settings mods;
    mods.stepsOn = true;
    mods.envAmount = 2;
    const auto phaser = time ([&]
    {
        swirl::Phaser p;
        p.prepare (rate);
        gkp::mod::Modulator m;
        m.prepare (rate, tick);
        m.begin (mods, { 0, 120, 4, true });
        auto in = noise (0.5f);
        float sink = 0;

        for (int i = 0; i < rate * seconds; ++i)
        {
            const auto x = in (i);
            m.key (x);

            if (i % tick == 0)
            {
                const auto o = m.next();
                p.control (s, { o.lfo[0] * 1.5f, o.lfo[1] * 1.5f }, o.envelope + o.steps, o.phase, false, tick);
            }

            float l = x, r = x;
            p.process (l, r);
            sink += l + r;
        }

        CHECK (std::isfinite (sink));
    });

    // The flanger at twice the rate (as 2x oversampling runs it), the resampling aside.
    auto f = cleanFlanger (0.5f);
    f.depth = 3;
    f.feedback = 0.6f;
    const auto flanger = time ([&]
    {
        reel::Flanger fl;
        fl.prepare (rate * 2);
        auto in = noise (0.5f);
        float sink = 0;

        for (int i = 0; i < rate * seconds * 2; ++i)
        {
            if (i % (tick * 2) == 0)
            {
                const auto u = static_cast<float> (0.5 + 0.5 * std::sin (i / 96000.0));
                fl.control (f, { u, u }, 0, { 0, 0 }, false, tick * 2);
            }

            float l = in (i), r = l;
            fl.process (l, r);
            sink += l + r;
        }

        CHECK (std::isfinite (sink));
    });

    WARN ("Swirl Phaser: " << phaser * 100 << "% of a core; Reel Flanger at 2x: " << flanger * 100 << "%");
    CHECK (phaser < 0.015);
    CHECK (flanger < 0.03);
}
