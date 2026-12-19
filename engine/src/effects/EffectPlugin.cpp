#include "EffectPlugin.h"

namespace gk::effects
{

EffectPlugin::EffectPlugin (tracktion::PluginCreationInfo creation, model::BuiltinEffectKind kind)
    : Plugin (creation), info (getEffectInfo (kind)),
      tempoPosition (std::make_unique<tracktion::tempo::Sequence::Position> (tracktion::createPosition (edit.tempoSequence)))
{
    for (auto& p : info.params)
    {
        auto& v = *values.emplace_back (std::make_unique<juce::CachedValue<float>>());
        v.referTo (state, p.id, getUndoManager(), static_cast<float> (p.defaultValue));

        auto param = addParam (p.id, p.id, { static_cast<float> (p.min), static_cast<float> (p.max) },
                               [unit = juce::String (p.unit)] (float x) { return juce::String (x, 2) + " " + unit; },
                               [] (const juce::String& s) { return s.getFloatValue(); });
        param->attachToCurrentValue (v);
        parameters.push_back (param);
    }
}

EffectPlugin::BlockTiming EffectPlugin::blockTiming (const tracktion::PluginRenderContext& fc)
{
    const auto start = fc.editTime.getStart();
    tempoPosition->set (start);

    BlockTiming t;
    t.song.beats = tempoPosition->getBeats().inBeats();
    t.song.bpm = tempoPosition->getTempo();
    t.song.beatsPerBar = std::max (1, tempoPosition->getTimeSignature().numerator);
    t.song.playing = fc.isPlaying;
    t.seconds = start.inSeconds();

    // Half a sample of slack: block times are rounded.
    const auto slack = sampleRate > 0 ? 0.5 / sampleRate : 1.0e-5;
    t.jumped = fc.isPlaying && (! wasPlaying || std::abs (t.seconds - expectedStart) > slack);
    wasPlaying = fc.isPlaying;
    expectedStart = fc.editTime.getEnd().inSeconds();
    return t;
}

EffectPlugin::~EffectPlugin()
{
    notifyListenersOfDeletion();

    for (auto& p : parameters)
        p->detachFromCurrentValue();
}

void EffectPlugin::getChannelNames (juce::StringArray* ins, juce::StringArray* outs)
{
    if (outs != nullptr)
        outs->addArray ({ "Left", "Right" });

    if (ins != nullptr)
    {
        ins->addArray ({ "Left", "Right" });

        if (getSidechainSourceID().isValid())
            ins->addArray ({ "Sidechain left", "Sidechain right" });
    }
}

} // namespace gk::effects
