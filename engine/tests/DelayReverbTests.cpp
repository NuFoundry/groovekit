// Delay and Reverb, the simple ones (kinds delay and reverb): the note values every delay and
// reverb shares, the tempo they follow, their sound, old songs and presets, and the agent setting
// them by name. Echo following a tempo change through the host's play head is here too.

#include "TestHelpers.h"

#include "analysis/Analysis.h"
#include "common/Dsp.h"
#include "compiler/EditCompiler.h"
#include "effects/BuiltinEffects.h"
#include "effects/Effects.h"
#include "plugins/PluginCatalog.h"
#include "render/Render.h"
#include "session/Presets.h"
#include "session/Summary.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <random>

using namespace gk;
using Catch::Approx;
using model::BuiltinEffectKind;
using model::Json;
namespace dsp = gkp::dsp;

namespace
{
    constexpr double rate = 48000;

    /** A note parameter's value (off is 0): the note value's index plus one. */
    double note (const char* name)      { return dsp::findNote (name) + 1; }

    double secondsOf (const char* name, double bpm, double beatsPerBar = 4)
    {
        return dsp::noteSeconds (dsp::findNote (name), bpm, beatsPerBar);
    }

    /** A Delay or Reverb in an Edit of its own at a tempo (with a tempo change if asked), fed
        buffers as if the song were playing from a point. */
    struct Harness
    {
        std::unique_ptr<tracktion::Edit> edit = tracktion::Edit::createSingleTrackEdit (test::getEngine());
        tracktion::Plugin::Ptr plugin;
        double sampleRate;

        Harness (BuiltinEffectKind kind, std::map<std::string, double> params, double bpm = 120, double sr = rate)
            : sampleRate (sr)
        {
            edit->tempoSequence.getTempos()[0]->setBpm (bpm);
            model::BuiltinEffect effect;
            effect.id = "fx";
            effect.kind = kind;
            effect.params = std::move (params);
            plugin = effects::createEffect (*edit, effect);
            plugin->baseClassInitialise ({ tracktion::TimePosition(), sampleRate, 512 });
        }

        explicit Harness (tracktion::Plugin::Ptr p, std::unique_ptr<tracktion::Edit> e, double sr = rate)
            : edit (std::move (e)), plugin (std::move (p)), sampleRate (sr)
        {
            plugin->baseClassInitialise ({ tracktion::TimePosition(), sampleRate, 512 });
        }

        ~Harness()  { plugin->baseClassDeinitialise(); }

        /** Plays a stereo buffer through it from `fromSeconds`, in blocks of 512. */
        void play (juce::AudioBuffer<float>& buffer, double fromSeconds = 0, bool playing = true)
        {
            const auto total = buffer.getNumSamples();

            for (int start = 0; start < total; start += 512)
            {
                const auto n = std::min (512, total - start);
                const auto time = tracktion::TimeRange (tracktion::TimePosition::fromSeconds (fromSeconds + start / sampleRate),
                                                        tracktion::TimeDuration::fromSeconds (n / sampleRate));
                tracktion::MidiMessageArray midi;
                tracktion::PluginRenderContext context (&buffer, juce::AudioChannelSet::stereo(), start, n, &midi, 0.0,
                                                        time, playing, false, true, false);
                plugin->applyToBuffer (context);
            }
        }

        /** An impulse (or several, at these seconds) played from `fromSeconds`. */
        juce::AudioBuffer<float> impulses (double seconds, std::vector<double> at = { 0 }, double fromSeconds = 0)
        {
            juce::AudioBuffer<float> b (2, static_cast<int> (seconds * sampleRate));
            b.clear();

            for (auto t : at)
                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, static_cast<int> (std::lround (t * sampleRate)), 1.0f);

            play (b, fromSeconds);
            return b;
        }
    };

    int peakIndex (const juce::AudioBuffer<float>& b, int from, int to, int channel = 0)
    {
        int best = from;

        for (int i = from; i < std::min (to, b.getNumSamples()); ++i)
            if (std::abs (b.getSample (channel, i)) > std::abs (b.getSample (channel, best)))
                best = i;

        return best;
    }

    int firstSound (const juce::AudioBuffer<float>& b, float threshold = 1.0e-4f, int from = 0)
    {
        for (int i = from; i < b.getNumSamples(); ++i)
            if (std::abs (b.getSample (0, i)) > threshold || std::abs (b.getSample (1, i)) > threshold)
                return i;

        return -1;
    }

    float rmsDb (const juce::AudioBuffer<float>& b, double fromSeconds, double toSeconds, double sr = rate)
    {
        const auto from = static_cast<int> (fromSeconds * sr), to = std::min (b.getNumSamples(), static_cast<int> (toSeconds * sr));
        return juce::Decibels::gainToDecibels (b.getRMSLevel (0, from, to - from), -200.0f);
    }

    bool clean (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (const auto x = b.getSample (c, i); ! std::isfinite (x) || std::fpclassify (x) == FP_SUBNORMAL)
                    return false;

        return true;
    }

    juce::AudioBuffer<float> toneBurst (double hz, double seconds, double burstSeconds, float level = 0.5f, double sr = rate)
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (seconds * sr));
        b.clear();

        for (int i = 0; i < static_cast<int> (burstSeconds * sr); ++i)
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, level * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * hz * i / sr)));

        return b;
    }

    PluginCatalog& ownPlugins()
    {
        static PluginCatalog catalog (test::getEngine(), test::tempDir() / "delay-reverb-plugins.xml");
        return catalog;
    }
}

