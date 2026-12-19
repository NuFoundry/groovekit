// Echo and Chamber, GrooveKit's delay and reverb: their DSP fed buffers directly, and the plugins
// themselves rendered in songs.

#include "TestHelpers.h"

#include "analysis/Analysis.h"
#include "plugins/PluginCatalog.h"
#include "render/Render.h"

#include "chamber/Source/Reverb.h"
#include "echo/Source/Delay.h"
#include "echo/Source/Parameters.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cfenv>
#include <fstream>

using namespace gk;
using Catch::Approx;
using model::Json;

namespace
{
    constexpr double rate = 48000;

    double secondsOf (const char* note, double bpm, double beatsPerBar = 4)
    {
        return gkp::dsp::noteSeconds (gkp::dsp::findNote (note), bpm, beatsPerBar);
    }

    /** A clean delay: no colour, nothing in the loop, only the repeats out. */
    echo::Settings cleanDelay (double seconds)
    {
        echo::Settings s;
        s.timeSeconds = static_cast<float> (seconds);
        s.feedback = 0;
        s.saturation = 0;
        s.wow = 0;
        s.lowCut = 20;
        s.highCut = 20000;
        s.mix = 1;
        return s;
    }

    /** A plain reverb: no reflections, no modulation, nothing filtered, only the tail out. */
    chamber::Settings cleanReverb (float decay)
    {
        chamber::Settings s;
        s.decay = decay;
        s.predelayMs = 0;
        s.damping = 20000;
        s.lowCut = 20;
        s.highCut = 20000;
        s.modDepth = 0;
        s.early = 0;
        s.mix = 1;
        return s;
    }

    /** Runs an effect over a buffer of `samples`, the input an impulse at the start (or a
        burst of `burst` samples of a 1 kHz tone) on both sides. */
    template <typename Effect>
    juce::AudioBuffer<float> run (Effect& effect, int samples, int burst = 1, float leftGain = 1, float rightGain = 1)
    {
        juce::AudioBuffer<float> out (2, samples);

        for (int i = 0; i < samples; ++i)
        {
            const auto x = i < burst ? (burst == 1 ? 1.0f : 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 1000 * i / rate))) : 0.0f;
            float l = x * leftGain, r = x * rightGain;
            effect.process (l, r);
            out.setSample (0, i, l);
            out.setSample (1, i, r);
        }

        return out;
    }

    int peakIndex (const juce::AudioBuffer<float>& b, int channel, int from, int to)
    {
        int best = from;

        for (int i = from; i < std::min (to, b.getNumSamples()); ++i)
            if (std::abs (b.getSample (channel, i)) > std::abs (b.getSample (channel, best)))
                best = i;

        return best;
    }

    float rmsDb (const juce::AudioBuffer<float>& b, double fromSeconds, double toSeconds, int channel = 0)
    {
        const auto from = static_cast<int> (fromSeconds * rate), to = std::min (b.getNumSamples(), static_cast<int> (toSeconds * rate));
        return juce::Decibels::gainToDecibels (b.getRMSLevel (channel, from, to - from), -200.0f);
    }

    /** Every sample a real number, none of them denormal. */
    bool clean (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (const auto x = b.getSample (c, i); ! std::isfinite (x) || std::fpclassify (x) == FP_SUBNORMAL)
                    return false;

        return true;
    }
}

//==============================================================================
TEST_CASE ("Note lengths cover straight, dotted, triplet, quintuplet and septuplet notes and bars")
{
    CHECK (gkp::dsp::noteValues().size() == 32);
    // The delays' and reverbs' times keep the 30 choices (to 8 bars) their parameters were made with.
    CHECK (gkp::dsp::noteNames (gkp::dsp::timeNoteCount).size() == 30);
    CHECK (gkp::dsp::noteNames (gkp::dsp::timeNoteCount)[29] == "8 bars");
    CHECK (secondsOf ("1/4", 120) == Approx (0.5));
    CHECK (secondsOf ("1/8.", 120) == Approx (0.375));
    CHECK (secondsOf ("1/16T", 120) == Approx (0.5 / 6));
    CHECK (secondsOf ("1/64", 120) == Approx (0.5 / 16));
    CHECK (secondsOf ("1/8Q", 120) == Approx (0.2));
    CHECK (secondsOf ("1/16S", 120) == Approx (0.5 / 7));
    CHECK (secondsOf ("1/1", 120) == Approx (2));
    CHECK (secondsOf ("2 bars", 120) == Approx (4));
    CHECK (secondsOf ("2 bars", 120, 3) == Approx (3));    // in 3/4
    CHECK (secondsOf ("8 bars", 60) == Approx (32));

    // The first delay's list maps onto it by name, its "2/1" being two bars.
    for (auto& name : gkp::dsp::divisionNames())
        CHECK (gkp::dsp::findNote (name) >= 0);

    CHECK (gkp::dsp::findNote ("2/1") == gkp::dsp::findNote ("2 bars"));

    // Shortest first.
    for (size_t i = 1; i < gkp::dsp::noteValues().size(); ++i)
        CHECK (gkp::dsp::noteSeconds (static_cast<int> (i), 120) > gkp::dsp::noteSeconds (static_cast<int> (i) - 1, 120));
}

