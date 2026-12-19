#pragma once

#include "Look.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gkp
{

/** The complex phaser's and flanger's picture: a response curve (gain 0-1.5 at each point from
    left to right, from responseAt) filling the pad, and along its foot the sweep's cycle with the
    LFO's place in it, marked in quarters as a bar is. */
inline void drawSweepPicture (juce::Graphics& g, juce::Rectangle<float> area, const Theme& theme, juce::Colour accent,
                              const std::function<float (float)>& responseAt, float lfoPhase, const juce::String& caption)
{
    const auto strip = area.removeFromBottom (14).reduced (6, 4);
    juce::Path curve;
    const auto steps = 160;

    for (int i = 0; i <= steps; ++i)
    {
        const auto t = static_cast<float> (i) / steps;
        const auto gain = juce::jlimit (0.0f, 1.5f, responseAt (t));
        const auto x = area.getX() + area.getWidth() * t;
        const auto y = area.getBottom() - (area.getHeight() - 8) * gain / 1.5f;

        if (i == 0) curve.startNewSubPath (x, y);
        else        curve.lineTo (x, y);
    }

    auto fill = curve;
    fill.lineTo (area.getRight(), area.getBottom());
    fill.lineTo (area.getX(), area.getBottom());
    fill.closeSubPath();
    g.setColour (accent.withAlpha (0.15f));
    g.fillPath (fill);
    g.setColour (accent.withAlpha (0.85f));
    g.strokePath (curve, juce::PathStrokeType (1.5f));

    g.setColour (theme.line.withAlpha (0.6f));
    g.fillRoundedRectangle (strip.withHeight (2).withY (strip.getCentreY() - 1), 1);

    for (int q = 0; q <= 4; ++q)
        g.fillRect (strip.getX() + strip.getWidth() * q / 4.0f - 0.5f, strip.getY(), 1.0f, strip.getHeight());

    g.setColour (accent);
    g.fillEllipse (strip.getX() + strip.getWidth() * juce::jlimit (0.0f, 1.0f, lfoPhase) - 3, strip.getCentreY() - 3, 6, 6);

    g.setColour (theme.faint);
    g.setFont (font (9));
    g.drawText (caption, area.reduced (6, 4).toNearestInt(), juce::Justification::topRight);
}

} // namespace gkp
