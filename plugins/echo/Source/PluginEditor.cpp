#include "PluginEditor.h"

namespace echo
{

namespace
{
    const juce::Colour coral (0xffff7a59);
    using Page = gkp::PadEffectEditor::Page;

    std::vector<Page> echoPages()
    {
        const auto notes = gkp::dsp::noteNames (gkp::dsp::timeNoteCount);
        std::vector<Page> list {
            { "Delay",
              { { id::freeMs, "Time" }, { id::ratio, "Ratio" }, { id::feedbackLevel, "Feedback" }, { id::crossfeed, "Crossfeed" },
                { id::lowCut, "Low cut" }, { id::highCut, "High cut" }, { id::saturation, "Saturation" }, { id::wow, "Wow" },
                { id::wowRate, "Wow rate" }, { id::diffusion, "Diffusion" }, { id::duck, "Duck" }, { id::width, "Width" }, { id::mix, "Mix" } },
              { { id::sync, "Sync" }, { id::link, "Link" }, { id::freeze, "Freeze" } },
              { { id::routing, routingNames, "Routing" }, { id::note, notes, "Note" }, { id::character, characterNames, "Character" } } },
            { "Colour",
              { { id::age, "Age" }, { id::flutter, "Flutter" }, { id::resonance, "Resonance" }, { id::bellFreq, "Bell freq" },
                { id::bellGain, "Bell gain", true }, { id::diffusionSize, "Smear size" }, { id::pitch, "Pitch", true }, { id::freeMsRight, "Right time" } },
              { { id::reverse, "Reverse" }, { id::wowSync, "Wow sync" } },
              { { id::filter, filterNames, "Filter" }, { id::drive, driveNames, "Drive" }, { id::timeChange, timeChangeNames, "Time change" },
                { id::noteRight, notes, "Right note" }, { id::wowNote, notes, "Wow note" } } },
            { "Taps",
              { { id::taps, "Taps" }, { id::groove, "Groove", true }, { id::feel, "Feel", true }, { id::taper, "Taper" }, { id::spread, "Spread" } },
              {},
              { { id::tapNote, notes, "Tap note" } } },
            { "Mod",
              { { id::duckThreshold, "Duck thresh" }, { id::duckRelease, "Duck release" }, { id::gate, "Input gate" },
                { id::lfoRate (0), "LFO 1 rate" }, { id::lfoDepth (0), "LFO 1 depth", true }, { id::lfoRate (1), "LFO 2 rate" }, { id::lfoDepth (1), "LFO 2 depth", true } },
              { { id::duckSync, "Duck sync" }, { id::lfoSync (0), "LFO 1 sync" }, { id::lfoSync (1), "LFO 2 sync" } },
              { { id::duckNote, notes, "Duck note" }, { id::lfoTarget (0), lfoTargetNames, "LFO 1 moves" }, { id::lfoShape (0), lfoShapeNames, "LFO 1 shape" },
                { id::lfoNote (0), notes, "LFO 1 note" }, { id::lfoTarget (1), lfoTargetNames, "LFO 2 moves" }, { id::lfoShape (1), lfoShapeNames, "LFO 2 shape" },
                { id::lfoNote (1), notes, "LFO 2 note" } } },
        };

        // Each tap's level and pan, eight to a page, and all sixteen tones.
        for (int first : { 0, 8 })
        {
            Page page { "Taps " + juce::String (first + 1) + "-" + juce::String (first + 8), {}, {}, {} };

            for (int t = first; t < first + 8; ++t)
                page.knobs.push_back ({ id::tapLevel (t), "Level " + juce::String (t + 1) });

            for (int t = first; t < first + 8; ++t)
                page.knobs.push_back ({ id::tapPan (t), "Pan " + juce::String (t + 1), true });

            list.insert (list.begin() + 3 + (first / 8), page);
        }

        Page tones { "Tones", {}, {}, {} };

        for (int t = 0; t < maxTaps; ++t)
            tones.knobs.push_back ({ id::tapTone (t), "Tone " + juce::String (t + 1) });

        list.insert (list.begin() + 5, tones);
        return list;
    }
}

Editor::Editor (Processor& p)
    : PadEffectEditor (p, "Echo Delay", "tape and dub on the tempo", coral, echoPages(), echo::padParams, id::padX, id::padY),
      processor (p)
{
}

void Editor::drawPad (juce::Graphics& g, juce::Rectangle<float> area)
{
    // Two seconds of repeats: the left side's up from the middle, the right side's down.
    const auto time = std::max (0.001f, processor.timeSeconds.load());
    const auto feedback = get (id::freeze) >= 0.5f ? 1.0f : std::min (1.0f, get (id::feedbackLevel));
    const auto mode = juce::roundToInt (get (id::routing));
    const auto taps = juce::roundToInt (get (id::taps));
    const auto ratio = get (id::ratio);
    const auto window = std::max (2.0f, time * 4);
    const auto mid = area.getCentreY();
    const auto x = [&] (float t) { return area.getX() + area.getWidth() * t / window; };

    g.setColour (theme.line.withAlpha (0.5f));
    g.drawHorizontalLine (juce::roundToInt (mid), area.getX(), area.getRight());

    auto bar = [&] (float t, float gain, bool up, float alpha)
    {
        if (t > window || gain < 0.01f)
            return;

        const auto h = (area.getHeight() / 2 - 6) * gain;
        g.setColour (accent.withAlpha (alpha));
        g.fillRoundedRectangle (x (t) - 3, up ? mid - h : mid, 6, h, 2);
    };

    bar (0, 1, true, 0.9f);
    bar (0, 1, false, 0.9f);

    if (taps >= 2)
    {
        // The taps, each where it falls and as loud as it is, the pattern going round.
        const auto spacing = std::max (0.001f, processor.tapSeconds.load());
        const auto taper = get (id::taper), groove = get (id::groove), feel = get (id::feel);

        for (int round = 0; round < 8; ++round)
        {
            const auto fall = std::pow (feedback, static_cast<float> (round));

            for (int k = 0; k < taps; ++k)
            {
                const auto swing = (k % 2 == 1 ? groove * 0.5f : 0.0f) + feel * 0.08f * static_cast<float> (k);
                const auto at = spacing * (static_cast<float> (round * taps + k + 1) + swing);
                const auto gain = fall * get (id::tapLevel (k)) * (1 - taper * static_cast<float> (k) / static_cast<float> (taps)) * 0.9f;
                const auto pan = get (id::tapPan (k)) + (k % 2 == 0 ? -0.8f : 0.8f) * get (id::spread);
                bar (at, gain, pan <= 0, 0.8f);
            }
        }

        return;
    }

    for (int k = 1; k < 40; ++k)
    {
        const auto gain = std::pow (feedback, static_cast<float> (k)) * 0.9f;

        if (mode == 1)
        {
            bar (time * k, gain, k % 2 == 1, 0.8f);
        }
        else if (mode == 2)
        {
            bar (time * k, gain, true, 0.8f);
            bar (time * ratio * k, gain, false, 0.8f);
        }
        else
        {
            bar (time * k, gain, true, 0.8f);
            bar (time * k, gain, false, 0.8f);
        }
    }

    g.setColour (theme.faint);
    g.setFont (gkp::font (9));
    g.drawText (juce::String (juce::roundToInt (time * 1000)) + " ms", area.reduced (6, 4).toNearestInt().withTrimmedTop (area.getHeight() / 2).withTrimmedBottom (20), juce::Justification::bottomRight);
}

void Editor::drawStatus (juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto level = juce::jlimit (0.0f, 1.0f, processor.inputLevel.load() * 3);
    g.setColour (theme.control);
    g.fillRoundedRectangle (area.toFloat().withHeight (4).withY (area.getCentreY() - 2), 2);
    g.setColour (accent.withAlpha (0.7f));
    g.fillRoundedRectangle (area.toFloat().withHeight (4).withY (area.getCentreY() - 2).withWidth (area.getWidth() * level), 2);
}

} // namespace echo