//==============================================================================
TEST_CASE ("Echo's first repeat lands on its synced note at any tempo, from the first block")
{
    for (const auto bpm : { 90.0, 140.0 })
    {
        for (const auto* note : { "1/8.", "1/16T", "1/8Q", "1/4S" })
        {
            echo::Delay delay;
            delay.prepare (rate);
            delay.setSettings (cleanDelay (secondsOf (note, bpm)));
            const auto out = run (delay, static_cast<int> (rate));
            const auto expected = static_cast<int> (std::lround (secondsOf (note, bpm) * rate));
            INFO (note << " at " << bpm << " BPM");
            CHECK (std::abs (peakIndex (out, 0, 10, out.getNumSamples()) - expected) <= 2);
            CHECK (std::abs (out.getSample (0, expected)) > 0.5f);
        }
    }
}

TEST_CASE ("Echo's repeats fall by the feedback, and die away")
{
    echo::Delay delay;
    delay.prepare (rate);
    auto s = cleanDelay (0.25);
    s.feedback = 0.5f;
    delay.setSettings (s);
    const auto out = run (delay, static_cast<int> (6 * rate));
    const auto first = std::abs (out.getSample (0, peakIndex (out, 0, 11000, 13000)));
    const auto second = std::abs (out.getSample (0, peakIndex (out, 0, 23000, 25000)));
    CHECK (second / first == Approx (0.5).margin (0.05));
    CHECK (rmsDb (out, 5, 6) < -120);
    CHECK (clean (out));
}

TEST_CASE ("Echo frozen holds its repeats, and past 100% feedback it sings but stays under 0 dBFS")
{
    echo::Delay delay;
    delay.prepare (rate);
    auto s = cleanDelay (0.2);
    s.feedback = 0.5f;
    delay.setSettings (s);
    auto out = run (delay, static_cast<int> (0.5 * rate), static_cast<int> (0.1 * rate));
    s.freeze = true;
    delay.setSettings (s);
    out = run (delay, static_cast<int> (5 * rate), 0);
    CHECK (rmsDb (out, 4, 5) > rmsDb (out, 0, 1) - 6);

    for (const auto filter : { 0, 1 })
    {
        echo::Delay hot;
        hot.prepare (rate);
        auto h = cleanDelay (0.15);
        h.feedback = 1.2f;
        h.filter = filter;
        h.resonance = 0.8f;
        h.saturation = 0.3f;
        hot.setSettings (h);
        const auto sung = run (hot, static_cast<int> (20 * rate), static_cast<int> (0.05 * rate));
        INFO ("filter " << filter);
        CHECK (clean (sung));
        CHECK (rmsDb (sung, 19, 20) > -40);     // still ringing: it sings rather than dying

        // Once the input has gone, what sings stays under full scale.
        for (int c = 0; c < 2; ++c)
            CHECK (sung.getMagnitude (c, static_cast<int> (0.5 * rate), sung.getNumSamples() - static_cast<int> (0.5 * rate)) < 1.0f);
    }
}

TEST_CASE ("Echo follows a new tempo at once, gliding, crossfading or jumping")
{
    for (const auto change : { 0, 1, 2 })
    {
        echo::Delay delay;
        delay.prepare (rate);
        auto s = cleanDelay (secondsOf ("1/8", 120));
        s.timeChange = change;
        delay.setSettings (s);
        run (delay, static_cast<int> (0.1 * rate), 0);

        // The tempo drops to 90 BPM: an eighth is longer now. A moment later, a hit.
        s.timeSeconds = static_cast<float> (secondsOf ("1/8", 90));
        delay.setSettings (s);
        run (delay, static_cast<int> (0.5 * rate), 0);
        const auto out = run (delay, static_cast<int> (rate));
        INFO ("time change " << change);
        CHECK (std::abs (peakIndex (out, 0, 10, out.getNumSamples()) - static_cast<int> (std::lround (secondsOf ("1/8", 90) * rate))) <= 2);
    }
}

TEST_CASE ("Echo's routings: ping-pong bounces, mid/side keeps a mono input in the middle")
{
    echo::Delay pingPong;
    pingPong.prepare (rate);
    auto s = cleanDelay (0.1);
    s.mode = echo::pingPong;
    s.feedback = 0.8f;
    pingPong.setSettings (s);
    auto out = run (pingPong, static_cast<int> (0.5 * rate), 1, 1, 0);
    CHECK (peakIndex (out, 0, 10, 7000) == Approx (4800).margin (2));
    CHECK (peakIndex (out, 1, 10, 14000) == Approx (9600).margin (2));

    echo::Delay midSide;
    midSide.prepare (rate);
    s.mode = echo::midSide;
    s.ratio = 1.5f;
    midSide.setSettings (s);
    out = run (midSide, static_cast<int> (rate));

    for (int i = 0; i < out.getNumSamples(); ++i)
        REQUIRE (out.getSample (0, i) == Approx (out.getSample (1, i)).margin (1e-6));
}

TEST_CASE ("Echo's taps fall on the beat grid, swung by the groove")
{
    for (const auto groove : { 0.0f, 0.5f })
    {
        echo::Delay delay;
        delay.prepare (rate);
        auto s = cleanDelay (0.5);
        s.taps = 4;
        s.tapSeconds = static_cast<float> (secondsOf ("1/16", 120));
        s.taper = 0;
        s.spread = 0;
        s.groove = groove;
        delay.setSettings (s);
        const auto out = run (delay, static_cast<int> (rate));
        const auto step = 0.125 * rate;
        INFO ("groove " << groove);

        for (int k = 1; k <= 4; ++k)
        {
            const auto expected = step * (k + (k % 2 == 0 ? groove * 0.5 : 0));
            CHECK (peakIndex (out, 0, static_cast<int> (expected - 1000), static_cast<int> (expected + 1000)) == Approx (expected).margin (2));
        }

        // Nothing comes round again without feedback.
        CHECK (rmsDb (out, 0.7, 1) < -120);
    }
}