//==============================================================================
// The note values every delay and reverb shares

TEST_CASE ("Note values parse by name, counting name and in words, and round-trip with their names")
{
    for (int i = 0; i < static_cast<int> (dsp::noteValues().size()); ++i)
    {
        const juce::String name (dsp::noteValues()[static_cast<size_t> (i)].name);
        INFO (name);
        CHECK (dsp::parseNote (name) == i);
        CHECK (dsp::parseNote (name.toLowerCase()) == i);

        if (auto counting = dsp::countingName (i); counting.isNotEmpty())
            CHECK (dsp::parseNote (counting) == i);
    }

    CHECK (dsp::countingName (dsp::findNote ("1/16T")) == "1/24");
    CHECK (dsp::countingName (dsp::findNote ("1/8T")) == "1/12");
    CHECK (dsp::countingName (dsp::findNote ("1/32T")) == "1/48");
    CHECK (dsp::countingName (dsp::findNote ("1/16Q")) == "1/20");
    CHECK (dsp::countingName (dsp::findNote ("1/16S")) == "1/28");
    CHECK (dsp::countingName (dsp::findNote ("1/8")).isEmpty());

    const std::pair<const char*, const char*> words[] {
        { "1/24", "1/16T" }, { "1/12", "1/8T" }, { "1/48", "1/32T" }, { "1/96", "1/64T" }, { "1/6", "1/4T" }, { "1/3", "1/2T" },
        { "1/8 dotted", "1/8." }, { "1/8d", "1/8." }, { "1/16 triplet", "1/16T" }, { "1/16t", "1/16T" }, { "1/4 quintuplet", "1/4Q" },
        { "1/8 septuplet", "1/8S" }, { "1 bar", "1/1" }, { "bar", "1/1" }, { "2 bars", "2 bars" }, { "2/1", "2 bars" }, { "4/1", "4 bars" },
        { " 8 Bars ", "8 bars" }, { "1/1", "1/1" },
    };

    for (auto& [text, name] : words)
    {
        INFO (text);
        CHECK (dsp::parseNote (text) == dsp::findNote (name));
    }

    for (const auto* bad : { "", "off", "1/7.", "3 bars", "1/0", "quarter", "1/9", "1/2 bar", "1.5 bars", "1/4 bar" })
    {
        INFO (bad);
        CHECK (dsp::parseNote (bad) == -1);
    }
}

TEST_CASE ("Note values come to the right seconds at 60, 90, 120 and 140 BPM, bars by the time signature")
{
    for (const double bpm : { 60.0, 90.0, 120.0, 140.0 })
    {
        INFO (bpm << " BPM");
        const auto beat = 60.0 / bpm;
        CHECK (secondsOf ("1/4", bpm) == Approx (beat));
        CHECK (secondsOf ("1/8.", bpm) == Approx (0.75 * beat));
        CHECK (secondsOf ("1/16T", bpm) == Approx (beat / 6));
        CHECK (secondsOf ("1/8Q", bpm) == Approx (0.4 * beat));
        CHECK (secondsOf ("1/4S", bpm) == Approx (4.0 / 7 * beat));
        CHECK (secondsOf ("2 bars", bpm) == Approx (8 * beat));
        CHECK (secondsOf ("2 bars", bpm, 3) == Approx (6 * beat));
    }

    // The older list some plugins keep takes its lengths from the same list.
    for (auto& d : dsp::divisions())
        CHECK (d.beats == Approx (dsp::noteBeats (dsp::findNote (d.name))));

    CHECK (dsp::divisions().size() == 15);
}

TEST_CASE ("Delay buffers hold every note value up to a bar at the slowest tempo, and longer times are held")
{
    CHECK (dsp::noteSeconds (dsp::findNote ("1/1"), dsp::slowestBpm) <= dsp::maxDelaySeconds);
    CHECK (dsp::syncedSeconds (dsp::findNote ("8 bars"), 0, 20, 4) == Approx (dsp::maxDelaySeconds));
    CHECK (dsp::syncedSeconds (-1, 0.25, 20, 4) == Approx (0.25));
    CHECK (dsp::syncedSeconds (dsp::findNote ("1/8."), 0.25, 140, 4) == Approx (0.75 * 60 / 140));
}

TEST_CASE ("A delay time starts where it should and glides to a new one without a jump")
{
    dsp::DelayTime time;
    time.prepare (rate);
    time.set (1000);
    CHECK (time.next() == Approx (1000));

    time.set (3000);
    float last = 1000, biggest = 0;

    for (int i = 0; i < static_cast<int> (rate); ++i)
    {
        const auto t = time.next();
        CHECK (t >= last - 1.0e-3f);
        biggest = std::max (biggest, t - last);
        last = t;
    }

    CHECK (last == Approx (3000).margin (0.001));
    CHECK (biggest < 2000.0f / (0.08f * static_cast<float> (rate)) * 1.01f);   // never faster than the glide's start

    // A jump (playback starting somewhere else) goes straight there.
    time.set (500, true);
    CHECK (time.next() == Approx (500));
}

