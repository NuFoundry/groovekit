#pragma once

#include "PluginProcessor.h"
#include "EffectEditor.h"

namespace swirl
{

/** The pad with the notches drawn behind it, moving with the sweep, and the LFO against the bar. */
class Editor : public gkp::PadEffectEditor
{
public:
    explicit Editor (Processor&);

protected:
    void drawPad (juce::Graphics&, juce::Rectangle<float>) override;

private:
    Processor& processor;
};

} // namespace swirl