TEST_CASE ("Echo's input gate keeps quiet sounds out")
{
    echo::Delay delay;
    delay.prepare (rate);
    auto s = cleanDelay (0.1);
    s.gate = juce::Decibels::decibelsToGain (-20.0f);
    delay.setSettings (s);
    auto out = run (delay, static_cast<int> (0.5 * rate), static_cast<int> (0.2 * rate), 0.02f, 0.02f);
    CHECK (rmsDb (out, 0.12, 0.3) < -70);

    echo::Delay loud;
    loud.prepare (rate);
    loud.setSettings (s);
    out = run (loud, static_cast<int> (0.5 * rate), static_cast<int> (0.2 * rate));
    CHECK (rmsDb (out, 0.12, 0.3) > -15);
}

TEST_CASE ("Echo at mix 0 passes the input untouched")
{
    echo::Delay delay;
    delay.prepare (rate);
    auto s = cleanDelay (0.1);
    s.mix = 0;
    s.feedback = 0.9f;
    s.character = 1;
    delay.setSettings (s);

    juce::Random random (7);

    for (int i = 0; i < 20000; ++i)
    {
        const auto inL = random.nextFloat() * 2 - 1, inR = random.nextFloat() * 2 - 1;
        float l = inL, r = inR;
        delay.process (l, r);
        REQUIRE (l == inL);
        REQUIRE (r == inR);
    }
}

TEST_CASE ("Echo keeps its times when the sample rate changes")
{
    echo::Delay delay;

    for (const auto sampleRate : { 44100.0, 96000.0, 48000.0 })
    {
        delay.prepare (sampleRate);
        delay.setSettings (cleanDelay (0.3));
        juce::AudioBuffer<float> out (1, static_cast<int> (sampleRate * 0.5));

        for (int i = 0; i < out.getNumSamples(); ++i)
        {
            float l = i == 0 ? 1.0f : 0.0f, r = l;
            delay.process (l, r);
            out.setSample (0, i, l);
        }

        INFO (sampleRate << " Hz");
        CHECK (peakIndex (out, 0, 10, out.getNumSamples()) == Approx (0.3 * sampleRate).margin (2));
    }
}

TEST_CASE ("Echo never puts out a NaN, an infinity or a denormal, whatever it's set to")
{
    // Without flush-to-zero, as a host might run it.
    for (int character = 0; character < 4; ++character)
    {
        for (int mode = 0; mode < 4; ++mode)
        {
            echo::Delay delay;
            delay.prepare (rate);
            echo::Settings s;
            s.timeSeconds = 0.13f;
            s.character = character;
            s.mode = mode;
            s.age = 1;
            s.flutter = 1;
            s.wow = 1;
            s.feedback = 0.9f;
            s.diffusion = 1;
            s.diffusionSize = 1;
            s.pitch = mode % 2 == 0 ? 7.0f : -12.0f;
            s.reverse = mode >= 2;
            s.bellGain = 12;
            s.drive = mode;
            s.saturation = 0.7f;
            s.taps = character == 3 ? 16 : 0;
            s.tapTone = echo::Settings::filled (800);
            s.duck = 0.5f;
            s.duckThreshold = 0.01f;
            s.link = false;
            s.rightSeconds = 0.31f;
            delay.setSettings (s);
            const auto out = run (delay, static_cast<int> (12 * rate), static_cast<int> (0.05 * rate));
            INFO ("character " << character << ", routing " << mode);
            CHECK (clean (out));
            CHECK (out.getMagnitude (0, out.getNumSamples()) < 8.0f);
        }
    }
}

//==============================================================================
TEST_CASE ("Chamber's tail falls 60 dB in its decay time")
{
    for (const auto decay : { 1.0f, 2.5f })
    {
        chamber::Reverb reverb;
        reverb.prepare (rate);
        reverb.setSettings (cleanReverb (decay));
        const auto out = run (reverb, static_cast<int> ((decay + 0.5) * rate));

        // Measured between a fifth and four fifths of the decay: three fifths of 60 dB.
        const auto early = rmsDb (out, decay * 0.15, decay * 0.25), late = rmsDb (out, decay * 0.75, decay * 0.85);
        INFO ("decay " << decay << " s");
        CHECK (early - late == Approx (36).margin (6));
        CHECK (clean (out));
    }
}

TEST_CASE ("Chamber's pre-delay lands on its time, at any sample rate")
{
    for (const auto sampleRate : { 44100.0, 96000.0 })
    {
        chamber::Reverb reverb;
        reverb.prepare (sampleRate);
        auto s = cleanReverb (1);
        s.predelayMs = static_cast<float> (secondsOf ("1/16", 128) * 1000);
        s.early = 1;
        s.late = 0;
        reverb.setSettings (s);
        juce::AudioBuffer<float> out (1, static_cast<int> (sampleRate * 0.5));

        for (int i = 0; i < out.getNumSamples(); ++i)
        {
            float l = i == 0 ? 1.0f : 0.0f, r = l;
            reverb.process (l, r);
            out.setSample (0, i, l);
        }

        int first = 0;

        while (first < out.getNumSamples() && std::abs (out.getSample (0, first)) < 1e-4f)
            ++first;

        // The first reflection comes 7 ms after the pre-delay, at the middle size.
        INFO (sampleRate << " Hz");
        CHECK (first == Approx ((secondsOf ("1/16", 128) + 0.007) * sampleRate).margin (2));
    }
}