//==============================================================================
// Delay

TEST_CASE ("The Delay's first repeat lands on its note at 90 and 140 BPM, from the first block")
{
    for (const double bpm : { 90.0, 140.0 })
        for (const auto* name : { "1/8.", "1/16T", "1/4", "1/2." })
        {
            INFO (name << " at " << bpm << " BPM");
            Harness h (BuiltinEffectKind::delay, { { "note", note (name) }, { "feedback", 0 }, { "lowCut", 20 }, { "highCut", 20000 } }, bpm);
            const auto out = h.impulses (2.5);
            const auto expected = secondsOf (name, bpm) * rate;
            CHECK (peakIndex (out, 1, out.getNumSamples()) == Approx (expected).margin (2));
        }

    // Free time in ms, when note is off.
    Harness h (BuiltinEffectKind::delay, { { "note", 0 }, { "timeMs", 123 }, { "feedback", 0 }, { "lowCut", 20 }, { "highCut", 20000 } });
    const auto out = h.impulses (0.5);
    CHECK (peakIndex (out, 1, out.getNumSamples()) == Approx (0.123 * rate).margin (2));
}

TEST_CASE ("The Delay in a rendered song repeats on its note at the song's tempo, its note given by name")
{
    for (const double bpm : { 90.0, 140.0 })
        for (const auto* name : { "1/8.", "1/16T" })
        {
            auto renderFirst = [&] (bool withDelay, const std::string& file)
            {
                auto doc = Json::parse (std::ifstream (test::repoRoot() / "tests" / "songs" / "beeps" / "song.json"));
                doc["tempo"] = bpm;

                if (withDelay)
                {
                    auto commands = Json::array ({ { { "type", "addEffect" }, { "insert", "master" },
                                                     { "effect", { { "type", "builtin" }, { "id", "d" }, { "kind", "delay" }, { "mix", 1 },
                                                                   { "params", { { "note", name }, { "feedback", 0 }, { "lowCut", 20 }, { "highCut", 20000 } } } } } } });
                    effects::resolveNamedParams (commands, doc);
                    doc["mixer"]["inserts"][0]["effects"] = Json::array ({ commands[0]["effect"] });
                }

                auto project = model::parseProject (doc);
                auto compiled = compileProject (test::getEngine(), project, { test::repoRoot() / "tests" / "songs" / "beeps", tracktion::Edit::forRendering });
                auto path = test::tempDir() / (file + ".wav");
                RenderOptions options;
                options.end = 960;
                options.tailSeconds = 1;
                renderToWav (compiled, project, path, options);
                const auto audio = analysis::loadAudio (path);
                return firstSound (audio.buffer, 0.02f) / audio.sampleRate;
            };

            INFO (name << " at " << bpm << " BPM");
            const auto dry = renderFirst (false, "simple-delay-dry");
            const auto wet = renderFirst (true, "simple-delay-wet");
            REQUIRE (dry >= 0);
            CHECK (wet - dry == Approx (secondsOf (name, bpm)).margin (3 / rate));
        }
}

TEST_CASE ("The Delay and Echo in a rendered song follow a tempo change while playing")
{
    // One beep at bar 5, after the tempo falls from 120 to 90 at beat 8: the Delay (reading the
    // Edit's tempo where each block plays) and Echo (through the host's play head), only their
    // repeats heard, repeat it a 1/8. at 90 BPM later, not at 120's.
    std::optional<juce::PluginDescription> echo;

    for (auto& d : ownPlugins().getPlugins())
        if (d.name == "Echo")
            echo = d;

    REQUIRE (echo);

    auto render = [&] (const char* effect, const std::string& file)
    {
        auto doc = Json::parse (std::ifstream (test::repoRoot() / "tests" / "songs" / "beeps" / "song.json"));
        doc["patterns"] = Json::array ({ { { "id", "one" }, { "notes", Json::array ({ { { "channel", "beep" }, { "start", 0 }, { "length", 240 }, { "velocity", 127 } } }) } } });
        doc["playlist"]["clips"] = Json::array ({ { { "type", "pattern" }, { "id", "c1" }, { "row", 0 }, { "start", 15360 }, { "length", 960 }, { "pattern", "one" } } });

        if (juce::String (effect) == "delay")
        {
            doc["mixer"]["inserts"][0]["effects"] = Json::array ({ { { "type", "builtin" }, { "id", "fx" }, { "kind", "delay" }, { "mix", 1 },
                { "params", { { "note", note ("1/8.") }, { "feedback", 0 }, { "lowCut", 20 }, { "highCut", 20000 } } } } });
        }
        else if (juce::String (effect) == "Echo")
        {
            const auto notes = gkp::dsp::noteNames (gkp::dsp::timeNoteCount);
            const Json params { { "Note", notes.indexOf ("1/8.") / static_cast<double> (notes.size() - 1) }, { "Feedback level", 0 }, { "Mix", 1 },
                                { "Wow", 0 }, { "Saturation", 0 } };
            doc["mixer"]["inserts"][0]["effects"] = Json::array ({ { { "type", "plugin" }, { "id", "fx" },
                { "plugin", { { "format", "VST3" }, { "uid", echo->createIdentifierString().toStdString() }, { "name", "Echo" }, { "params", params } } } } });
        }

        auto project = model::parseProject (doc);
        auto compiled = compileProject (test::getEngine(), project, { test::repoRoot() / "tests" / "songs" / "beeps", tracktion::Edit::forRendering });
        compiled.edit->tempoSequence.insertTempo (tracktion::BeatPosition::fromBeats (8), 90, 0.0f);
        compiled.edit->tempoSequence.updateTempoData();
        auto path = test::tempDir() / (file + ".wav");
        RenderOptions options;
        options.end = 15360 + 960;
        options.tailSeconds = 1;
        renderToWav (compiled, project, path, options);
        const auto audio = analysis::loadAudio (path);
        return firstSound (audio.buffer, 0.02f) / audio.sampleRate;
    };

    const auto dry = render ("", "tempo-change-dry");
    REQUIRE (dry > 4);
    CHECK (render ("delay", "tempo-change-delay") - dry == Approx (secondsOf ("1/8.", 90)).margin (3 / rate));
    // Echo's loop filters (its default low and high cut) move where the repeat crosses the threshold by a few samples.
    CHECK (render ("Echo", "tempo-change-echo") - dry == Approx (secondsOf ("1/8.", 90)).margin (8 / rate));
}

