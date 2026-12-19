#include "PluginProcessor.h"

namespace swirl
{

namespace
{
    /** A note length's index, by its name. */
    float note (const char* name)   { return static_cast<float> (gkp::dsp::findNote (name)); }
}

// Mode: 0 classic, 1 notch, 2 dual, 3 barberpole. Character: 0 clean, 1 vintage, 2 lamp. LFO
// shapes as gkp::mod::shapeNames (1 triangle, 2 saw up, 4 sample and hold, 8 exponential down,
// 9 lamp). Retrigger: 0 song, 1 free, 2 envelope trigger. Stereo mode: 0 linked, 1 offset,
// 2 inverse, 3 mid/side.
const std::vector<gkp::Preset>& getPresets()
{
    static const std::vector<gkp::Preset> presets {
        { "Init", {} },

        { "Classic: Four-Stage Swirl", { { "stages", 4 }, { "frequency", 500 }, { "depth", 4 }, { "feedback", 0.25f }, { "sync", 0 }, { "rate", 0.5f }, { "character", 1 }, { "age", 0.3f } } },
        { "Classic: Four-Stage Resonant", { { "stages", 4 }, { "frequency", 600 }, { "depth", 4 }, { "feedback", 0.75f }, { "sync", 0 }, { "rate", 0.3f } } },
        { "Classic: Twelve-Stage Deep", { { "stages", 12 }, { "frequency", 700 }, { "depth", 5 }, { "feedback", 0.5f }, { "division", note ("1/1") } } },
        { "Classic: Dual Six-Stage Series", { { "mode", 2 }, { "stages", 6 }, { "depth", 3 }, { "depthB", 4 }, { "feedback", 0.4f }, { "division", note ("2 bars") } } },
        { "Classic: Lamp Throb", { { "stages", 4 }, { "character", 2 }, { "age", 0.4f }, { "lfoShape", 9 }, { "sync", 0 }, { "rate", 2 }, { "depth", 3 }, { "feedback", 0.3f } } },

        { "Synced: Hat Ripple 1/16", { { "stages", 4 }, { "frequency", 5000 }, { "depth", 2 }, { "feedback", 0.4f }, { "lowCut", 1000 }, { "division", note ("1/16") } } },
        { "Synced: Quarter Pulse", { { "stages", 6 }, { "frequency", 900 }, { "depth", 3 }, { "feedback", 0.6f }, { "division", note ("1/4") } } },
        { "Synced: Bar Sweep", { { "stages", 6 }, { "frequency", 800 }, { "depth", 4 }, { "feedback", 0.5f }, { "division", note ("1/1") }, { "lowCut", 120 } } },
        { "Synced: Four-Bar Build", { { "stages", 8 }, { "frequency", 1200 }, { "depth", 6 }, { "feedback", 0.6f }, { "lfoShape", 2 }, { "division", note ("4 bars") }, { "lowCut", 150 } } },

        { "Endless: Rising Spiral", { { "mode", 3 }, { "notches", 6 }, { "frequency", 1000 }, { "depth", 6 }, { "width", 0.4f }, { "feedback", 0.3f }, { "division", note ("2 bars") } } },
        { "Endless: Falling Spiral", { { "mode", 3 }, { "direction", 1 }, { "notches", 6 }, { "frequency", 1000 }, { "depth", 6 }, { "width", 0.4f }, { "feedback", 0.3f }, { "division", note ("2 bars") } } },

        { "Envelope: Funk Envelope", { { "stages", 4 }, { "frequency", 300 }, { "depth", 0 }, { "lfoDepth", 0 }, { "envAmount", 4 }, { "envAttack", 3 }, { "envRelease", 120 }, { "feedback", 0.6f } } },
        { "Envelope: Hit-Triggered Sweep", { { "stages", 6 }, { "frequency", 400 }, { "depth", 5 }, { "lfoShape", 8 }, { "retrigger", 2 }, { "envThreshold", -18 }, { "division", note ("1/2") }, { "feedback", 0.5f } } },

        { "Steps: Sixteenth Steps", { { "stages", 6 }, { "frequency", 500 }, { "lfoDepth", 0 }, { "stepsOn", 1 }, { "stepCount", 16 }, { "stepDivision", note ("1/16") }, { "stepAmount", 3 },
                                       { "stepGlide", 0.1f }, { "feedback", 0.55f },
                                       { "step1", 1 }, { "step2", -0.5f }, { "step3", 0.2f }, { "step4", -1 }, { "step5", 0.7f }, { "step6", -0.2f }, { "step7", 0.5f }, { "step8", -0.8f },
                                       { "step9", 0.9f }, { "step10", -0.6f }, { "step11", 0 }, { "step12", -1 }, { "step13", 0.6f }, { "step14", 0.3f }, { "step15", -0.4f }, { "step16", 0.1f } } },
        { "Steps: Random Hold", { { "stages", 6 }, { "frequency", 900 }, { "depth", 4 }, { "lfoShape", 4 }, { "smooth", 0.2f }, { "division", note ("1/8") }, { "feedback", 0.5f } } },

        { "Sound design: Frozen Notches", { { "mode", 1 }, { "notches", 6 }, { "width", 0.2f }, { "frequency", 900 }, { "feedback", 0.7f }, { "freeze", 1 } } },
        { "Sound design: Notch Comb", { { "mode", 1 }, { "notches", 12 }, { "width", 0.15f }, { "spread", 0.3f }, { "frequency", 1500 }, { "depth", 2 }, { "division", note ("4 bars") } } },
        { "Sound design: Vocal Swirl", { { "stages", 6 }, { "frequency", 1000 }, { "depth", 2 }, { "feedback", 0.35f }, { "lowCut", 200 }, { "highCut", 8000 }, { "division", note ("1/2") }, { "mix", 0.35f } } },
        { "Sound design: Pad Wash", { { "stages", 8 }, { "frequency", 700 }, { "depth", 5 }, { "feedback", 0.45f }, { "division", note ("4 bars") }, { "stereoPhase", 90 }, { "lowCut", 150 } } },
        { "Sound design: Stereo Orbit", { { "stages", 6 }, { "frequency", 800 }, { "depth", 4 }, { "feedback", 0.4f }, { "stereoMode", 2 }, { "division", note ("2 bars") } } },
    };
    return presets;
}

} // namespace swirl