TEST_CASE ("Every Chamber algorithm rings and dies away cleanly")
{
    for (int algorithm = 0; algorithm < 7; ++algorithm)
    {
        chamber::Reverb reverb;
        reverb.prepare (rate);
        auto s = cleanReverb (2);
        s.algorithm = algorithm;
        s.early = 0.5f;
        s.modDepth = 0.5f;
        s.density = 0.5f;
        s.size = 1;
        reverb.setSettings (s);
        const auto out = run (reverb, static_cast<int> (16 * rate), static_cast<int> (0.05 * rate));
        INFO (chamber::Reverb::lines << " lines, algorithm " << algorithm);
        CHECK (clean (out));
        CHECK (rmsDb (out, 0.1, 0.6) > -40);
        CHECK (rmsDb (out, 15, 16) < -100);
    }
}

TEST_CASE ("Chamber frozen holds its tail")
{
    chamber::Reverb reverb;
    reverb.prepare (rate);
    auto s = cleanReverb (2);
    reverb.setSettings (s);
    run (reverb, static_cast<int> (0.3 * rate), static_cast<int> (0.1 * rate));
    s.freeze = true;
    reverb.setSettings (s);
    const auto out = run (reverb, static_cast<int> (6 * rate), 0);
    CHECK (rmsDb (out, 5, 6) > rmsDb (out, 0.5, 1.5) - 12);
    CHECK (clean (out));
}

TEST_CASE ("Chamber's lows and highs decay at their own multiples of the decay")
{
    auto lowEnergy = [] (float lowMult)
    {
        chamber::Reverb reverb;
        reverb.prepare (rate);
        auto s = cleanReverb (1);
        s.lowMult = lowMult;
        s.lowCross = 300;
        reverb.setSettings (s);
        auto out = run (reverb, static_cast<int> (2 * rate));

        // What's left under 150 Hz after a second.
        gkp::dsp::OnePole a, b;
        a.set (rate, 150);
        b.set (rate, 150);

        for (int i = 0; i < out.getNumSamples(); ++i)
            out.setSample (0, i, b.lowpass (a.lowpass (out.getSample (0, i))));

        return rmsDb (out, 1.2, 1.6);
    };

    CHECK (lowEnergy (3) > lowEnergy (1) + 15);
}

TEST_CASE ("Chamber's gate closes after its length, its mono bass keeps the lows in the middle")
{
    chamber::Reverb gated;
    gated.prepare (rate);
    auto s = cleanReverb (4);
    s.gate = true;
    s.lengthSeconds = 0.15f;
    gated.setSettings (s);
    auto out = run (gated, static_cast<int> (rate), static_cast<int> (0.02 * rate));
    CHECK (rmsDb (out, 0.05, 0.12) > -40);
    CHECK (rmsDb (out, 0.4, 1) < -100);

    chamber::Reverb mono;
    mono.prepare (rate);
    s = cleanReverb (2);
    s.monoBass = 300;
    mono.setSettings (s);
    juce::AudioBuffer<float> both (2, static_cast<int> (rate));

    for (int i = 0; i < both.getNumSamples(); ++i)
    {
        float l = i < 4800 ? 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 50 * i / rate)) : 0.0f, r = 0;
        mono.process (l, r);
        both.setSample (0, i, l);
        both.setSample (1, i, r);
    }

    // At 50 Hz, the sides differ by little more than what rings above the crossover.
    juce::AudioBuffer<float> difference (1, both.getNumSamples());

    for (int i = 0; i < both.getNumSamples(); ++i)
        difference.setSample (0, i, both.getSample (0, i) - both.getSample (1, i));

    CHECK (rmsDb (difference, 0.2, 0.6) < rmsDb (both, 0.2, 0.6) - 12);
}

TEST_CASE ("Chamber at mix 0 passes the input untouched, at any sample rate it's prepared for")
{
    chamber::Reverb reverb;
    juce::Random random (3);

    for (const auto sampleRate : { 44100.0, 192000.0 })
    {
        reverb.prepare (sampleRate);
        chamber::Settings s;
        s.mix = 0;
        s.algorithm = chamber::shimmerHall;
        reverb.setSettings (s);

        for (int i = 0; i < 20000; ++i)
        {
            const auto inL = random.nextFloat() * 2 - 1, inR = random.nextFloat() * 2 - 1;
            float l = inL, r = inR;
            reverb.process (l, r);
            REQUIRE (l == inL);
            REQUIRE (r == inR);
        }
    }
}

TEST_CASE ("Chamber never puts out a NaN, an infinity or a denormal, whatever it's set to")
{
    for (int algorithm = 0; algorithm < 7; ++algorithm)
    {
        chamber::Reverb reverb;
        reverb.prepare (rate);
        chamber::Settings s;
        s.algorithm = algorithm;
        s.decay = 30;
        s.size = 1;
        s.modDepth = 1;
        s.modRate = 5;
        s.density = 1;
        s.diffusion = 1;
        s.shimmer = 1;
        s.shimmerInterval = algorithm % 4;
        s.lowMult = 4;
        s.highMult = 0.1f;
        s.bell1Gain = 18;
        s.bell2Gain = -18;
        s.monoBass = 200;
        s.reverse = algorithm % 2 == 0;
        s.gate = algorithm == 3;
        s.earlyShape = 1;
        s.earlySize = 1;
        s.predelayMs = 2000;
        s.mix = 1;
        reverb.setSettings (s);
        const auto out = run (reverb, static_cast<int> (8 * rate), static_cast<int> (0.1 * rate));
        INFO ("algorithm " << algorithm);
        CHECK (clean (out));
        CHECK (out.getMagnitude (0, out.getNumSamples()) < 8.0f);
    }
}