TEST_CASE ("The Delay's repeats duck under the input and come back when it stops")
{
    auto levels = [] (double duck)
    {
        Harness h (BuiltinEffectKind::delay, { { "note", note ("1/8") }, { "feedback", 60 }, { "duck", duck } });
        auto b = toneBurst (440, 3, 1.0, 0.5f);
        h.play (b);
        return std::pair { rmsDb (b, 0.5, 1.0), rmsDb (b, 1.3, 1.6) };
    };

    const auto [playingDry, afterDry] = levels (0);
    const auto [playingDucked, afterDucked] = levels (100);
    CHECK (playingDucked < playingDry - 12);
    CHECK (afterDucked > afterDry - 6);
}

TEST_CASE ("The Delay keeps its times at another sample rate, and a changed note glides without a click")
{
    for (const double sr : { 44100.0, 96000.0, 192000.0 })
    {
        INFO (sr);
        Harness h (BuiltinEffectKind::delay, { { "note", note ("1/8.") }, { "feedback", 0 }, { "lowCut", 20 }, { "highCut", 20000 } }, 120, sr);
        h.plugin->baseClassDeinitialise();
        h.plugin->baseClassInitialise ({ tracktion::TimePosition(), sr, 512 });
        const auto out = h.impulses (1);
        CHECK (peakIndex (out, 1, out.getNumSamples()) == Approx (0.375 * sr).margin (2));
    }

    // A sine through it, the note changed half-way: the repeats glide (pitch for a moment), no jump.
    Harness h (BuiltinEffectKind::delay, { { "note", note ("1/8") }, { "feedback", 30 }, { "lowCut", 20 }, { "highCut", 20000 } });
    auto b = toneBurst (220, 2, 2, 0.5f);
    juce::AudioBuffer<float> first (2, 48000), second (2, 48000);

    for (int ch = 0; ch < 2; ++ch)
    {
        first.copyFrom (ch, 0, b, ch, 0, 48000);
        second.copyFrom (ch, 0, b, ch, 48000, 48000);
    }

    h.play (first, 0);
    h.plugin->getAutomatableParameterByID ("note")->setParameter (static_cast<float> (note ("1/4")), juce::sendNotification);
    h.play (second, 1.0);

    auto maxStep = [] (const juce::AudioBuffer<float>& x, int from)
    {
        float most = 0;
        for (int i = from + 1; i < x.getNumSamples(); ++i) most = std::max (most, std::abs (x.getSample (0, i) - x.getSample (0, i - 1)));
        return most;
    };

    // Steady, the steps of a 220 Hz sine with its repeats; while the time glides, not much more.
    CHECK (maxStep (second, 0) < 2.5f * maxStep (first, 30000));
}

