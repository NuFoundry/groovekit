#include "PluginEditor.h"
#include "SweepPicture.h"

namespace reel
{

namespace
{
    const juce::Colour teal (0xff4fd1c5);
    using Page = gkp::PadEffectEditor::Page;
    namespace mid = gkp::mod::id;

    std::vector<Page> sweepPages()
    {
        const auto notes = gkp::dsp::noteNames();
        std::vector<Page> list {
            { "Sweep",
              { { id::delayMs, "Delay" }, { id::depth, "Depth" }, { id::feedback, "Feedback", true }, { id::mix, "Mix", true },
                { id::pastZero, "Past zero" }, { id::glide, "Glide" }, { mid::rate, "Rate" }, { mid::lfoDepth, "LFO depth" }, { mid::phase, "Phase" } },
              { { mid::sync, "Sync" }, { mid::freeze, "Freeze" } },
              { { id::mode, modeNames, "Mode" }, { mid::division, notes, "Division" }, { mid::lfoShape, gkp::mod::shapeNames, "Shape" },
                { id::delayNote, noteChoices(), "Note" }, { id::direction, directionNames, "Direction" } } },
            { "Colour",
              { { id::feedbackLowCut, "Fb low cut" }, { id::feedbackHighCut, "Fb high cut" }, { id::drive, "Drive" }, { id::bounce, "Bounce" },
                { id::age, "Age" }, { id::lowCut, "Low cut" }, { id::highCut, "High cut" }, { id::output, "Output", true },
                { mid::smooth, "Smooth" }, { mid::stereoPhase, "Stereo" } },
              {},
              { { id::character, characterNames, "Character" }, { mid::stereoMode, gkp::mod::stereoNames, "Stereo" },
                { mid::retrigger, gkp::mod::retriggerNames, "Retrigger" }, { id::quality, qualityNames, "Quality" } } },
            { "Envelope",
              { { mid::envAmount, "Amount", true }, { mid::envAttack, "Attack" }, { mid::envRelease, "Release" }, { mid::envThreshold, "Threshold" } },
              { { mid::envSync, "Release sync" } },
              { { mid::envSource, gkp::mod::sourceNames, "Source" }, { mid::envNote, notes, "Release note" } } },
            { "Steps",
              { { mid::stepCount, "Steps" }, { mid::stepAmount, "Amount", true }, { mid::stepGlide, "Glide" }, { mid::stepSwing, "Swing" } },
              { { mid::stepsOn, "Steps on" } },
              { { mid::stepDivision, notes, "Step note" } } },
        };

        for (int i = 0; i < 16; ++i)
            list.back().knobs.push_back ({ mid::step (i), juce::String (i + 1), true });

        return list;
    }
}

Editor::Editor (Processor& p)
    : PadEffectEditor (p, "Reel Flanger", "through zero and tuned", teal, sweepPages(), reel::padParams, id::padX, id::padY),
      processor (p)
{
}

void Editor::drawPad (juce::Graphics& g, juce::Rectangle<float> area)
{
    // The comb over 20 Hz-20 kHz for the delay the wet has now against the dry.
    const auto delay = processor.sweepNow.load() * 0.001f;
    const auto m = get (id::mix);

    std::vector<float> steps;

    if (get (gkp::mod::id::stepsOn) >= 0.5f)
        for (int i = 0; i < juce::roundToInt (get (gkp::mod::id::stepCount)); ++i)
            steps.push_back (get (gkp::mod::id::step (i)));

    gkp::drawSweepPicture (g, area, theme, accent, [&] (float t)
    {
        const auto f = 20.0f * std::pow (1000.0f, t);
        const auto phase = -juce::MathConstants<float>::twoPi * f * delay;
        const auto re = (1 - std::abs (m)) + m * std::cos (phase), im = m * std::sin (phase);
        return std::sqrt (re * re + im * im);
    }, processor.lfoPhase.load(), juce::String (processor.sweepNow.load(), 2) + " ms", steps);
}

} // namespace reel