//==============================================================================
namespace
{
    /** The energy of each fifth of a second of two seconds, the input a tenth of a second of
        noise (right inverted at half the level). */
    template <typename Effect>
    std::vector<double> energies (Effect& effect)
    {
        juce::Random random (1);
        std::vector<double> energy (10, 0.0);

        for (int i = 0; i < 96000; ++i)
        {
            const auto x = i < 4800 ? (random.nextFloat() * 2 - 1) * 0.5f : 0.0f;
            float l = x, r = -0.5f * x;
            effect.process (l, r);
            energy[static_cast<size_t> (i / 9600)] += static_cast<double> (l) * l + static_cast<double> (r) * r;
        }

        return energy;
    }

    void checkEnergies (const std::vector<double>& measured, const std::vector<double>& before)
    {
        REQUIRE (measured.size() == before.size());

        for (size_t i = 0; i < before.size(); ++i)
        {
            INFO ("window " << i);
            CHECK (measured[i] == Approx (before[i]).epsilon (1e-4).margin (1e-6));
        }
    }
}

TEST_CASE ("Songs saved with Echo and Chamber before the full delay and reverb sound as they did")
{
    // What the effects put out before, measured with their earlier code (the delay started on
    // its time, as it now does, rather than gliding into it).
    {
        echo::Delay delay;
        delay.prepare (rate);
        delay.setSettings (echo::Settings {});
        checkEnergies (energies (delay), { 402.263531, 15.7130091, 50.8421279, 8.0146117, 7.99119975, 5.08298214, 1.61134082, 3.36969991, 0.00155988362, 1.85174413 });
    }
    {
        echo::Settings s;
        s.mode = echo::pingPong;
        s.timeSeconds = 0.25f;
        s.feedback = 0.6f;
        s.saturation = 0.6f;
        s.diffusion = 0.5f;
        s.duck = 0.5f;
        s.wow = 0.4f;
        s.lowCut = 300;
        s.highCut = 3000;
        s.width = 0.6f;
        s.mix = 0.5f;
        echo::Delay delay;
        delay.prepare (rate);
        delay.setSettings (s);
        checkEnergies (energies (delay), { 253.348816, 3.3549636, 4.18216314, 3.00602557, 10.041254, 33.951794, 80.8809892, 63.0314583, 136.703628, 341.721026 });
    }
    {
        chamber::Reverb reverb;
        reverb.prepare (rate);
        reverb.setSettings (chamber::Settings {});
        checkEnergies (energies (reverb), { 451.23554, 73.9630637, 13.586296, 3.49596108, 1.0562487, 0.309886508, 0.0891909334, 0.0277377976, 0.00824504378, 0.00256152749 });
    }
    {
        chamber::Settings s;
        s.size = 0.8f;
        s.decay = 4;
        s.predelayMs = 40;
        s.damping = 3000;
        s.diffusion = 0.9f;
        s.modDepth = 0.5f;
        s.modRate = 1.3f;
        s.early = 0.7f;
        s.width = 0.6f;
        s.duck = 0.3f;
        s.lowCut = 150;
        s.highCut = 9000;
        s.mix = 0.6f;
        chamber::Reverb reverb;
        reverb.prepare (rate);
        reverb.setSettings (s);
        checkEnergies (energies (reverb), { 202.580946, 101.500696, 33.0122104, 14.4155997, 5.65172024, 2.264162, 1.13902676, 0.548620048, 0.228770991, 0.0973070407 });
    }
}

//==============================================================================
namespace
{
    PluginCatalog& ownPlugins()
    {
        static PluginCatalog catalog (test::getEngine(), test::tempDir() / "time-effect-plugins.xml");
        return catalog;
    }

    std::optional<juce::PluginDescription> ownPlugin (const juce::String& name)
    {
        for (auto& d : ownPlugins().getPlugins())
            if (d.name == name)
                return d;

        return {};
    }

    /** The beeps song at a tempo through one of our effects, and where its sound first starts.
        A song saved earlier may name the plugin by another identifier and name. */
    double firstSound (const juce::String& name, const Json& params, double bpm, const std::string& file,
                       const juce::String& savedUid = {}, const juce::String& savedName = {})
    {
        auto doc = Json::parse (std::ifstream (test::repoRoot() / "tests" / "songs" / "beeps" / "song.json"));
        doc["tempo"] = bpm;

        if (! params.is_null())
        {
            auto plugin = ownPlugin (name);
            REQUIRE (plugin);
            const auto uid = savedUid.isNotEmpty() ? savedUid : plugin->createIdentifierString();
            doc["mixer"]["inserts"][0]["effects"] = Json::array ({ { { "type", "plugin" }, { "id", "fx" },
                { "plugin", { { "format", "VST3" }, { "uid", uid.toStdString() }, { "name", (savedName.isNotEmpty() ? savedName : name).toStdString() }, { "params", params } } } } });
        }

        auto project = model::parseProject (doc);
        auto compiled = compileProject (test::getEngine(), project, { test::repoRoot() / "tests" / "songs" / "beeps", tracktion::Edit::forRendering });
        auto path = test::tempDir() / (file + ".wav");
        RenderOptions options;
        options.end = 960;
        options.tailSeconds = 1;
        renderToWav (compiled, project, path, options);
        const auto audio = analysis::loadAudio (path);

        for (int i = 0; i < audio.buffer.getNumSamples(); ++i)
            if (std::abs (audio.buffer.getSample (0, i)) > 0.02f)
                return i / audio.sampleRate;

        return -1;
    }

