#include "Parameters.h"

namespace swirl
{

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace gkp::mod;
    namespace t = gkp::mod::text;
    Layout layout;

    addChoice (layout, id::mode, "Mode", modeNames, classic);
    addFloat (layout, id::stages, "Stages", juce::NormalisableRange<float> (2, maxStages, 2), 6, t::count);
    addFloat (layout, id::notches, "Notches", juce::NormalisableRange<float> (1, maxNotches, 1), 4, t::count);
    addFloat (layout, id::width, "Width", { 0, 1 }, 0.5f, t::percent);
    addFloat (layout, id::spread, "Spread", { -1, 1 }, 0, t::signedPercent);
    addChoice (layout, id::routing, "Routing", routingNames, 0);
    addFloat (layout, id::depthB, "Second depth", { 0, 8 }, 2, t::unsignedOctaves);
    addChoice (layout, id::direction, "Direction", directionNames, 0);

    addFloat (layout, id::frequency, "Frequency", skewed (20, 18000, 800), 800, t::hertz);
    addFloat (layout, id::depth, "Depth", { 0, 8 }, 3, t::unsignedOctaves);

    addFloat (layout, id::feedback, "Feedback", { -0.99f, 0.99f }, 0.4f, t::signedPercent);
    addFloat (layout, id::feedbackTone, "Feedback tone", { -1, 1 }, 0, t::signedPercent);
    addFloat (layout, id::drive, "Drive", { 0, 1 }, 0, t::percent);

    addChoice (layout, id::character, "Character", characterNames, clean);
    addFloat (layout, id::age, "Age", { 0, 1 }, 0, t::percent);

    addFloat (layout, id::lowCut, "Low cut", skewed (20, 1000, 150), 20, t::hertz);
    addFloat (layout, id::highCut, "High cut", skewed (1000, 20000, 6000), 20000, t::hertz);
    addFloat (layout, id::mix, "Mix", { -1, 1 }, 0.5f, t::signedPercent);
    addFloat (layout, id::output, "Output", { -24, 12 }, 0, t::decibels);
    addChoice (layout, id::quality, "Quality", qualityNames, 0);

    addParameters (layout, { 1, "1/1", 0.5f });

    juce::StringArray padNames;
    for (auto& p : padParams) padNames.add (p);
    addChoice (layout, id::padX, "Pad X", padNames, 0);
    addChoice (layout, id::padY, "Pad Y", padNames, 1);

    return layout;
}

} // namespace swirl