TEST_CASE ("The Delay sounds as the first delay did at the same settings")
{
    // The first delay's loop, as it was (its time started on its value).
    struct Old
    {
        effects::DelayLine lines[2];
        effects::OnePole lowCuts[2], highCuts[2];

        juce::AudioBuffer<float> run (juce::AudioBuffer<float> b, double seconds, float feedback, bool pingPong, float lowCut, float highCut, float width)
        {
            for (auto& l : lines) l.prepare (static_cast<int> (rate * 4.1));
            for (int ch = 0; ch < 2; ++ch) { lowCuts[ch].setCutoff (lowCut, rate); highCuts[ch].setCutoff (highCut, rate); }
            const auto d = static_cast<float> (std::min (4.0, seconds) * rate);

            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                auto l = b.getSample (0, i), r = b.getSample (1, i);
                const auto outL = lines[0].read (d), outR = lines[1].read (d);
                const auto fbL = highCuts[0].lowpass (lowCuts[0].highpass (outL)) * feedback;
                const auto fbR = highCuts[1].lowpass (lowCuts[1].highpass (outR)) * feedback;
                if (pingPong) { lines[0].push (0.5f * (l + r) + fbR); lines[1].push (fbL); }
                else          { lines[0].push (l + fbL); lines[1].push (r + fbR); }
                const auto mid = 0.5f * (outL + outR), side = 0.5f * (outL - outR) * width;
                b.setSample (0, i, mid + side);
                b.setSample (1, i, mid - side);
            }

            return b;
        }
    };

    struct Case { double note, timeMs, feedback, pingPong, lowCut, highCut, width; };

    for (auto c : { Case { 0, 300, 50, 0, 100, 8000, 100 }, Case { note ("1/8."), 250, 70, 1, 300, 3000, 60 }, Case { note ("1/16"), 250, 95, 0, 20, 20000, 0 } })
    {
        INFO ("note " << c.note << ", " << c.timeMs << " ms, feedback " << c.feedback);
        Harness h (BuiltinEffectKind::delay, { { "note", c.note }, { "timeMs", c.timeMs }, { "feedback", c.feedback }, { "pingPong", c.pingPong },
                                               { "lowCut", c.lowCut }, { "highCut", c.highCut }, { "width", c.width } });
        auto input = toneBurst (330, 3, 0.2, 0.5f);
        auto now = input;
        h.play (now);
        const auto seconds = c.note > 0 ? secondsOf (dsp::noteValues()[static_cast<size_t> (c.note - 1)].name, 120) : c.timeMs / 1000;
        const auto before = Old().run (input, seconds, static_cast<float> (c.feedback / 100), c.pingPong > 0,
                                       static_cast<float> (c.lowCut), static_cast<float> (c.highCut), static_cast<float> (c.width / 100));

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < now.getNumSamples(); ++i)
            {
                INFO ("sample " << i);
                REQUIRE (now.getSample (ch, i) == Approx (before.getSample (ch, i)).margin (1.0e-5));
            }
    }
}

//==============================================================================
// Reverb

TEST_CASE ("The Reverb's synced pre-delay lands on its note, and a synced decay falls 60 dB within its note")
{
    for (const double bpm : { 90.0, 140.0 })
    {
        INFO (bpm << " BPM");
        const std::map<std::string, double> plain { { "diffusion", 0 }, { "lowCut", 20 }, { "damping", 20000 } };
        auto withNote = plain;
        withNote["preDelayNote"] = note ("1/16");
        auto withMs = plain;
        withMs["preDelayMs"] = 0;

        Harness synced (BuiltinEffectKind::reverb, withNote, bpm), unsynced (BuiltinEffectKind::reverb, withMs, bpm);
        const auto a = firstSound (synced.impulses (1)), b = firstSound (unsynced.impulses (1));
        REQUIRE (b > 0);
        CHECK (a - b == Approx (secondsOf ("1/16", bpm) * rate - 1).margin (2));

        // A bar's tail: 30 dB down half a bar on.
        const auto bar = secondsOf ("1/1", bpm);
        Harness tail (BuiltinEffectKind::reverb, { { "decayNote", note ("1/1") }, { "damping", 20000 }, { "lowCut", 20 }, { "diffusion", 80 } }, bpm);
        auto burst = toneBurst (300, 0.3 + bar * 1.5, 0.05, 0.5f);
        tail.play (burst);
        const auto drop = rmsDb (burst, 0.3, 0.4) - rmsDb (burst, 0.3 + bar / 2, 0.4 + bar / 2);
        CHECK (drop == Approx (30).margin (6));
    }
}