    /** A choice's normalised value for one of its options. */
    double choice (const juce::StringArray& options, const juce::String& option)
    {
        return options.indexOf (option) / static_cast<double> (options.size() - 1);
    }
}

TEST_CASE ("Echo in a song repeats on its note at the song's tempo")
{
    for (const auto bpm : { 90.0, 140.0 })
    {
        const auto dry = firstSound ("Echo Delay", Json(), bpm, "echo-dry");
        REQUIRE (dry >= 0);

        for (const auto* note : { "1/8.", "1/16T" })
        {
            const Json params { { "Note", choice (gkp::dsp::noteNames (gkp::dsp::timeNoteCount), note) }, { "Feedback level", 0 }, { "Mix", 1 }, { "Wow", 0 }, { "Saturation", 0 } };
            const auto wet = firstSound ("Echo Delay", params, bpm, "echo-wet");
            INFO (note << " at " << bpm << " BPM");
            CHECK (wet - dry == Approx (secondsOf (note, bpm)).margin (3 / rate));
        }
    }
}

TEST_CASE ("A song setting Echo's first controls still sounds as it did")
{
    // The older "Division" list, "Mode" and "Time" by name: they set the full delay's.
    const auto dry = firstSound ("Echo Delay", Json(), 120, "echo-old-dry");
    const Json division { { "Division", choice (gkp::dsp::divisionNames(), "1/4") }, { "Feedback", 0 }, { "Mix", 1 }, { "Wow", 0 } };
    CHECK (firstSound ("Echo Delay", division, 120, "echo-old-division") - dry == Approx (0.5).margin (3 / rate));

    // Its time's middle is 300 ms.
    const Json time { { "Sync", 0 }, { "Time", 0.5 }, { "Feedback", 0 }, { "Mix", 1 }, { "Wow", 0 } };
    CHECK (firstSound ("Echo Delay", time, 120, "echo-old-time") - dry == Approx (0.3).margin (0.001));
}

TEST_CASE ("Chamber in a song puts its synced pre-delay on the note")
{
    const auto dry = firstSound ("Chamber Reverb", Json(), 100, "chamber-dry");
    const Json params { { "Pre-delay sync", 1 }, { "Pre-delay note", choice (gkp::dsp::noteNames (gkp::dsp::timeNoteCount), "1/16") }, { "Mix", 1 }, { "Early reflections", 1 },
                        { "Late level", 0 }, { "Mod depth", 0 } };
    const auto wet = firstSound ("Chamber Reverb", params, 100, "chamber-wet");

    // The first reflection comes 7 ms after the pre-delay at the middle size.
    CHECK (wet - dry == Approx (secondsOf ("1/16", 100) + 0.007).margin (0.002));
}

TEST_CASE ("Songs saved with Echo and Chamber under their first names load and play as Echo Delay and Chamber Reverb")
{
    // Songs saved before the rename name them "Echo" and "Chamber", in their identifiers too:
    // "VST3-Echo-<file>-<id>", from this copy of the plugin or another (the app's, another build's).
    const auto dry = firstSound ("Echo Delay", Json(), 120, "renamed-dry");
    REQUIRE (dry >= 0);
    const Json echo { { "Note", choice (gkp::dsp::noteNames (gkp::dsp::timeNoteCount), "1/4") }, { "Feedback level", 0 }, { "Mix", 1 }, { "Wow", 0 }, { "Saturation", 0 } };
    const Json chamber { { "Pre-delay sync", 1 }, { "Pre-delay note", choice (gkp::dsp::noteNames (gkp::dsp::timeNoteCount), "1/16") }, { "Mix", 1 },
                         { "Early reflections", 1 }, { "Late level", 0 }, { "Mod depth", 0 } };

    struct Renamed { const char* before; const char* now; Json params; double delay; };

    for (const auto& r : { Renamed { "Echo", "Echo Delay", echo, secondsOf ("1/4", 120) },
                           Renamed { "Chamber", "Chamber Reverb", chamber, secondsOf ("1/16", 120) + 0.007 } })
    {
        auto plugin = ownPlugin (r.now);
        REQUIRE (plugin);
        CHECK (plugin->manufacturerName == "GrooveKit");
        const auto current = plugin->createIdentifierString();
        const auto file = current.fromFirstOccurrenceOf (r.now, false, false);        // "-<file>-<id>"
        const auto id = current.fromLastOccurrenceOf ("-", true, false);              // "-<id>"

        for (const auto& old : { "VST3-" + juce::String (r.before) + file, "VST3-" + juce::String (r.before) + "-1a2b3c4d" + id })
        {
            INFO (old);
            const auto found = PluginCatalog::find (test::getEngine().getPluginManager().knownPluginList, old.toStdString());
            REQUIRE (found);
            CHECK (found->name == r.now);
            CHECK (firstSound (r.now, r.params, 120, "renamed-" + juce::String (r.before).toLowerCase().toStdString(), old, r.before) - dry
                   == Approx (r.delay).margin (0.002));
        }
    }

    // Only GrooveKit's own: a name that never was theirs finds nothing.
    CHECK_FALSE (PluginCatalog::find (test::getEngine().getPluginManager().knownPluginList, "VST3-Reverb-1a2b3c4d-12345678"));
}

