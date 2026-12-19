// Swirl Phaser and Reel Flanger in songs: keyed by another channel through the plugin sidechain
// route, locked to the bar in every render, and their latency compensated.

#include "TestHelpers.h"

#include "analysis/Analysis.h"
#include "compiler/EditCompiler.h"
#include "model/Project.h"
#include "plugins/PluginCatalog.h"
#include "render/Render.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <fstream>

using namespace gk;
using Catch::Approx;
using model::Json;

namespace
{
    PluginCatalog& catalog()
    {
        static PluginCatalog plugins (test::getEngine(), test::tempDir() / "sweep-plugins.xml");
        return plugins;
    }

    Json pluginRef (const juce::String& name, const Json& params)
    {
        for (auto& d : catalog().getPlugins())
            if (d.name == name)
                return { { "format", "VST3" }, { "uid", d.createIdentifierString().toStdString() }, { "name", name.toStdString() }, { "params", params } };

        FAIL ("no plugin " << name);
        return {};
    }

    Json song (const std::string& name)
    {
        return Json::parse (std::ifstream (test::repoRoot() / "tests" / "songs" / name / "song.json"));
    }

    /** The sidechain song (a kick on beats 1 and 3, a held pad) with the pad's insert running
        `plugin`, keyed by the kick when `keyed`. */
    Json keyedSong (const juce::String& plugin, const Json& params, bool keyed, double bpm = 120)
    {
        auto doc = song ("sidechain");
        doc["tempo"] = bpm;
        Json effect { { "type", "plugin" }, { "id", "sweep" }, { "plugin", pluginRef (plugin, params) } };

        if (keyed)
            effect["sidechain"] = "kick";

        for (auto& insert : doc["mixer"]["inserts"])
            if (insert["id"] == "pads")
                insert["effects"] = Json::array ({ effect });

        return doc;
    }

    juce::AudioBuffer<float> render (const Json& doc, const std::string& file, const std::string& folder = "sidechain")
    {
        auto project = model::parseProject (doc);
        model::validateOrThrow (project);
        auto compiled = compileProject (test::getEngine(), project, { test::repoRoot() / "tests" / "songs" / folder, tracktion::Edit::forRendering });
        const auto path = test::tempDir() / (file + ".wav");
        RenderOptions options;
        options.tailSeconds = 0.5;
        renderToWav (compiled, project, path, options);
        return analysis::loadAudio (path).buffer;
    }

    double difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        double sum = 0;
        const auto n = std::min (a.getNumSamples(), b.getNumSamples());

        for (int c = 0; c < std::min (a.getNumChannels(), b.getNumChannels()); ++c)
            for (int i = 0; i < n; ++i)
                sum += std::pow (a.getSample (c, i) - b.getSample (c, i), 2.0);

        return sum;
    }

    /** The envelope from the sidechain, eight octaves up at full level, and the LFO still (Swirl's
        sweep starting low, so the pad's bass hears it move). */
    Json envelopeFromKey (const juce::String& plugin)
    {
        Json params { { "Envelope source", 1 }, { "Envelope amount", 1 }, { "LFO depth", 0 } };

        if (plugin == "Swirl Phaser")
            params["Frequency"] = 0.1;

        return params;
    }
}

TEST_CASE ("A plugin effect's sidechain is saved, loaded and checked like a built-in effect's")
{
    auto doc = keyedSong ("Swirl Phaser", Json::object(), true);
    auto project = model::parseProject (doc);
    CHECK (model::validate (project).empty());

    const auto& effect = std::get<model::PluginEffect> (project.mixer.inserts[2].effects[0]);
    REQUIRE (effect.sidechain);
    CHECK (*effect.sidechain == "kick");
    CHECK (model::toJson (project)["mixer"]["inserts"][2]["effects"][0]["sidechain"] == "kick");

    // Nothing to key from, or keying from itself.
    for (const auto* source : { "nothing", "pads" })
    {
        auto bad = doc;
        bad["mixer"]["inserts"][2]["effects"][0]["sidechain"] = source;
        const auto issues = model::validate (model::parseProject (bad));
        REQUIRE (issues.size() == 1);
        CHECK (issues[0].path == "/mixer/inserts/2/effects/0/sidechain");
    }

    // A song saved before plugins could be keyed loads as it was: no sidechain.
    auto old = keyedSong ("Swirl Phaser", Json::object(), false);
    const auto loaded = model::parseProject (old);
    CHECK_FALSE (std::get<model::PluginEffect> (loaded.mixer.inserts[2].effects[0]).sidechain);
    CHECK_FALSE (model::toJson (loaded)["mixer"]["inserts"][2]["effects"][0].contains ("sidechain"));
}

TEST_CASE ("The kick drives Swirl's and Reel's sweep through the plugin sidechain")
{
    for (const auto* plugin : { "Swirl Phaser", "Reel Flanger" })
    {
        INFO (plugin);
        const auto keyed = render (keyedSong (plugin, envelopeFromKey (plugin), true), "sweep-keyed");
        const auto unkeyed = render (keyedSong (plugin, envelopeFromKey (plugin), false), "sweep-unkeyed");
        const auto own = render (keyedSong (plugin, Json::object(), true), "sweep-key-unused");
        const auto ownAgain = render (keyedSong (plugin, Json::object(), false), "sweep-key-unused-again");

        // Keyed, the kick moves the sweep; with the envelope on its own input the key changes nothing.
        CHECK (difference (keyed, unkeyed) > 1.0);
        CHECK (difference (own, ownAgain) < 1e-6);
    }
}

TEST_CASE ("Swirl's and Reel's synced sweeps are the same in every render, at any tempo")
{
    for (const auto bpm : { 90.0, 140.0 })
    {
        for (const auto* plugin : { "Swirl Phaser", "Reel Flanger" })
        {
            INFO (plugin << " at " << bpm);
            const Json params { { "Sync", 1 }, { "Feedback", 0.8 } };
            const auto first = render (keyedSong (plugin, params, false, bpm), "sweep-first");
            const auto second = render (keyedSong (plugin, params, false, bpm), "sweep-second");
            CHECK (difference (first, second) < 1e-9);
        }
    }
}

TEST_CASE ("Reel's latency is compensated: at mix 0 it lines up with the dry sound")
{
    auto onset = [] (const Json& doc, const std::string& file)
    {
        const auto audio = render (doc, file, "beeps");

        for (int i = 0; i < audio.getNumSamples(); ++i)
            if (std::abs (audio.getSample (0, i)) > 0.02f)
                return i;

        return -1;
    };

    auto dry = song ("beeps");
    auto through = dry;
    through["mixer"]["inserts"][0]["effects"] = Json::array ({ { { "type", "plugin" }, { "id", "fx" },
                                                                 { "plugin", pluginRef ("Reel Flanger", { { "Mix", 0.5 } }) } } });
    const auto at = onset (dry, "reel-dry");
    REQUIRE (at >= 0);
    CHECK (std::abs (onset (through, "reel-through") - at) <= 2);
}