TEST_CASE ("The Reverb sounds as the first reverb did at the same settings")
{
    // The first reverb, as it was: a hall, nothing cut above, no ducking.
    constexpr int n = 8;

    struct Old
    {
        effects::DelayLine preDelay, diffusers[4], lines[n];
        effects::OnePole damping[n], lowCut;

        juce::AudioBuffer<float> run (juce::AudioBuffer<float> b, float preMs, float size, float decay, float dampingHz, float lowCutHz, float width, float diffusionPct)
        {
            constexpr float base[] { 29.7f, 37.1f, 41.1f, 43.7f, 47.9f, 53.3f, 59.9f, 67.1f }, diff[] { 4.7f, 3.6f, 12.7f, 9.3f };
            preDelay.prepare (static_cast<int> (rate * 0.26));
            for (auto& d : diffusers) d.prepare (static_cast<int> (rate * 0.03));
            for (auto& l : lines) l.prepare (static_cast<int> (rate * 0.21));
            float lengths[n], gains[n];
            const auto scale = 0.4f + 2.6f * size;

            for (int l = 0; l < n; ++l)
            {
                lengths[l] = base[l] * scale * 0.001f * static_cast<float> (rate);
                gains[l] = std::pow (10.0f, -3.0f * lengths[l] / (decay * static_cast<float> (rate)));
                damping[l].setCutoff (dampingHz, rate);
            }

            lowCut.setCutoff (lowCutHz, rate);
            const auto pre = std::max (1.0f, preMs * 0.001f * static_cast<float> (rate));
            const auto diffusion = 0.75f * diffusionPct;

            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                preDelay.push (lowCut.highpass (0.5f * (b.getSample (0, i) + b.getSample (1, i))));
                auto x = preDelay.read (pre);

                for (int d = 0; d < 4; ++d)
                {
                    const auto delayed = diffusers[d].read (diff[d] * 0.001f * static_cast<float> (rate));
                    const auto v = x + diffusion * delayed;
                    diffusers[d].push (v);
                    x = delayed - diffusion * v;
                }

                float out[n], h[n];
                for (int l = 0; l < n; ++l) out[l] = damping[l].lowpass (lines[l].read (lengths[l])) * gains[l];
                std::copy (out, out + n, h);

                for (int len = 1; len < n; len *= 2)
                    for (int s = 0; s < n; s += 2 * len)
                        for (int k = s; k < s + len; ++k) { const auto p = h[k], q = h[k + len]; h[k] = p + q; h[k + len] = p - q; }

                for (int l = 0; l < n; ++l) lines[l].push (h[l] * 0.35355339f + (l % 2 == 0 ? x : -x) * 0.5f);
                const auto L = out[0] + out[2] + out[4] + out[6], R = out[1] + out[3] + out[5] + out[7];
                const auto mid = 0.25f * (L + R), side = 0.25f * (L - R) * width;
                b.setSample (0, i, mid + side);
                b.setSample (1, i, mid - side);
            }

            return b;
        }
    };

    struct Case { double pre, size, decay, damping, lowCut, width, diffusion; };

    for (auto c : { Case { 10, 50, 2, 6000, 150, 100, 70 }, Case { 40, 100, 9, 4000, 250, 60, 80 }, Case { 0, 25, 0.6, 7000, 200, 80, 0 } })
    {
        Harness h (BuiltinEffectKind::reverb, { { "preDelayMs", c.pre }, { "size", c.size }, { "decay", c.decay }, { "damping", c.damping },
                                                { "lowCut", c.lowCut }, { "width", c.width }, { "diffusion", c.diffusion } });
        auto input = toneBurst (440, 2, 0.1, 0.5f);
        auto now = input;
        h.play (now);
        const auto before = Old().run (input, static_cast<float> (c.pre), static_cast<float> (c.size / 100), static_cast<float> (c.decay),
                                       static_cast<float> (c.damping), static_cast<float> (c.lowCut), static_cast<float> (c.width / 100),
                                       static_cast<float> (c.diffusion / 100));

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < now.getNumSamples(); ++i)
                REQUIRE (now.getSample (ch, i) == Approx (before.getSample (ch, i)).margin (1.0e-5));
    }
}

TEST_CASE ("Every Reverb type rings and dies away, its tail ducks under the input, and its high cut darkens it")
{
    for (int type = 0; type < 4; ++type)
    {
        INFO (effects::ReverbCore::typeNames()[static_cast<size_t> (type)]);
        Harness h (BuiltinEffectKind::reverb, { { "type", type }, { "decay", 1.5 } });
        auto b = toneBurst (440, 4, 0.1);
        h.play (b);
        CHECK (rmsDb (b, 0.1, 0.4) > -40);
        CHECK (rmsDb (b, 3.5, 4.0) < rmsDb (b, 0.1, 0.4) - 60);
    }

    auto during = [] (double duck)
    {
        Harness h (BuiltinEffectKind::reverb, { { "duck", duck }, { "decay", 3 } });
        auto b = toneBurst (440, 1.5, 1.0);
        h.play (b);
        return rmsDb (b, 0.5, 1.0);
    };

    CHECK (during (100) < during (0) - 12);

    auto highs = [] (double highCut)
    {
        Harness h (BuiltinEffectKind::reverb, { { "highCut", highCut }, { "damping", 20000 } });
        auto b = toneBurst (8000, 1, 0.2, 0.5f);
        h.play (b);
        return rmsDb (b, 0.2, 0.6);
    };

    CHECK (highs (1000) < highs (20000) - 10);
}

//==============================================================================
// Both

TEST_CASE ("The Delay and Reverb never put out a NaN, an infinity or a denormal, whatever they're set to")
{
    std::mt19937 random (7);

    for (const auto kind : { BuiltinEffectKind::delay, BuiltinEffectKind::reverb })
    {
        auto& info = effects::getEffectInfo (kind);

        for (int round = 0; round < 12; ++round)
        {
            std::map<std::string, double> params;

            for (auto& p : info.params)
            {
                // The ends of every range, and in between.
                const auto pick = std::uniform_int_distribution<int> (0, 2) (random);
                auto v = pick == 0 ? p.min : pick == 1 ? p.max : p.min + (p.max - p.min) * std::uniform_real_distribution<double> (0, 1) (random);
                params[p.id] = p.choices.empty() ? v : std::round (v);
            }

            INFO (model::toString (kind) << " round " << round);
            Harness h (kind, params, round % 2 == 0 ? 20 : 300);
            auto b = toneBurst (200, 3, 0.05, 1.0f);
            h.play (b);
            CHECK (clean (b));
        }
    }
}