namespace
{
    std::unique_ptr<juce::AudioPluginInstance> instanceOf (const juce::String& name)
    {
        auto description = ownPlugin (name);
        REQUIRE (description);
        juce::String error;
        auto instance = test::getEngine().getPluginManager().pluginFormatManager.createPluginInstance (*description, rate, 512, error);
        INFO (error);
        REQUIRE (instance != nullptr);
        instance->enableAllBuses();
        instance->prepareToPlay (rate, 512);
        return instance;
    }

    juce::AudioProcessorParameter* parameterNamed (juce::AudioPluginInstance& instance, const juce::String& name)
    {
        for (auto* p : instance.getParameters())
            if (p->getName (100) == name)
                return p;

        return nullptr;
    }

    /** Two seconds of a short burst through the plugin, block by block. */
    juce::AudioBuffer<float> play (juce::AudioPluginInstance& instance, double seconds = 2)
    {
        juce::AudioBuffer<float> all (2, static_cast<int> (seconds * rate));
        juce::MidiBuffer midi;

        for (int start = 0; start < all.getNumSamples(); start += 512)
        {
            const auto n = std::min (512, all.getNumSamples() - start);
            juce::AudioBuffer<float> block (2, n);

            for (int i = 0; i < n; ++i)
            {
                const auto x = start + i < 2400 ? 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440 * (start + i) / rate)) : 0.0f;
                block.setSample (0, i, x);
                block.setSample (1, i, x);
            }

            instance.processBlock (block, midi);

            for (int c = 0; c < 2; ++c)
                all.copyFrom (c, start, block, c, 0, n);
        }

        return all;
    }
}

TEST_CASE ("Every Echo and Chamber preset plays, chosen by name, and every parameter has a sensible range")
{
    for (const auto* name : { "Echo Delay", "Chamber Reverb" })
    {
        auto instance = instanceOf (name);
        CHECK (instance->getNumPrograms() > 30);

        for (auto* p : instance->getParameters())
        {
            INFO (name << ": " << p->getName (100));
            CHECK (p->getDefaultValue() >= 0.0f);
            CHECK (p->getDefaultValue() <= 1.0f);
            CHECK (p->getName (100).isNotEmpty());
            CHECK (p->getText (p->getDefaultValue(), 100).isNotEmpty());
        }

        // Names are unique, so the agent can set any of them by name.
        juce::StringArray names;

        for (auto* p : instance->getParameters())
            names.add (p->getName (100));

        names.removeDuplicates (false);
        CHECK (names.size() == instance->getParameters().size());

        for (int i = 0; i < instance->getNumPrograms(); ++i)
        {
            instance->setCurrentProgram (i);
            instance->reset();
            const auto out = play (*instance);
            INFO (name << ": " << instance->getProgramName (i));
            CHECK (instance->getProgramName (i).isNotEmpty());
            CHECK (clean (out));
            CHECK (out.getMagnitude (0, out.getNumSamples()) < 4.0f);
            CHECK (out.getRMSLevel (0, 0, out.getNumSamples()) > 0.001f);
        }
    }
}

namespace
{
    /** The plugin's own state, out of the host's wrapper around it (base 64 inside). */
    std::unique_ptr<juce::XmlElement> ownState (juce::AudioPluginInstance& instance, juce::XmlElement** componentOut = nullptr,
                                                std::unique_ptr<juce::XmlElement>* wrapperOut = nullptr)
    {
        juce::MemoryBlock state;
        instance.getStateInformation (state);
        auto wrapper = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
        REQUIRE (wrapper != nullptr);
        auto* component = wrapper->getChildByName ("IComponent");
        REQUIRE (component != nullptr);
        juce::MemoryBlock inner;
        REQUIRE (inner.fromBase64Encoding (component->getAllSubText().trim()));
        auto xml = juce::AudioProcessor::getXmlFromBinary (inner.getData(), static_cast<int> (inner.getSize()));
        REQUIRE (xml != nullptr);

        if (componentOut != nullptr)
            *componentOut = component;

        if (wrapperOut != nullptr)
            *wrapperOut = std::move (wrapper);

        return xml;
    }

    double ownValue (juce::AudioPluginInstance& instance, const juce::String& id)
    {
        auto xml = ownState (instance);
        auto* child = xml->getChildByAttribute ("id", id);
        REQUIRE (child != nullptr);
        return child->getDoubleAttribute ("value");
    }

    double noteIndex (const char* name)     { return gkp::dsp::findNote (name); }
    int lfoIndex (const char* name)         { return echo::lfoTargetNames.indexOf (name); }
}

