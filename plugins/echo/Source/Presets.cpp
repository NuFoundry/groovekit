#include "PluginProcessor.h"

namespace echo
{

namespace
{
    /** A note length's index, by its name. */
    float note (const char* name)   { return static_cast<float> (gkp::dsp::findNote (name)); }
}

// Routing: 0 stereo, 1 ping-pong, 2 dual, 3 mid/side. Character: 0 digital, 1 tape, 2 analogue,
// 3 lo-fi. LFO targets: 1 time, 2 feedback, 3 low cut, 4 high cut (see lfoTargetNames).
const std::vector<gkp::Preset>& getPresets()
{
    static const std::vector<gkp::Preset> presets {
        { "Init", {} },

        { "Timed: Eighth", { { "note", note ("1/8") }, { "feedbackLevel", 0.4f }, { "highCut", 7000 }, { "mix", 0.3f } } },
        { "Timed: Dotted Eighth", { { "note", note ("1/8.") }, { "feedbackLevel", 0.45f }, { "highCut", 6000 }, { "mix", 0.3f } } },
        { "Timed: Quarter", { { "note", note ("1/4") }, { "feedbackLevel", 0.5f }, { "highCut", 5000 }, { "mix", 0.28f } } },
        { "Timed: Triplet", { { "note", note ("1/8T") }, { "feedbackLevel", 0.4f }, { "highCut", 6500 }, { "mix", 0.28f } } },
        { "Timed: Sixteenth Ratchet", { { "note", note ("1/16") }, { "feedbackLevel", 0.6f }, { "highCut", 9000 }, { "lowCut", 300 }, { "mix", 0.35f } } },
        { "Timed: Half Bar", { { "note", note ("1/2") }, { "feedbackLevel", 0.55f }, { "highCut", 4500 }, { "mix", 0.3f } } },

        { "Ping-pong: Wide Ping-pong", { { "routing", 1 }, { "note", note ("1/8") }, { "feedbackLevel", 0.5f }, { "highCut", 7000 }, { "width", 1 }, { "mix", 0.3f } } },
        { "Ping-pong: Dotted Ping-pong", { { "routing", 1 }, { "note", note ("1/8.") }, { "feedbackLevel", 0.55f }, { "highCut", 5500 }, { "mix", 0.3f } } },
        { "Ping-pong: Sixteenth Bounce", { { "routing", 1 }, { "note", note ("1/16") }, { "feedbackLevel", 0.5f }, { "highCut", 10000 }, { "lowCut", 250 }, { "mix", 0.3f } } },
        { "Ping-pong: Slow Bounce", { { "routing", 1 }, { "note", note ("1/4.") }, { "feedbackLevel", 0.6f }, { "highCut", 4000 }, { "saturation", 0.3f }, { "mix", 0.35f } } },

        { "Tape: Tape Echo", { { "character", 1 }, { "age", 0.4f }, { "note", note ("1/8.") }, { "feedbackLevel", 0.5f }, { "highCut", 3500 }, { "lowCut", 150 }, { "saturation", 0.5f }, { "wow", 0.35f }, { "wowRate", 0.6f }, { "mix", 0.3f } } },
        { "Tape: Dark Tape", { { "note", note ("1/8") }, { "feedbackLevel", 0.55f }, { "highCut", 2200 }, { "lowCut", 200 }, { "saturation", 0.7f }, { "wow", 0.3f }, { "mix", 0.3f } } },
        { "Tape: Space Echo", { { "routing", 2 }, { "note", note ("1/8") }, { "ratio", 1.5f }, { "feedbackLevel", 0.6f }, { "highCut", 4000 }, { "saturation", 0.5f }, { "wow", 0.4f }, { "wowRate", 0.35f }, { "mix", 0.35f } } },
        { "Tape: Wobbly Tape", { { "sync", 0 }, { "freeMs", 420 }, { "feedbackLevel", 0.5f }, { "highCut", 3000 }, { "saturation", 0.6f }, { "wow", 0.9f }, { "wowRate", 1.2f }, { "mix", 0.3f } } },
        { "Tape: Worn Cassette", { { "character", 1 }, { "age", 0.8f }, { "flutter", 0.4f }, { "sync", 0 }, { "freeMs", 310 }, { "feedbackLevel", 0.45f }, { "highCut", 2500 }, { "lowCut", 300 }, { "saturation", 0.8f }, { "wow", 0.6f }, { "wowRate", 2 }, { "mix", 0.3f } } },

        { "Dub: Dub Delay", { { "note", note ("1/8.") }, { "feedbackLevel", 0.7f }, { "highCut", 3000 }, { "lowCut", 200 }, { "saturation", 0.4f }, { "diffusion", 0.3f }, { "mix", 0.4f } } },
        { "Dub: Siren Tail", { { "routing", 1 }, { "note", note ("1/4") }, { "feedbackLevel", 0.8f }, { "highCut", 2500 }, { "lowCut", 400 }, { "saturation", 0.6f }, { "wow", 0.4f }, { "mix", 0.45f } } },
        { "Dub: Infinite Dub", { { "note", note ("1/8") }, { "feedbackLevel", 0.95f }, { "highCut", 2000 }, { "lowCut", 300 }, { "saturation", 0.7f }, { "diffusion", 0.5f }, { "mix", 0.5f } } },
        { "Dub: Frozen Loop", { { "note", note ("1/4") }, { "freeze", 1 }, { "highCut", 4000 }, { "saturation", 0.3f }, { "mix", 0.6f } } },

        { "Techno: Stab Echo", { { "note", note ("1/8.") }, { "feedbackLevel", 0.35f }, { "highCut", 5000 }, { "lowCut", 400 }, { "duck", 0.5f }, { "mix", 0.3f } } },
        { "Techno: Hat Echo", { { "note", note ("1/16") }, { "feedbackLevel", 0.4f }, { "highCut", 12000 }, { "lowCut", 2000 }, { "width", 1 }, { "mix", 0.25f } } },
        { "Techno: Clap Echo", { { "routing", 1 }, { "note", note ("1/16.") }, { "feedbackLevel", 0.3f }, { "highCut", 6000 }, { "lowCut", 500 }, { "mix", 0.3f } } },
        { "Techno: Rumble Echo", { { "note", note ("1/8") }, { "feedbackLevel", 0.65f }, { "highCut", 180 }, { "lowCut", 30 }, { "saturation", 0.5f }, { "width", 0.2f }, { "mix", 0.6f } } },
        { "Techno: Ducked Echo", { { "note", note ("1/8.") }, { "feedbackLevel", 0.55f }, { "highCut", 4500 }, { "lowCut", 250 }, { "duck", 0.9f }, { "mix", 0.4f } } },
        { "Techno: Industrial Smear", { { "routing", 2 }, { "note", note ("1/8T") }, { "ratio", 0.75f }, { "feedbackLevel", 0.7f }, { "highCut", 3500 }, { "saturation", 0.9f }, { "diffusion", 0.8f }, { "mix", 0.4f } } },

        { "Ambient: Cloud Delay", { { "note", note ("1/4.") }, { "feedbackLevel", 0.75f }, { "highCut", 5000 }, { "lowCut", 200 }, { "diffusion", 1 }, { "wow", 0.3f }, { "wowRate", 0.2f }, { "mix", 0.45f } } },
        { "Ambient: Smeared", { { "routing", 1 }, { "note", note ("1/8.") }, { "feedbackLevel", 0.8f }, { "highCut", 3500 }, { "diffusion", 1 }, { "saturation", 0.3f }, { "mix", 0.5f } } },
        { "Ambient: Pad Echo", { { "note", note ("1/2") }, { "feedbackLevel", 0.6f }, { "highCut", 4000 }, { "lowCut", 150 }, { "diffusion", 0.6f }, { "wow", 0.2f }, { "mix", 0.35f } } },
        { "Ambient: Long Wash", { { "note", note ("1/1") }, { "feedbackLevel", 0.85f }, { "highCut", 3000 }, { "lowCut", 250 }, { "diffusion", 1 }, { "wow", 0.3f }, { "mix", 0.5f } } },

        { "Rhythmic: Dual 3 to 2", { { "routing", 2 }, { "note", note ("1/8") }, { "ratio", 1.5f }, { "feedbackLevel", 0.5f }, { "highCut", 6000 }, { "mix", 0.3f } } },
        { "Rhythmic: Dual 4 to 3", { { "routing", 2 }, { "note", note ("1/8") }, { "ratio", 0.75f }, { "feedbackLevel", 0.5f }, { "highCut", 6000 }, { "mix", 0.3f } } },
        { "Rhythmic: Short Slapback", { { "sync", 0 }, { "freeMs", 95 }, { "feedbackLevel", 0.1f }, { "highCut", 8000 }, { "mix", 0.3f } } },
        { "Rhythmic: Doubler", { { "sync", 0 }, { "freeMs", 28 }, { "feedbackLevel", 0 }, { "highCut", 12000 }, { "wow", 0.2f }, { "wowRate", 0.8f }, { "mix", 0.4f } } },
        { "Rhythmic: Haas Wide", { { "routing", 2 }, { "sync", 0 }, { "freeMs", 1 }, { "ratio", 2 }, { "feedbackLevel", 0 }, { "highCut", 16000 }, { "mix", 0.5f } } },

        { "Tape: Old Tape Machine", { { "character", 1 }, { "age", 0.6f }, { "flutter", 0.3f }, { "note", note ("1/4") }, { "feedbackLevel", 0.55f }, { "highCut", 4500 }, { "saturation", 0.45f }, { "wow", 0.25f }, { "mix", 0.3f } } },

        { "Analogue: Bucket Brigade", { { "character", 2 }, { "age", 0.4f }, { "note", note ("1/8.") }, { "feedbackLevel", 0.5f }, { "highCut", 7000 }, { "saturation", 0.2f }, { "wow", 0.1f }, { "mix", 0.3f } } },
        { "Analogue: Dark Chorus Echo", { { "character", 2 }, { "age", 0.7f }, { "sync", 0 }, { "freeMs", 240 }, { "feedbackLevel", 0.35f }, { "wow", 0.35f }, { "wowRate", 0.9f }, { "mix", 0.35f } } },
        { "Analogue: Self-oscillating", { { "character", 2 }, { "age", 0.5f }, { "note", note ("1/4.") }, { "feedbackLevel", 1.08f }, { "filter", 1 }, { "resonance", 0.4f }, { "highCut", 3000 }, { "lowCut", 250 }, { "saturation", 0.5f }, { "mix", 0.35f } } },

        { "Lo-fi: Crushed Echo", { { "character", 3 }, { "age", 0.6f }, { "note", note ("1/8") }, { "feedbackLevel", 0.5f }, { "highCut", 6000 }, { "saturation", 0.3f }, { "mix", 0.3f } } },
        { "Lo-fi: Toy Delay", { { "character", 3 }, { "age", 0.9f }, { "note", note ("1/16.") }, { "feedbackLevel", 0.45f }, { "lowCut", 400 }, { "flutter", 0.3f }, { "mix", 0.3f } } },

        { "Multi-tap: Four on the Grid", { { "taps", 4 }, { "tapNote", note ("1/16") }, { "feedbackLevel", 0.35f }, { "taper", 0.6f }, { "highCut", 8000 }, { "mix", 0.3f } } },
        { "Multi-tap: Swung Sixteenths", { { "taps", 8 }, { "tapNote", note ("1/16") }, { "groove", 0.33f }, { "feedbackLevel", 0.3f }, { "taper", 0.7f }, { "spread", 0.8f }, { "mix", 0.3f } } },
        { "Multi-tap: Triplet Roll", { { "taps", 6 }, { "tapNote", note ("1/16T") }, { "feedbackLevel", 0.25f }, { "taper", 0.8f }, { "highCut", 9000 }, { "mix", 0.3f } } },
        { "Multi-tap: Dotted Pattern", { { "taps", 3 }, { "tapNote", note ("1/8.") }, { "feedbackLevel", 0.5f }, { "taper", 0.3f }, { "spread", 1 }, { "mix", 0.3f } } },
        { "Multi-tap: Darkening Taps", { { "taps", 8 }, { "tapNote", note ("1/8") }, { "feedbackLevel", 0.2f }, { "taper", 0.4f },
                                         { "tap2Tone", 9000 }, { "tap3Tone", 6000 }, { "tap4Tone", 4500 }, { "tap5Tone", 3200 }, { "tap6Tone", 2400 }, { "tap7Tone", 1800 }, { "tap8Tone", 1300 }, { "mix", 0.3f } } },
        { "Multi-tap: Rushing Taps", { { "taps", 8 }, { "tapNote", note ("1/16") }, { "feel", -0.6f }, { "feedbackLevel", 0.2f }, { "taper", 0.5f }, { "mix", 0.3f } } },
        { "Multi-tap: Dragging Taps", { { "taps", 8 }, { "tapNote", note ("1/16") }, { "feel", 0.6f }, { "feedbackLevel", 0.2f }, { "taper", 0.5f }, { "mix", 0.3f } } },

        { "Special: Reverse Echo", { { "reverse", 1 }, { "note", note ("1/4") }, { "feedbackLevel", 0.4f }, { "highCut", 7000 }, { "mix", 0.35f } } },
        { "Special: Octave Up Repeats", { { "pitch", 12 }, { "note", note ("1/8.") }, { "feedbackLevel", 0.55f }, { "highCut", 9000 }, { "diffusion", 0.3f }, { "mix", 0.3f } } },
        { "Special: Falling Fifths", { { "pitch", -7 }, { "note", note ("1/4") }, { "feedbackLevel", 0.6f }, { "mix", 0.3f } } },
        { "Special: Mid/side Space", { { "routing", 3 }, { "note", note ("1/8") }, { "ratio", 1.5f }, { "feedbackLevel", 0.45f }, { "width", 1 }, { "mix", 0.3f } } },
        { "Special: Gated Throw", { { "gate", -24 }, { "note", note ("1/8.") }, { "feedbackLevel", 0.6f }, { "highCut", 5000 }, { "mix", 0.35f } } },
        { "Special: Sweeping Filter Echo", { { "filter", 1 }, { "resonance", 0.6f }, { "note", note ("1/8.") }, { "feedbackLevel", 0.6f },
                                             { "lfo1Target", 4 }, { "lfo1Sync", 1 }, { "lfo1Note", note ("2 bars") }, { "lfo1Depth", 0.4f }, { "mix", 0.35f } } },
        { "Special: Ducked Synced Release", { { "note", note ("1/8.") }, { "feedbackLevel", 0.55f }, { "duck", 0.9f }, { "duckSync", 1 }, { "duckNote", note ("1/8") }, { "mix", 0.4f } } },
        { "Special: Long Ambient Free", { { "sync", 0 }, { "freeMs", 3500 }, { "feedbackLevel", 0.7f }, { "diffusion", 1 }, { "diffusionSize", 0.9f }, { "highCut", 4000 }, { "mix", 0.4f } } },
    };

    return presets;
}

} // namespace echo
