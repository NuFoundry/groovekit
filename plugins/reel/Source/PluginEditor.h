#pragma once

#include "PluginProcessor.h"
#include "EffectEditor.h"

namespace reel
{

/** The pad with the comb drawn behind it, moving with the sweep, and the LFO against the bar. */
class Editor : public gkp::PadEffectEditor
{
public:
    explicit Editor (Processor&);

protected:
    void drawPad (juce::Graphics&, juce::Rectangle<float>) override;

private:
    Processor& processor;
};

} // namespace reel