TEST_CASE ("Echo's first controls set the full delay's, and an old saved state comes back as it was")
{
    auto echo = instanceOf ("Echo Delay");
    auto* division = parameterNamed (*echo, "Division");
    auto* mode = parameterNamed (*echo, "Mode");
    REQUIRE (division != nullptr);
    REQUIRE (mode != nullptr);

    // Set by a host (or a song's params by name), they set the new controls in the plugin.
    division->setValueNotifyingHost (static_cast<float> (choice (gkp::dsp::divisionNames(), "2/1")));
    mode->setValueNotifyingHost (1.0f);
    play (*echo, 0.05);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    CHECK (ownValue (*echo, "note") == noteIndex ("2 bars"));
    CHECK (ownValue (*echo, "routing") == 2);     // dual

    // A state saved before the full delay: only the first controls in it.
    juce::XmlElement* component = nullptr;
    std::unique_ptr<juce::XmlElement> wrapper;
    auto xml = ownState (*echo, &component, &wrapper);

    for (auto& param : juce::StringArray { "note", "routing", "freeMs", "feedbackLevel" })
    {
        auto* child = xml->getChildByAttribute ("id", param);
        REQUIRE (child != nullptr);
        xml->removeChildElement (child, true);
    }

    const std::map<juce::String, double> older { { "division", 3 }, { "mode", 1 }, { "timeMs", 420 }, { "feedback", 0.65 } };     // 1/16., ping-pong

    for (auto* child : xml->getChildIterator())
        if (auto it = older.find (child->getStringAttribute ("id")); it != older.end())
            child->setAttribute ("value", it->second);

    juce::MemoryBlock rewritten;
    juce::AudioProcessor::copyXmlToBinary (*xml, rewritten);
    component->deleteAllTextElements();
    component->addTextElement (rewritten.toBase64Encoding());
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*wrapper, old);

    auto fresh = instanceOf ("Echo Delay");
    fresh->setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    CHECK (ownValue (*fresh, "note") == noteIndex ("1/16."));
    CHECK (ownValue (*fresh, "routing") == 1);    // ping-pong
    CHECK (ownValue (*fresh, "freeMs") == Approx (420));
    CHECK (ownValue (*fresh, "feedbackLevel") == Approx (0.65));

    // A state saved now keeps the full delay's own values, whatever the first controls say.
    auto* time = parameterNamed (*fresh, "Delay time");
    REQUIRE (time != nullptr);
    time->setValueNotifyingHost (time->getValueForText ("6000"));
    play (*fresh, 0.05);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    juce::MemoryBlock now;
    fresh->getStateInformation (now);
    auto again = instanceOf ("Echo Delay");
    again->setStateInformation (now.getData(), static_cast<int> (now.getSize()));
    CHECK (ownValue (*again, "freeMs") == Approx (6000).margin (1));
    CHECK (ownValue (*again, "note") == noteIndex ("1/16."));
}

TEST_CASE ("Echo's LFOs move what they're set to")
{
    auto echo = instanceOf ("Echo Delay");
    const auto set = [&] (const juce::String& name, float normalised)
    {
        auto* p = parameterNamed (*echo, name);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (normalised);
    };

    // Only the dry signal (mix 0), until an LFO opens the mix: a square at 2 Hz.
    set ("Mix", 0);
    set ("Feedback level", 0);
    set ("LFO 1 target", static_cast<float> (lfoIndex ("Mix")) / 11.0f);
    set ("LFO 1 shape", 3.0f / 5.0f);
    set ("LFO 1 rate", parameterNamed (*echo, "LFO 1 rate")->getValueForText ("2"));

    auto levels = [&]
    {
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer midi;
        float lowest = 10, highest = 0;

        for (int b = 0; b < 200; ++b)
        {
            for (int i = 0; i < 512; ++i)
                for (int c = 0; c < 2; ++c)
                    block.setSample (c, i, 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 375 * (b * 512 + i) / rate)));     // four cycles a block

            echo->processBlock (block, midi);
            const auto level = block.getRMSLevel (0, 0, 512);
            lowest = std::min (lowest, level);
            highest = std::max (highest, level);
        }

        return highest / std::max (0.0001f, lowest);
    };

    set ("LFO 1 depth", 0.5f);      // no depth: steady
    play (*echo, 0.05);
    CHECK (levels() < 1.05f);

    set ("LFO 1 depth", 1.0f);      // full depth: the mix swings, and the level with it
    play (*echo, 0.05);
    CHECK (levels() > 1.3f);
}

TEST_CASE ("Echo and Chamber's CPU use", "[.cpu]")
{
    // Seconds of audio processed per second of CPU, for the documentation; run on its own.
    auto measure = [] (auto& effect, double seconds)
    {
        const auto start = juce::Time::getMillisecondCounterHiRes();
        run (effect, static_cast<int> (seconds * rate), static_cast<int> (0.5 * rate));
        return seconds * 1000 / (juce::Time::getMillisecondCounterHiRes() - start);
    };

    echo::Delay plain;
    plain.prepare (rate);
    plain.setSettings (echo::Settings {});
    WARN ("Echo, default: " << measure (plain, 20) << "x real time");

    echo::Delay busy;
    busy.prepare (rate);
    echo::Settings b;
    b.character = 1;
    b.flutter = 0.5f;
    b.diffusion = 1;
    b.pitch = 7;
    b.taps = 16;
    b.tapTone = echo::Settings::filled (3000);
    b.timeChange = 1;
    busy.setSettings (b);
    WARN ("Echo, tape, pitch, 16 taps: " << measure (busy, 20) << "x real time");

    chamber::Reverb hall;
    hall.prepare (rate);
    hall.setSettings (chamber::Settings {});
    WARN ("Chamber, default: " << measure (hall, 20) << "x real time");

    chamber::Reverb heavy;
    heavy.prepare (rate);
    chamber::Settings h;
    h.algorithm = chamber::shimmerHall;
    h.density = 1;
    h.lowMult = 2;
    h.bell1Gain = 3;
    h.bell2Gain = -3;
    h.monoBass = 120;
    h.reverse = true;
    heavy.setSettings (h);
    WARN ("Chamber, shimmer with everything on: " << measure (heavy, 20) << "x real time");
}