TEST_CASE ("The Delay and Reverb: every parameter automatable, presets by name, bypass, and their times read back")
{
    for (const auto kind : { BuiltinEffectKind::delay, BuiltinEffectKind::reverb })
    {
        auto edit = tracktion::Edit::createSingleTrackEdit (test::getEngine());
        model::BuiltinEffect effect;
        effect.id = "fx";
        effect.kind = kind;
        effect.bypass = true;
        auto plugin = effects::createEffect (*edit, effect);
        CHECK_FALSE (plugin->isEnabled());

        for (auto& p : effects::getEffectInfo (kind).params)
        {
            INFO (p.id);
            CHECK (p.isAutomatable());
            CHECK (effects::findAutomatableParam (*plugin, kind, p.id).first != nullptr);
            CHECK (p.defaultValue >= p.min);
            CHECK (p.defaultValue <= p.max);
        }

        // Every factory preset loads.
        const auto& presets = presets::factory()[model::toString (kind)];
        CHECK (presets.size() >= 10);

        for (auto& preset : presets)
        {
            INFO (preset["name"].get<std::string>());
            model::BuiltinEffect e;
            e.id = "fx";
            e.kind = kind;

            for (auto& [id, value] : preset["params"].items())
                e.params[id] = value.get<double>();

            CHECK_NOTHROW (effects::createEffect (*edit, e));
        }
    }

    // The presets the issues ask for, their notes where their names say.
    auto find = [] (const char* kind, const char* name)
    {
        for (auto& p : presets::factory()[kind])
            if (p["name"] == name)
                return p["params"];
        return Json();
    };

    CHECK (find ("delay", "1/8 dotted ping-pong")["note"] == note ("1/8."));
    CHECK (find ("delay", "Quarter echo")["note"] == note ("1/4"));
    CHECK (find ("delay", "1/16 triplet")["note"] == note ("1/16T"));
    CHECK (find ("delay", "Slapback")["note"] == 0);
    CHECK (find ("delay", "Dub throw").is_object());
    CHECK (find ("reverb", "Snare plate")["type"] == 2);
    CHECK (find ("reverb", "Vocal hall").is_object());
    CHECK (find ("reverb", "Small room").is_object());
    CHECK (find ("reverb", "Synced 1/16 pre-delay")["preDelayNote"] == note ("1/16"));

    // The times in ms at a tempo, with their notes by name.
    model::BuiltinEffect delay;
    delay.kind = BuiltinEffectKind::delay;
    auto times = effects::describeTimes (delay, 120, 4);
    CHECK (times["note"] == "1/8.");
    CHECK (times["delayMs"] == Approx (375));
    delay.params["note"] = note ("8 bars");
    times = effects::describeTimes (delay, 60, 4);
    CHECK (times["delayMs"] == Approx (20000));
    CHECK (times["delayMsHeld"] == true);

    model::BuiltinEffect reverb;
    reverb.kind = BuiltinEffectKind::reverb;
    reverb.params = { { "preDelayNote", note ("1/16") }, { "decayNote", note ("1/1") } };
    delay.params["note"] = 40;   // out of range in a hand-edited song: held at the longest it has
    CHECK (effects::describeTimes (delay, 120, 4)["note"] == "8 bars");

    times = effects::describeTimes (reverb, 140, 4);
    CHECK (times["preDelayMs"] == Approx (107.1).margin (0.05));
    CHECK (times["decayMs"] == Approx (1714.3).margin (0.05));
    CHECK (times["decayNote"] == "1/1");
}

TEST_CASE ("Effect parameters can be given by name in commands")
{
    auto& delay = *effects::getEffectInfo (BuiltinEffectKind::delay).findParam ("note");
    CHECK (effects::choiceFromName (delay, "1/8.") == note ("1/8."));
    CHECK (effects::choiceFromName (delay, "1/24") == note ("1/16T"));
    CHECK (effects::choiceFromName (delay, "1/8 dotted") == note ("1/8."));
    CHECK (effects::choiceFromName (delay, "2 bars") == note ("2 bars"));
    CHECK (effects::choiceFromName (delay, "off") == 0);
    CHECK_THROWS (effects::choiceFromName (delay, "16 bars"));
    CHECK_THROWS (effects::choiceFromName (delay, "fast"));
    CHECK (effects::choiceFromName (*effects::getEffectInfo (BuiltinEffectKind::reverb).findParam ("type"), "Plate") == 2);
    CHECK (effects::choiceFromName (*effects::getEffectInfo (BuiltinEffectKind::delay).findParam ("pingPong"), "on") == 1);

    const auto doc = Json::parse (R"({ "mixer": { "inserts": [ { "id": "bus", "effects": [ { "type": "builtin", "id": "r", "kind": "reverb" } ] } ] } })");
    auto commands = Json::parse (R"([
        { "type": "addEffect", "insert": "bus", "effect": { "type": "builtin", "id": "d", "kind": "delay", "params": { "note": "1/16T", "feedback": 30 } } },
        { "type": "updateEffect", "insert": "bus", "effect": "r", "changes": { "params": { "preDelayNote": "1/32", "decayNote": "2 bars", "type": "room" } } }
    ])");
    commands.push_back (Json::parse (R"({ "type": "updateEffect", "insert": "bus", "effect": "d", "changes": { "params": { "note": "1/4" } } })"));
    effects::resolveNamedParams (commands, doc);
    CHECK (commands[2]["changes"]["params"]["note"] == note ("1/4"));   // added in the same batch
    CHECK (commands[0]["effect"]["params"]["note"] == note ("1/16T"));
    CHECK (commands[0]["effect"]["params"]["feedback"] == 30);
    CHECK (commands[1]["changes"]["params"]["preDelayNote"] == note ("1/32"));
    CHECK (commands[1]["changes"]["params"]["decayNote"] == note ("2 bars"));
    CHECK (commands[1]["changes"]["params"]["type"] == 1);
}

