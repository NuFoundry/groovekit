#include "Parameters.h"

namespace reel
{

juce::StringArray noteChoices()
{
    static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    juce::StringArray list { "Off" };

    for (int n = 12; n <= 108; ++n)
        list.add (juce::String (names[n % 12]) + juce::String (n / 12 - 1));

    return list;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace gkp::mod;
    namespace t = gkp::mod::text;
    Layout layout;

    addChoice (layout, id::mode, "Mode", modeNames, classic);
    addChoice (layout, id::direction, "Direction", directionNames, 0);
    addChoice (layout, id::character, "Character", characterNames, clean);

    addFloat (layout, id::delayMs, "Delay", skewed (0.05f, 20, 2), 1, t::millis);
    addChoice (layout, id::delayNote, "Delay note", noteChoices(), 0);
    addFloat (layout, id::depth, "Depth", { 0, 6 }, 3, t::unsignedOctaves);
    addFloat (layout, id::pastZero, "Past zero", { 0, 1 }, 0.3f, t::percent);
    addFloat (layout, id::glide, "Glide", skewed (0, 2000, 200), 50, t::millis);

    addFloat (layout, id::feedback, "Feedback", { -0.99f, 0.99f }, 0.5f, t::signedPercent);
    addFloat (layout, id::feedbackLowCut, "Feedback low cut", skewed (20, 2000, 200), 20, t::hertz);
    addFloat (layout, id::feedbackHighCut, "Feedback high cut", skewed (1000, 20000, 6000), 20000, t::hertz);
    addFloat (layout, id::drive, "Drive", { 0, 1 }, 0, t::percent);

    addFloat (layout, id::bounce, "Bounce", { 0, 1 }, 0, t::percent);
    addFloat (layout, id::age, "Age", { 0, 1 }, 0, t::percent);

    addFloat (layout, id::lowCut, "Low cut", skewed (20, 1000, 150), 20, t::hertz);
    addFloat (layout, id::highCut, "High cut", skewed (1000, 20000, 6000), 20000, t::hertz);
    addFloat (layout, id::mix, "Mix", { -1, 1 }, 0.5f, t::signedPercent);
    addFloat (layout, id::output, "Output", { -24, 12 }, 0, t::decibels);
    addChoice (layout, id::quality, "Quality", qualityNames, 1);

    addParameters (layout, { 1, "2 bars", 0.25f });

    juce::StringArray padNames;
    for (auto& p : padParams) padNames.add (p);
    addChoice (layout, id::padX, "Pad X", padNames, 0);
    addChoice (layout, id::padY, "Pad Y", padNames, 1);

    return layout;
}

} // namespace reel
