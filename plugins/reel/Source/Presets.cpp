#include "PluginProcessor.h"

namespace reel
{

namespace
{
    float note (const char* name)   { return static_cast<float> (gkp::dsp::findNote (name)); }

    /** The delayNote choice for a MIDI note. */
    float tuned (int midiNote)      { return static_cast<float> (midiNote - 11); }
}

// Mode: 0 classic, 1 through zero, 2 barberpole. Character: 0 clean, 1 tape, 2 BBD. LFO shapes as
// gkp::mod::shapeNames (1 triangle, 2 saw up, 6 saw down, 8 exponential down). Retrigger: 2
// envelope trigger. Stereo mode: 1 offset, 2 inverse.
const std::vector<gkp::Preset>& getPresets()
{
    static const std::vector<gkp::Preset> presets {
        { "Init", {} },

        { "Classic: Jet Plane", { { "delayMs", 0.5f }, { "depth", 4 }, { "feedback", 0.75f }, { "division", note ("2 bars") } } },
        { "Classic: Subtle Shimmer", { { "delayMs", 1 }, { "depth", 2 }, { "feedback", 0.2f }, { "division", note ("1/1") }, { "mix", 0.3f } } },
        { "Classic: Metallic Resonance", { { "delayMs", 0.3f }, { "depth", 2 }, { "feedback", 0.9f }, { "division", note ("1/1") } } },
        { "Classic: Negative Hollow", { { "delayMs", 0.6f }, { "depth", 3 }, { "feedback", -0.7f }, { "division", note ("2 bars") } } },

        { "Tape: Through-Zero Tape", { { "mode", 1 }, { "character", 1 }, { "age", 0.2f }, { "delayMs", 0.5f }, { "depth", 3 }, { "feedback", 0 }, { "division", note ("4 bars") } } },
        { "Tape: Tape Suck Build", { { "mode", 1 }, { "character", 1 }, { "delayMs", 0.5f }, { "depth", 3 }, { "pastZero", 0.6f }, { "feedback", 0 }, { "mix", -0.5f },
                                     { "lfoShape", 2 }, { "division", note ("4 bars") } } },
        { "Tape: Hand Flange", { { "mode", 1 }, { "character", 1 }, { "bounce", 0.3f }, { "lfoDepth", 0 }, { "delayMs", 2 }, { "glide", 400 }, { "feedback", 0.3f } } },

        { "Endless: Endless Rise", { { "mode", 2 }, { "delayMs", 0.5f }, { "depth", 4 }, { "feedback", 0.5f }, { "division", note ("2 bars") } } },
        { "Endless: Endless Fall", { { "mode", 2 }, { "direction", 1 }, { "delayMs", 0.5f }, { "depth", 4 }, { "feedback", 0.5f }, { "division", note ("2 bars") } } },

        { "Synced: Sixteenth Zap", { { "delayMs", 0.4f }, { "depth", 3 }, { "feedback", 0.6f }, { "lfoShape", 6 }, { "division", note ("1/16") } } },
        { "Synced: Drum Bus Bar Sweep", { { "delayMs", 1 }, { "depth", 3 }, { "feedback", 0.4f }, { "lowCut", 150 }, { "division", note ("1/1") }, { "mix", 0.4f } } },
        { "Synced: Eight-Bar Riser", { { "delayMs", 0.3f }, { "depth", 5 }, { "feedback", 0.7f }, { "lfoShape", 6 }, { "division", note ("8 bars") }, { "lowCut", 120 } } },

        { "Envelope: Snare Whoosh", { { "delayMs", 0.5f }, { "depth", 0 }, { "lfoDepth", 0 }, { "envAmount", 3 }, { "envAttack", 2 }, { "envRelease", 250 }, { "feedback", 0.6f } } },
        { "Envelope: Hit-Triggered Jet", { { "delayMs", 0.4f }, { "depth", 4 }, { "lfoShape", 8 }, { "retrigger", 2 }, { "envThreshold", -18 }, { "division", note ("1/1") }, { "feedback", 0.7f } } },

        { "Steps: Step Comb", { { "delayMs", 0.5f }, { "lfoDepth", 0 }, { "stepsOn", 1 }, { "stepCount", 8 }, { "stepDivision", note ("1/8") }, { "stepAmount", 3 }, { "feedback", 0.7f },
                                { "step1", -1 }, { "step2", 0.5f }, { "step3", -0.3f }, { "step4", 1 }, { "step5", -0.7f }, { "step6", 0.2f }, { "step7", 0.8f }, { "step8", -0.4f } } },

        { "Sound design: Frozen Comb", { { "delayNote", tuned (48) }, { "lfoDepth", 0 }, { "feedback", 0.95f }, { "freeze", 1 } } },
        { "Sound design: Robot Voice", { { "delayNote", tuned (60) }, { "lfoDepth", 0 }, { "feedback", 0.85f }, { "mix", 0.6f }, { "lowCut", 150 } } },
        { "Sound design: Wide Stereo Sweep", { { "delayMs", 0.8f }, { "depth", 3 }, { "feedback", 0.5f }, { "stereoPhase", 180 }, { "division", note ("1/1") } } },
        { "Sound design: BBD Dark", { { "character", 2 }, { "age", 0.6f }, { "delayMs", 1 }, { "depth", 3 }, { "feedback", 0.5f }, { "division", note ("1/1") } } },
    };
    return presets;
}

} // namespace reel