TEST_CASE ("A song saved with the first delay's sync loads with its note, automation and user presets moved along")
{
    // The first sync list: off, 1/32, 1/16, 1/16., 1/8T, 1/8, 1/8., 1/4T, 1/4, 1/4., 1/2, 1 bar.
    const char* oldNames[] { "off", "1/32", "1/16", "1/16.", "1/8T", "1/8", "1/8.", "1/4T", "1/4", "1/4.", "1/2", "1/1" };

    for (int i = 0; i < 12; ++i)
    {
        Json params { { "sync", i } };
        CHECK (model::upgradeBuiltinParams ("delay", params));
        CHECK_FALSE (params.contains ("sync"));
        CHECK (params["note"] == (i == 0 ? 0.0 : note (oldNames[i])));
    }

    // A delay at its defaults saves no params, but its automation of sync moves along too.
    {
        auto doc = Json::parse (R"({ "schemaVersion": 5, "mixer": { "inserts": [ { "id": "bus", "effects": [ { "type": "builtin", "id": "d", "kind": "delay" } ] } ] },
            "playlist": { "clips": [ { "type": "automation", "target": { "scope": "effect", "insert": "bus", "effect": "d", "param": "sync" },
                                       "points": [ { "time": 0, "value": 8 } ] } ] } })");
        CHECK (model::hasOldBuiltinParams (doc));
        model::migrateProject (doc);
        CHECK (doc["playlist"]["clips"][0]["target"]["param"] == "note");
        CHECK (doc["playlist"]["clips"][0]["points"][0]["value"] == note ("1/4"));
        CHECK_FALSE (model::hasOldBuiltinParams (doc));
    }

    const auto file = test::tempDir() / "old-delay.json";
    {
        std::ofstream out (file);
        out << R"({ "schemaVersion": 5, "tempo": 100, "channels": [], "patterns": [],
                    "playlist": { "rows": [], "clips": [ { "type": "automation", "id": "a", "row": 0, "start": 0, "length": 3840,
                        "target": { "scope": "effect", "insert": "bus", "effect": "d", "param": "sync" },
                        "points": [ { "time": 0, "value": 6 }, { "time": 1920, "value": 11 } ] } ] },
                    "mixer": { "inserts": [ { "id": "master" }, { "id": "bus", "effects": [
                        { "type": "builtin", "id": "d", "kind": "delay", "params": { "sync": 6, "feedback": 50 } },
                        { "type": "builtin", "id": "r", "kind": "reverb", "params": { "preDelayMs": 20 } } ] } ] } })";
    }

    const auto project = model::loadProject (file);
    auto compiled = compileProject (test::getEngine(), project, { test::tempDir(), tracktion::Edit::forRendering });
    auto* plugin = compiled.plugins.at ("effect:bus/d");
    CHECK (plugin->getAutomatableParameterByID ("note")->getCurrentValue() == Approx (note ("1/8.")));
    CHECK (plugin->getAutomatableParameterByID ("feedback")->getCurrentValue() == Approx (50));
    CHECK (plugin->getAutomatableParameterByID ("duck")->getCurrentValue() == Approx (0));

    auto* reverb = compiled.plugins.at ("effect:bus/r");
    CHECK (reverb->getAutomatableParameterByID ("preDelayNote")->getCurrentValue() == Approx (0));
    CHECK (reverb->getAutomatableParameterByID ("type")->getCurrentValue() == Approx (0));
    CHECK (reverb->getAutomatableParameterByID ("highCut")->getCurrentValue() == Approx (20000));

    const auto doc = model::projectToJson (project);
    const auto& clip = doc["playlist"]["clips"][0];
    CHECK (clip["target"]["param"] == "note");
    CHECK (clip["points"][0]["value"] == note ("1/8."));
    CHECK (clip["points"][1]["value"] == note ("1/1"));

    // The song's summary gives the delay's time at its tempo.
    const auto summary = summarizeProject (project);
    CHECK (summary["mixer"][1]["effects"][0]["times"]["delayMs"] == Approx (450));

    // A user preset saved with the first sync comes back with its note.
    const auto folder = test::tempDir() / "old-delay-presets";
    std::filesystem::create_directories (folder / "delay");
    std::ofstream (folder / "delay" / "Mine.json") << R"({ "params": { "sync": 8, "feedback": 30 }, "mix": 0.3 })";
    const auto listed = presets::list ("delay", folder);
    CHECK (listed["user"][0]["params"]["note"] == note ("1/4"));
    CHECK_FALSE (listed["user"][0]["params"].contains ("sync"));
}
