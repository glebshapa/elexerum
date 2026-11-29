#include "Model.hpp"
#include <cmath>
#include <functional>

namespace elexerum {
namespace {

void setTable(Osc& o, int idx) {
    o.kind = OscKind::Table;
    o.builtinTableIndex = idx;
    o.table = builtinTable(idx);
    o.label = builtinTableInfo(idx).name;
}

void setSub(Osc& o, int shape, float pitch, float level, bool direct = false) {
    constexpr std::array<const char*, 6> names{"Sine","Rounded","Triangle","Square","Saw","Pulse"};
    o.enabled = true;
    o.table = basicTable(shape);
    o.label = names[std::clamp(shape, 0, 5)];
    o.pitch = pitch;
    o.level = level;
    o.randomPhase = 0.f;
    o.direct = direct ? 1.f : 0.f;
    o.filter1 = direct ? 0.f : 1.f;
}

void setLfoShape(LFO& l, int shape) {
    for (size_t i = 0; i < l.curve.size(); ++i) {
        const float x = static_cast<float>(i) / static_cast<float>(l.curve.size() - 1);
        switch (shape) {
            case 0: l.curve[i] = 1.f - std::abs(2.f * x - 1.f); break;              // Triangle
            case 1: l.curve[i] = 0.5f - 0.5f * std::cos(2.f * pi * x); break;       // Sine
            case 2: l.curve[i] = std::pow(1.f - x, 1.8f); break;                    // Ramp Down / Pluck
            case 3: l.curve[i] = std::pow(x, 1.6f); break;                          // Ramp Up / Swell
            case 4: l.curve[i] = x < 0.5f ? 1.f : 0.f; break;                       // Square
            case 5: l.curve[i] = std::sin(pi * x) * std::sin(pi * x); break;        // Wobble bell
            case 6: {                                                               // 8-step rhythmic
                constexpr float steps[8]{1.f, 0.25f, 0.8f, 0.1f, 0.95f, 0.4f, 0.7f, 0.2f};
                l.curve[i] = steps[std::min<size_t>(7, static_cast<size_t>(x * 8.f))];
                break;
            }
            default: l.curve[i] = 0.5f + 0.5f * std::sin(2.f * pi * x); break;
        }
    }
}

Effect makeDist(int variant, float drive, float wet) {
    Effect e; e.kind = FxKind::Distortion; e.variant = variant; e.drive = drive; e.wet = wet; return e;
}
Effect makeHyper(float detune, float rate, float wet) {
    Effect e; e.kind = FxKind::Chorus; e.variant = 1; e.depth = detune; e.rate = rate; e.time = 0.014f; e.wet = wet; return e;
}
Effect makeChorus(float rate, float depth, float wet) {
    Effect e; e.kind = FxKind::Chorus; e.variant = 0; e.rate = rate; e.depth = depth; e.time = 0.018f; e.feedback = 0.25f; e.wet = wet; return e;
}
Effect makePhaser(float rate, float depth, float freq, float wet) {
    Effect e; e.kind = FxKind::Phaser; e.rate = rate; e.depth = depth; e.frequency = freq; e.wet = wet; return e;
}
Effect makeFlanger(float rate, float depth, float fb, float wet) {
    Effect e; e.kind = FxKind::Flanger; e.rate = rate; e.depth = depth; e.time = 0.003f; e.feedback = fb; e.wet = wet; return e;
}
Effect makeOTT(float wet, float gain = 4.f) {
    Effect e; e.kind = FxKind::Compressor; e.variant = 1; e.frequency = -22.f; e.depth = 6.f;
    e.time = 0.09f; e.gain = gain; e.wet = wet; return e;
}
Effect makeComp(float thresh, float ratio, float gain, float wet) {
    Effect e; e.kind = FxKind::Compressor; e.variant = 0; e.frequency = thresh; e.depth = ratio;
    e.time = 0.12f; e.gain = gain; e.wet = wet; return e;
}
Effect makeEQ(float f1, float g1, float f2, float g2, int variant = 0) {
    Effect e; e.kind = FxKind::EQ; e.frequency = f1; e.gain = g1; e.frequency2 = f2; e.gain2 = g2; e.variant = variant; e.wet = 1.f; return e;
}
Effect makeDelay(float tL, float tR, float fb, float wet, bool sync = true, bool pingPong = true, float damp = 0.22f) {
    Effect e; e.kind = FxKind::Delay; e.time = tL; e.timeR = tR; e.feedback = fb; e.wet = wet;
    e.sync = sync; e.variant = pingPong ? 1 : 0; e.damp = damp; return e;
}
Effect makeReverb(float decay, float width, float wet, float damp = 0.35f, float preDelay = 0.012f) {
    Effect e; e.kind = FxKind::Reverb; e.time = decay; e.width = width; e.wet = wet;
    e.damp = damp; e.preDelay = preDelay; return e;
}

struct FactoryEntry {
    FactoryPresetMeta meta;
    std::function<void(Patch&)> build;
};

const std::vector<FactoryEntry>& catalog()
{
    static const std::vector<FactoryEntry> items = {
        // ==================== BASS (8) ====================
        {{"Neuro Reese", "Bass", "Elexerum", "Massive detuned DnB / UKG reese bass with LFO formant movement and OTT"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.085f; p.master = 0.72f;
            setTable(p.osc[0], 9); p.osc[0].enabled = true; p.osc[0].unison = 7; p.osc[0].detune = 0.34f; p.osc[0].blend = 0.78f; p.osc[0].width = 0.85f; p.osc[0].level = 0.82f; p.osc[0].position = 0.25f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::BendBoth, -1, 0.22f};
            setTable(p.osc[1], 4); p.osc[1].enabled = true; p.osc[1].unison = 5; p.osc[1].detune = 0.26f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.45f; p.osc[1].position = 0.4f; p.osc[1].filter1 = 1.f;
            setSub(p.osc[4], 0, -12.f, 0.82f, true);
            p.filters[0] = {true, FilterMode::Low, 2, 0.56f, 0.32f, 0.42f, 1.f, 0.25f};
            p.filters[1] = {true, FilterMode::Notch, 1, 0.48f, 0.55f, 0.f, 0.f, 0.15f};
            p.serialFilters = true;
            p.env[0] = {0.008f, 0.f, 0.8f, 0.92f, 0.14f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].rate = 0.5f; p.lfos[0].synced = true;
            setLfoShape(p.lfos[1], 5); p.lfos[1].rate = 1.f; p.lfos[1].synced = true;
            p.macros = {0.25f, 0.35f, 0.2f, 0.f, 0.2f, 0.3f, 0.f, 0.f};
            p.macroNames = {"GROWL", "DRIVE", "DETUNE", "WOBBLE", "SUB", "HYPER", "NOTCH", "OTT"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.42f, false},
                {6, 0, 1, ModTarget::Position, 0.50f, false},
                {7, 0, 0, ModTarget::Cutoff, 0.14f, true},
                {25, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {27, 0, 0, ModTarget::Detune, 0.45f, false},
                {28, 0, 0, ModTarget::LfoRate, 0.65f, false},
                {29, 0, 4, ModTarget::Level, 0.30f, false},
                {30, 0, 1, ModTarget::FxWet, 0.55f, false},
                {31, 0, 1, ModTarget::FilterMix, 0.85f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(0, 0.45f, 0.72f), makeHyper(0.42f, 0.4f, 0.32f), makeOTT(0.55f, 3.5f), makeEQ(90.f, 3.5f, 4200.f, 2.5f)};
        }},
        {{"UKG Wobble Sub", "Bass", "Elexerum", "Punchy UK Garage wobbler with envelope-driven FM and resonant lowpass"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.045f; p.master = 0.75f;
            setTable(p.osc[0], 0); p.osc[0].enabled = true; p.osc[0].position = 0.42f; p.osc[0].unison = 3; p.osc[0].detune = 0.14f; p.osc[0].level = 0.85f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::FM, 1, 0.32f};
            setTable(p.osc[1], 0); p.osc[1].enabled = false; p.osc[1].position = 0.f; p.osc[1].pitch = 19.f; p.osc[1].level = 0.8f;
            setSub(p.osc[4], 0, -12.f, 0.88f, true);
            p.filters[0] = {true, FilterMode::Low, 2, 0.36f, 0.42f, 0.35f, 1.f, 0.35f};
            p.env[0] = {0.003f, 0.f, 0.45f, 0.82f, 0.09f, 1.f, 2.f, 2.f};
            p.env[1] = {0.002f, 0.f, 0.24f, 0.15f, 0.08f, 0.8f, 2.6f, 2.f};
            setLfoShape(p.lfos[0], 5); p.lfos[0].rate = 2.f; p.lfos[0].synced = true;
            p.macros = {0.4f, 0.3f, 0.2f, 0.15f, 0.f, 0.f, 0.2f, 0.f};
            p.macroNames = {"WOBBLE", "FM GRIT", "CUTOFF", "DRIVE", "RATE", "RESO", "CHORUS", "OTT"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.34f, false},
                {6, 25, 0, ModTarget::Cutoff, 0.36f, false},
                {26, 0, 0, ModTarget::Warp1, 0.45f, false},
                {27, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 0, ModTarget::LfoRate, 0.6f, false},
                {30, 0, 0, ModTarget::Resonance, 0.38f, false},
                {31, 0, 2, ModTarget::FxWet, 0.55f, false},
                {32, 0, 1, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(2, 0.38f, 0.65f), makeOTT(0.45f, 3.f), makeChorus(0.6f, 0.3f, 0.22f)};
        }},
        {{"Acid 303 Squelch", "Bass", "Elexerum", "Classic resonant 4-pole ZDF Ladder acid bassline with snappy filter env"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.06f; p.master = 0.72f;
            setTable(p.osc[0], 6); p.osc[0].enabled = true; p.osc[0].position = 0.35f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.28f, 0.74f, 0.48f, 1.f, 0.45f};
            p.env[0] = {0.002f, 0.f, 0.32f, 0.65f, 0.07f, 1.f, 2.2f, 2.f};
            p.env[1] = {0.001f, 0.f, 0.19f, 0.05f, 0.06f, 0.7f, 3.0f, 2.f};
            p.macros = {0.35f, 0.55f, 0.35f, 0.25f, 0.2f, 0.f, 0.2f, 0.15f};
            p.macroNames = {"CUTOFF", "RESO", "ENV MOD", "ACID", "DECAY", "SQUARE", "DELAY", "SPACE"};
            p.mods = {
                {3, 27, 0, ModTarget::Cutoff, 0.56f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.18f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.42f, false},
                {26, 0, 0, ModTarget::Resonance, 0.22f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 1, ModTarget::Decay, 0.55f, false},
                {30, 0, 0, ModTarget::Position, 0.65f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(2, 0.52f, 0.75f), makeDelay(0.375f, 0.5f, 0.32f, 0.22f, true, true), makeReverb(1.4f, 0.75f, 0.14f)};
        }},
        {{"Riddim Vowel Talk", "Bass", "Elexerum", "Aggressive talking formant bass using Serial F1 Formant -> F2 Comb"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.04f; p.master = 0.72f;
            setTable(p.osc[0], 13); p.osc[0].enabled = true; p.osc[0].position = 0.2f; p.osc[0].unison = 4; p.osc[0].detune = 0.18f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::FM, 1, 0.28f};
            setTable(p.osc[1], 17); p.osc[1].enabled = false; p.osc[1].pitch = 12.f; p.osc[1].level = 0.8f;
            setSub(p.osc[4], 0, -12.f, 0.85f, true);
            p.filters[0] = {true, FilterMode::Formant, 1, 0.22f, 0.58f, 0.42f, 0.92f, 0.f};
            p.filters[1] = {true, FilterMode::Comb, 1, 0.44f, 0.52f, 0.18f, 0.55f, 0.35f};
            p.serialFilters = true;
            p.env[0] = {0.003f, 0.f, 0.5f, 0.92f, 0.08f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 5); p.lfos[0].rate = 2.f; p.lfos[0].synced = true;
            p.macros = {0.4f, 0.35f, 0.2f, 0.55f, 0.35f, 0.25f, 0.4f, 0.15f};
            p.macroNames = {"VOWEL", "FM GRIT", "RATE", "OTT", "COMB", "DRIVE", "SUB", "ROOM"};
            p.mods = {
                {6, 0, 0, ModTarget::Cutoff, 0.65f, false},
                {6, 0, 0, ModTarget::Position, 0.60f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.45f, false},
                {26, 0, 0, ModTarget::Warp1, 0.55f, false},
                {27, 0, 0, ModTarget::LfoRate, 0.65f, false},
                {28, 0, 1, ModTarget::FxWet, 0.55f, false},
                {29, 0, 1, ModTarget::FilterMix, 0.65f, false},
                {30, 0, 0, ModTarget::FxDrive, 0.60f, false},
                {31, 0, 4, ModTarget::Level, 0.35f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(4, 0.36f, 0.58f), makeOTT(0.70f, 4.5f), makeReverb(1.1f, 0.72f, 0.14f)};
        }},
        {{"Cyberpunk Growl", "Bass", "Elexerum", "Aggressive talking formant bass with comb texture and wavefolding"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.05f; p.master = 0.72f;
            setTable(p.osc[0], 4); p.osc[0].enabled = true; p.osc[0].position = 0.15f; p.osc[0].unison = 4; p.osc[0].detune = 0.16f; p.osc[0].level = 0.85f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Fold, -1, 0.28f};
            setTable(p.osc[1], 7); p.osc[1].enabled = true; p.osc[1].position = 0.5f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.35f; p.osc[1].filter2 = 1.f;
            setSub(p.osc[4], 1, -12.f, 0.85f, true);
            p.filters[0] = {true, FilterMode::Band, 1, 0.52f, 0.55f, 0.5f, 0.85f, 0.2f};
            p.filters[1] = {true, FilterMode::Comb, 1, 0.48f, 0.62f, 0.2f, 0.65f, 0.4f};
            p.env[0] = {0.004f, 0.f, 0.5f, 0.9f, 0.10f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 5); p.lfos[0].rate = 1.f; p.lfos[0].synced = true;
            p.macros = {0.5f, 0.4f, 0.3f, 0.25f, 0.3f, 0.25f, 0.3f, 0.15f};
            p.macroNames = {"TALK", "FOLD", "RATE", "OTT", "COMB", "METAL", "SUB", "ROOM"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.75f, false},
                {6, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {6, 0, 0, ModTarget::Warp1, 0.35f, false},
                {25, 0, 0, ModTarget::Position, 0.35f, false},
                {26, 0, 0, ModTarget::Warp1, 0.45f, false},
                {27, 0, 0, ModTarget::LfoRate, 0.65f, false},
                {28, 0, 1, ModTarget::FxWet, 0.5f, false},
                {29, 0, 1, ModTarget::Resonance, 0.35f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 4, ModTarget::Level, 0.35f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(4, 0.42f, 0.55f), makeOTT(0.72f, 4.5f), makePhaser(0.5f, 0.45f, 0.5f, 0.32f), makeReverb(0.9f, 0.7f, 0.12f)};
        }},
        {{"Deep 808 Sub", "Bass", "Elexerum", "Clean saturating 808 sub with pitch punch transient and warm tube harmonics"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.075f; p.master = 0.78f;
            setTable(p.osc[0], 17); p.osc[0].enabled = true; p.osc[0].position = 0.15f; p.osc[0].randomPhase = 0.f; p.osc[0].pitch = -12.f; p.osc[0].level = 0.92f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Tube, -1, 0.28f};
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.56f, 0.12f, 0.25f, 1.f, 0.3f};
            p.env[0] = {0.002f, 0.04f, 1.4f, 0.25f, 0.28f, 0.7f, 2.2f, 2.f};
            p.env[1] = {0.001f, 0.f, 0.048f, 0.f, 0.02f, 0.5f, 3.2f, 2.f};
            p.macros = {0.3f, 0.55f, 0.25f, 0.3f, 0.2f, 0.15f, 0.f, 0.2f};
            p.macroNames = {"SATURATE", "PUNCH", "TONE", "DECAY", "HARM", "DRIVE", "TUBE", "COMP"};
            p.mods = {
                {3, 26, 0, ModTarget::Pitch, 24.f, false},
                {25, 0, 0, ModTarget::FxDrive, 0.65f, false},
                {27, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {28, 0, 0, ModTarget::Decay, 0.65f, false},
                {29, 0, 0, ModTarget::Position, 0.75f, false},
                {30, 0, 0, ModTarget::Drive, 0.55f, false},
                {31, 0, 0, ModTarget::Warp1, 0.60f, false},
                {32, 0, 2, ModTarget::FxWet, 0.60f, false},
            };
            p.effects = {makeDist(0, 0.36f, 0.58f), makeEQ(65.f, 4.f, 2400.f, -2.f), makeComp(-16.f, 4.f, 2.f, 0.6f)};
        }},
        {{"Dubstep Yoink", "Bass", "Elexerum", "Metallic ring-mod tearout bass with hard sync and formant snap"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.03f; p.master = 0.72f;
            setTable(p.osc[0], 7); p.osc[0].enabled = true; p.osc[0].position = 0.2f; p.osc[0].unison = 3; p.osc[0].detune = 0.18f; p.osc[0].level = 0.85f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Sync, -1, 0.22f};
            setTable(p.osc[1], 11); p.osc[1].enabled = true; p.osc[1].position = 0.45f; p.osc[1].pitch = 7.f; p.osc[1].level = 0.48f; p.osc[1].filter1 = 1.f;
            setSub(p.osc[4], 0, -12.f, 0.85f, true);
            p.filters[0] = {true, FilterMode::Peak, 2, 0.45f, 0.64f, 0.45f, 0.9f, 0.2f};
            p.env[0] = {0.002f, 0.f, 0.35f, 0.85f, 0.08f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 2); p.lfos[0].rate = 2.f; p.lfos[0].synced = true;
            p.macros = {0.5f, 0.4f, 0.25f, 0.25f, 0.3f, 0.5f, 0.2f, 0.2f};
            p.macroNames = {"SYNC", "METAL", "RATE", "FILT", "DRIVE", "OTT", "FLANGE", "SUB"};
            p.mods = {
                {6, 0, 0, ModTarget::Warp1, 0.55f, false},
                {6, 0, 0, ModTarget::Cutoff, 0.36f, false},
                {6, 0, 0, ModTarget::Position, 0.65f, false},
                {25, 0, 0, ModTarget::Warp1, 0.35f, false},
                {26, 0, 1, ModTarget::Position, 0.55f, false},
                {27, 0, 0, ModTarget::LfoRate, 0.6f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {29, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {30, 0, 1, ModTarget::FxWet, 0.45f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 4, ModTarget::Level, 0.35f, false},
            };
            p.effects = {makeDist(3, 0.48f, 0.62f), makeOTT(0.75f, 5.f), makeFlanger(0.4f, 0.55f, 0.52f, 0.28f)};
        }},
        {{"Analog Ladder Bass", "Bass", "Elexerum", "Thick Moog-inspired mono bass with 24dB ZDF Ladder filter and sub warmth"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.055f; p.master = 0.74f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.45f; p.osc[0].unison = 2; p.osc[0].detune = 0.10f; p.osc[0].level = 0.85f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 2); p.osc[1].enabled = true; p.osc[1].position = 0.28f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.62f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.32f, 0.42f, 0.35f, 1.f, 0.4f};
            p.env[0] = {0.003f, 0.f, 0.55f, 0.75f, 0.12f, 0.8f, 2.2f, 2.f};
            p.env[1] = {0.002f, 0.f, 0.28f, 0.12f, 0.10f, 0.7f, 2.8f, 2.f};
            p.macros = {0.3f, 0.35f, 0.45f, 0.25f, 0.2f, 0.2f, 0.2f, 0.15f};
            p.macroNames = {"CUTOFF", "RESO", "ENV AMT", "DRIVE", "DECAY", "SUB", "CHORUS", "COMP"};
            p.mods = {
                {3, 27, 0, ModTarget::Cutoff, 0.52f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.42f, false},
                {26, 0, 0, ModTarget::Resonance, 0.40f, false},
                {28, 0, 0, ModTarget::Drive, 0.55f, false},
                {29, 0, 1, ModTarget::Decay, 0.60f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(0, 0.24f, 0.42f), makeChorus(0.4f, 0.3f, 0.18f), makeComp(-15.f, 4.f, 2.5f, 0.55f)};
        }},

        // ==================== LEAD (6) ====================
        {{"Supersaw Anthem", "Lead", "Elexerum", "Huge 9-voice stacked trance/EDM supersaw with Hyper, OTT and hall reverb"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.72f; p.osc[0].unison = 9; p.osc[0].detune = 0.38f; p.osc[0].blend = 0.8f; p.osc[0].width = 1.f; p.osc[0].level = 0.78f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.85f; p.osc[1].pitch = 12.f; p.osc[1].unison = 7; p.osc[1].detune = 0.34f; p.osc[1].blend = 0.72f; p.osc[1].width = 1.f; p.osc[1].level = 0.52f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].level = 0.16f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.84f, 0.16f, 0.18f, 1.f, 0.35f};
            p.env[0] = {0.006f, 0.f, 0.65f, 0.88f, 0.32f, 1.f, 2.f, 2.2f};
            p.macros = {0.35f, 0.5f, 0.3f, 0.25f, 0.25f, 0.15f, 0.35f, 0.2f};
            p.macroNames = {"DETUNE", "BRIGHT", "HYPER", "SPACE", "OCTAVE", "NOISE", "OTT", "DELAY"};
            p.mods = {
                {25, 0, 0, ModTarget::Detune, 0.4f, false},
                {25, 0, 1, ModTarget::Detune, 0.4f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.3f, false},
                {27, 0, 0, ModTarget::FxWet, 0.55f, false},
                {28, 0, 4, ModTarget::FxWet, 0.5f, false},
                {29, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 3, ModTarget::Level, 0.45f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeHyper(0.48f, 0.55f, 0.42f), makeOTT(0.48f, 3.f), makeEQ(160.f, -3.f, 7500.f, 3.5f), makeDelay(0.375f, 0.5f, 0.35f, 0.22f, true, true), makeReverb(3.2f, 0.92f, 0.30f)};
        }},
        {{"JP-8000 Hyper Lead", "Lead", "Elexerum", "Euphoric Supersaw Cluster + Sync Lead stack with lush Hadamard hall"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 12); p.osc[0].enabled = true; p.osc[0].position = 0.48f; p.osc[0].unison = 7; p.osc[0].detune = 0.30f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 16); p.osc[1].enabled = true; p.osc[1].position = 0.32f; p.osc[1].pitch = 12.f; p.osc[1].unison = 5; p.osc[1].detune = 0.24f; p.osc[1].level = 0.48f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.72f, 0.22f, 0.22f, 1.f, 0.4f};
            p.env[0] = {0.005f, 0.f, 0.6f, 0.88f, 0.30f, 1.f, 2.f, 2.2f};
            p.env[1] = {0.004f, 0.f, 0.26f, 0.25f, 0.18f, 1.f, 2.4f, 2.f};
            p.macros = {0.4f, 0.35f, 0.3f, 0.3f, 0.25f, 0.3f, 0.25f, 0.3f};
            p.macroNames = {"SYNC", "CUTOFF", "DETUNE", "HYPER", "OCTAVE", "OTT", "DELAY", "HALL"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.24f, false},
                {25, 0, 1, ModTarget::Position, 0.65f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {27, 0, 0, ModTarget::Detune, 0.45f, false},
                {28, 0, 0, ModTarget::FxWet, 0.55f, false},
                {29, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 1, ModTarget::FxWet, 0.50f, false},
                {31, 0, 2, ModTarget::FxWet, 0.45f, false},
                {32, 0, 3, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeHyper(0.44f, 0.5f, 0.36f), makeOTT(0.45f, 3.f), makeDelay(0.375f, 0.5f, 0.36f, 0.24f, true, true), makeReverb(3.6f, 0.95f, 0.32f)};
        }},
        {{"Analog Mono Glide", "Lead", "Elexerum", "Expressive singing synthwave lead with vibrato, legato glide and tape delay"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.11f; p.master = 0.72f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.55f; p.osc[0].unison = 3; p.osc[0].detune = 0.14f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 2); p.osc[1].enabled = true; p.osc[1].position = 0.32f; p.osc[1].pitch = 0.06f; p.osc[1].level = 0.55f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.62f, 0.28f, 0.30f, 1.f, 0.55f};
            p.env[0] = {0.012f, 0.f, 0.55f, 0.85f, 0.18f, 1.f, 2.f, 2.f};
            p.env[1] = {0.005f, 0.f, 0.35f, 0.35f, 0.15f, 1.f, 2.2f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.4f; p.lfos[0].delay = 0.25f; p.lfos[0].rise = 0.45f;
            p.macros = {0.35f, 0.3f, 0.25f, 0.3f, 0.25f, 0.15f, 0.25f, 0.25f};
            p.macroNames = {"VIBRATO", "CUTOFF", "WARMTH", "DELAY", "PWM", "RESO", "CHORUS", "REVERB"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.26f, false},
                {6, 25, 0, ModTarget::Tuning, 0.55f, true},
                {1, 0, 0, ModTarget::Tuning, 0.6f, true},
                {26, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {27, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {28, 0, 2, ModTarget::FxWet, 0.50f, false},
                {29, 0, 1, ModTarget::Position, 0.55f, false},
                {30, 0, 0, ModTarget::Resonance, 0.35f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.25f, 0.42f), makeChorus(0.45f, 0.38f, 0.30f), makeDelay(0.375f, 0.25f, 0.38f, 0.28f, true, true, 0.38f), makeReverb(2.4f, 0.85f, 0.24f)};
        }},
        {{"FM Cyberpunk Lead", "Lead", "Elexerum", "Cutting metallic FM lead with aggressive tube drive and phaser movement"}, [](Patch& p) {
            p.polyphony = 8; p.glide = 0.04f; p.master = 0.70f;
            setTable(p.osc[0], 3); p.osc[0].enabled = true; p.osc[0].position = 0.48f; p.osc[0].unison = 4; p.osc[0].detune = 0.22f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Tube, -1, 0.32f};
            setTable(p.osc[1], 11); p.osc[1].enabled = true; p.osc[1].position = 0.32f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.76f, 0.34f, 0.35f, 1.f, 0.4f};
            p.env[0] = {0.004f, 0.f, 0.42f, 0.78f, 0.22f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 0); p.lfos[0].rate = 0.5f; p.lfos[0].synced = true;
            p.macros = {0.4f, 0.35f, 0.25f, 0.2f, 0.2f, 0.25f, 0.35f, 0.25f};
            p.macroNames = {"FM INDEX", "GRIT", "PHASER", "SPACE", "DETUNE", "CUTOFF", "OTT", "DELAY"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.28f, false},
                {25, 0, 0, ModTarget::Position, 0.45f, false},
                {26, 0, 1, ModTarget::Position, 0.55f, false},
                {27, 0, 1, ModTarget::FxWet, 0.55f, false},
                {28, 0, 4, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Detune, 0.45f, false},
                {30, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(2, 0.40f, 0.52f), makePhaser(0.35f, 0.5f, 0.58f, 0.26f), makeOTT(0.50f, 3.f), makeDelay(0.25f, 0.375f, 0.36f, 0.24f, true, true), makeReverb(2.6f, 0.88f, 0.22f)};
        }},
        {{"Vocal Formant Lead", "Lead", "Elexerum", "Singing vowel-morphing lead powered by Formant Choir & Formant Filter"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.09f; p.master = 0.72f;
            setTable(p.osc[0], 5); p.osc[0].enabled = true; p.osc[0].position = 0.22f; p.osc[0].unison = 5; p.osc[0].detune = 0.20f; p.osc[0].level = 0.85f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.4f; p.osc[1].level = 0.32f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.78f, 0.22f, 0.15f, 1.f, 0.3f};
            p.filters[1] = {true, FilterMode::Formant, 1, 0.35f, 0.35f, 0.f, 0.35f, 0.f};
            p.serialFilters = true;
            p.env[0] = {0.025f, 0.f, 0.5f, 0.88f, 0.28f, 1.2f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].rate = 0.25f; p.lfos[0].synced = true;
            p.macros = {0.3f, 0.3f, 0.25f, 0.3f, 0.35f, 0.2f, 0.2f, 0.25f};
            p.macroNames = {"VOWEL", "AIR", "CHORUS", "REVERB", "FORMANT", "DETUNE", "OTT", "DELAY"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.55f, false},
                {25, 0, 0, ModTarget::Position, 0.65f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.25f, false},
                {27, 0, 0, ModTarget::FxWet, 0.55f, false},
                {28, 0, 3, ModTarget::FxWet, 0.55f, false},
                {29, 0, 1, ModTarget::Cutoff, 0.65f, false},
                {30, 0, 0, ModTarget::Detune, 0.40f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeChorus(0.55f, 0.42f, 0.35f), makeOTT(0.35f, 2.5f), makeDelay(0.375f, 0.5f, 0.34f, 0.25f, true, true), makeReverb(3.0f, 0.92f, 0.32f)};
        }},
        {{"Chiptune Pulse", "Lead", "Elexerum", "Nostalgic 8-bit square/pulse lead with snappy PWM and bit-crush shimmer"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.72f;
            setTable(p.osc[0], 2); p.osc[0].enabled = true; p.osc[0].position = 0.55f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 0); p.osc[1].enabled = true; p.osc[1].position = 0.2f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.38f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.94f, 0.1f, 0.f, 1.f, 0.f};
            p.env[0] = {0.002f, 0.f, 0.25f, 0.72f, 0.08f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 6); p.lfos[0].rate = 4.f; p.lfos[0].synced = true;
            p.macros = {0.4f, 0.2f, 0.3f, 0.25f, 0.25f, 0.f, 0.2f, 0.15f};
            p.macroNames = {"PWM", "CRUSH", "DELAY", "OCTAVE", "STEP", "FILTER", "CRUSH%", "SPACE"};
            p.mods = {
                {6, 29, 0, ModTarget::Position, 0.45f, false},
                {25, 0, 0, ModTarget::Position, 0.5f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 0, ModTarget::Cutoff, -0.55f, false},
                {31, 0, 0, ModTarget::FxWet, 0.55f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(1, 0.22f, 0.35f), makeDelay(0.1875f, 0.25f, 0.30f, 0.26f, true, true), makeReverb(1.5f, 0.8f, 0.16f)};
        }},

        // ==================== PAD (6) ====================
        {{"Aurora Shimmer Pad", "Pad", "Elexerum", "Lush evolving glass & choir stereo pad with slow modulation and huge hall"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.66f;
            setTable(p.osc[0], 10); p.osc[0].enabled = true; p.osc[0].position = 0.2f; p.osc[0].unison = 7; p.osc[0].detune = 0.28f; p.osc[0].width = 1.f; p.osc[0].level = 0.74f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 5); p.osc[1].enabled = true; p.osc[1].position = 0.35f; p.osc[1].pitch = 12.f; p.osc[1].unison = 5; p.osc[1].detune = 0.24f; p.osc[1].level = 0.56f; p.osc[1].filter1 = 1.f;
            setTable(p.osc[2], 1); p.osc[2].enabled = true; p.osc[2].position = 0.15f; p.osc[2].pitch = -12.f; p.osc[2].unison = 3; p.osc[2].detune = 0.16f; p.osc[2].level = 0.45f; p.osc[2].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.54f, 0.20f, 0.12f, 1.f, 0.4f};
            p.env[0] = {0.65f, 0.f, 1.8f, 0.82f, 1.65f, 1.3f, 2.f, 2.2f};
            p.env[1] = {0.95f, 0.f, 2.2f, 0.45f, 1.4f, 1.4f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.18f;
            setLfoShape(p.lfos[1], 0); p.lfos[1].synced = false; p.lfos[1].rate = 0.11f;
            p.macros = {0.4f, 0.55f, 0.35f, 0.3f, 0.3f, 0.25f, 0.35f, 0.25f};
            p.macroNames = {"SHIMMER", "SPACE", "WARMTH", "MOTION", "CHOIR", "ATTACK", "CHORUS", "DELAY"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.28f, false},
                {6, 0, 0, ModTarget::Position, 0.65f, false},
                {7, 0, 1, ModTarget::Position, 0.58f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {26, 0, 2, ModTarget::FxWet, 0.45f, false},
                {27, 0, 2, ModTarget::Level, 0.45f, false},
                {28, 0, 0, ModTarget::LfoRate, 0.55f, false},
                {29, 0, 1, ModTarget::Level, 0.40f, false},
                {30, 0, 0, ModTarget::Attack, 0.60f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 1, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeChorus(0.32f, 0.45f, 0.42f), makeDelay(0.5f, 0.75f, 0.44f, 0.28f, true, true), makeReverb(5.8f, 1.f, 0.52f)};
        }},
        {{"Spectral Horizon Pad", "Pad", "Elexerum", "Evolving Spectral Chords wavetable through Serial Formant -> Ladder 24"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 14); p.osc[0].enabled = true; p.osc[0].position = 0.15f; p.osc[0].unison = 6; p.osc[0].detune = 0.26f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 10); p.osc[1].enabled = true; p.osc[1].position = 0.4f; p.osc[1].pitch = 12.f; p.osc[1].unison = 4; p.osc[1].detune = 0.22f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Formant, 1, 0.25f, 0.32f, 0.12f, 0.45f, 0.f};
            p.filters[1] = {true, FilterMode::Ladder, 2, 0.62f, 0.18f, 0.12f, 1.f, 0.35f};
            p.serialFilters = true;
            p.env[0] = {0.85f, 0.f, 2.0f, 0.85f, 1.85f, 1.4f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.14f; p.lfos[0].free = true;
            setLfoShape(p.lfos[1], 0); p.lfos[1].synced = false; p.lfos[1].rate = 0.09f; p.lfos[1].free = true;
            p.macros = {0.35f, 0.45f, 0.5f, 0.3f, 0.35f, 0.25f, 0.3f, 0.25f};
            p.macroNames = {"CHORDS", "VOWEL", "CUTOFF", "MOTION", "HALL", "GLASS", "DELAY", "CHORUS"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.65f, false},
                {7, 0, 0, ModTarget::Cutoff, 0.55f, false},
                {25, 0, 0, ModTarget::Position, 0.50f, false},
                {26, 0, 0, ModTarget::FilterMix, 0.55f, false},
                {27, 0, 1, ModTarget::Cutoff, 0.35f, false},
                {28, 0, 0, ModTarget::LfoRate, 0.55f, false},
                {29, 0, 2, ModTarget::FxWet, 0.50f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 1, ModTarget::FxWet, 0.45f, false},
                {32, 0, 0, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeChorus(0.28f, 0.45f, 0.36f), makeDelay(0.5f, 0.75f, 0.45f, 0.30f, true, true, 0.40f), makeReverb(6.4f, 1.f, 0.54f, 0.32f, 0.025f)};
        }},
        {{"Warm Tape Strings", "Pad", "Elexerum", "Vintage polyphonic analog string ensemble with subtle drift and phaser"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.38f; p.osc[0].unison = 6; p.osc[0].detune = 0.22f; p.osc[0].level = 0.76f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 2); p.osc[1].enabled = true; p.osc[1].position = 0.25f; p.osc[1].unison = 4; p.osc[1].detune = 0.18f; p.osc[1].level = 0.52f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.58f, 0.16f, 0.22f, 1.f, 0.45f};
            p.env[0] = {0.42f, 0.f, 1.2f, 0.86f, 0.95f, 1.2f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.35f;
            p.macros = {0.35f, 0.3f, 0.4f, 0.25f, 0.3f, 0.2f, 0.25f, 0.3f};
            p.macroNames = {"BRIGHT", "PHASER", "REVERB", "DRIFT", "PWM", "ATTACK", "WARMTH", "CHORUS"};
            p.mods = {
                {6, 0, 1, ModTarget::Position, 0.35f, false},
                {6, 28, 0, ModTarget::Tuning, 0.22f, true},
                {25, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {26, 0, 0, ModTarget::FxWet, 0.5f, false},
                {27, 0, 3, ModTarget::FxWet, 0.55f, false},
                {29, 0, 1, ModTarget::Position, 0.50f, false},
                {30, 0, 0, ModTarget::Attack, 0.55f, false},
                {31, 0, 0, ModTarget::Drive, 0.45f, false},
                {32, 0, 1, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makePhaser(0.24f, 0.42f, 0.48f, 0.30f), makeChorus(0.42f, 0.45f, 0.40f), makeEQ(180.f, 2.5f, 5200.f, -2.f), makeReverb(4.2f, 0.95f, 0.40f)};
        }},
        {{"Dark Dystopian Drone", "Pad", "Elexerum", "Cinematic sci-fi sub drone with slow morphing metallic textures and comb"}, [](Patch& p) {
            p.polyphony = 8; p.master = 0.68f;
            setTable(p.osc[0], 9); p.osc[0].enabled = true; p.osc[0].pitch = -12.f; p.osc[0].unison = 5; p.osc[0].detune = 0.32f; p.osc[0].level = 0.78f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 7); p.osc[1].enabled = true; p.osc[1].position = 0.25f; p.osc[1].unison = 4; p.osc[1].detune = 0.35f; p.osc[1].level = 0.46f; p.osc[1].filter2 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.24f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.42f, 0.36f, 0.38f, 1.f, 0.2f};
            p.filters[1] = {true, FilterMode::Band, 1, 0.55f, 0.52f, 0.25f, 0.8f, 0.2f};
            p.env[0] = {1.1f, 0.f, 2.f, 0.88f, 2.2f, 1.3f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.09f;
            setLfoShape(p.lfos[1], 0); p.lfos[1].synced = false; p.lfos[1].rate = 0.14f;
            p.macros = {0.4f, 0.45f, 0.5f, 0.3f, 0.2f, 0.25f, 0.25f, 0.25f};
            p.macroNames = {"DARKNESS", "METAL", "CAVERN", "GRIT", "NOISE", "DETUNE", "MOTION", "FLANGE"};
            p.mods = {
                {6, 0, 0, ModTarget::Cutoff, 0.24f, false},
                {7, 0, 1, ModTarget::Position, 0.72f, false},
                {7, 0, 1, ModTarget::Cutoff, 0.30f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {26, 0, 1, ModTarget::Level, 0.45f, false},
                {27, 0, 2, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 3, ModTarget::Level, 0.45f, false},
                {30, 0, 0, ModTarget::Detune, 0.45f, false},
                {31, 0, 1, ModTarget::LfoRate, 0.55f, false},
                {32, 0, 1, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.35f, 0.48f), makeFlanger(0.12f, 0.55f, 0.45f, 0.25f), makeReverb(7.5f, 1.f, 0.58f)};
        }},
        {{"Glass Choir Pad", "Pad", "Elexerum", "Airy angelic choir with crystal upper harmonics and wide stereo shimmer"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 5); p.osc[0].enabled = true; p.osc[0].position = 0.12f; p.osc[0].unison = 6; p.osc[0].detune = 0.24f; p.osc[0].level = 0.78f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 10); p.osc[1].enabled = true; p.osc[1].position = 0.55f; p.osc[1].pitch = 12.f; p.osc[1].unison = 4; p.osc[1].detune = 0.20f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.68f, 0.15f, 0.08f, 1.f, 0.4f};
            p.env[0] = {0.55f, 0.f, 1.5f, 0.85f, 1.45f, 1.2f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.22f;
            p.macros = {0.3f, 0.45f, 0.5f, 0.25f, 0.2f, 0.2f, 0.3f, 0.25f};
            p.macroNames = {"VOWEL", "GLASS", "HALL", "AIR", "DETUNE", "ATTACK", "CHORUS", "DELAY"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.48f, false},
                {25, 0, 0, ModTarget::Position, 0.55f, false},
                {26, 0, 1, ModTarget::Level, 0.45f, false},
                {27, 0, 3, ModTarget::FxWet, 0.50f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.28f, false},
                {29, 0, 0, ModTarget::Detune, 0.40f, false},
                {30, 0, 0, ModTarget::Attack, 0.55f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeChorus(0.38f, 0.45f, 0.36f), makeEQ(220.f, -2.5f, 8000.f, 3.5f), makeDelay(0.5f, 0.375f, 0.38f, 0.24f, true, true), makeReverb(5.4f, 1.f, 0.48f)};
        }},
        {{"Ethereal Drift", "Pad", "Elexerum", "Dreamy ambient FM pad with hypnotic stereo delay and subtle pitch sway"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.68f;
            setTable(p.osc[0], 3); p.osc[0].enabled = true; p.osc[0].position = 0.18f; p.osc[0].unison = 5; p.osc[0].detune = 0.26f; p.osc[0].level = 0.72f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 8); p.osc[1].enabled = true; p.osc[1].position = 0.3f; p.osc[1].pitch = 7.f; p.osc[1].unison = 3; p.osc[1].detune = 0.20f; p.osc[1].level = 0.38f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.60f, 0.22f, 0.1f, 1.f, 0.35f};
            p.env[0] = {0.75f, 0.f, 2.f, 0.78f, 1.9f, 1.4f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.27f;
            p.macros = {0.35f, 0.45f, 0.35f, 0.45f, 0.25f, 0.2f, 0.3f, 0.25f};
            p.macroNames = {"DRIFT", "FIFTH", "ECHO", "SPACE", "TONE", "FM", "CHORUS", "RELEASE"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.38f, false},
                {6, 25, 0, ModTarget::Tuning, 0.28f, true},
                {26, 0, 1, ModTarget::Level, 0.45f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 2, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {30, 0, 0, ModTarget::Position, 0.50f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 0, ModTarget::Release, 0.60f, false},
            };
            p.effects = {makeChorus(0.28f, 0.5f, 0.38f), makeDelay(0.5f, 0.75f, 0.48f, 0.35f, true, true), makeReverb(6.2f, 1.f, 0.52f)};
        }},

        // ==================== PLUCK (4) ====================
        {{"Future Bass Chords", "Pluck", "Elexerum", "Wide supersaw future bass synth with lush LFO/envelope filter swell"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.65f; p.osc[0].unison = 7; p.osc[0].detune = 0.32f; p.osc[0].width = 1.f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 2); p.osc[1].enabled = true; p.osc[1].position = 0.42f; p.osc[1].pitch = 12.f; p.osc[1].unison = 5; p.osc[1].detune = 0.28f; p.osc[1].level = 0.46f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.34f, 0.24f, 0.20f, 1.f, 0.4f};
            p.env[0] = {0.004f, 0.f, 0.55f, 0.42f, 0.38f, 1.f, 2.2f, 2.2f};
            p.env[1] = {0.008f, 0.f, 0.42f, 0.12f, 0.25f, 1.f, 2.5f, 2.f};
            setLfoShape(p.lfos[0], 5); p.lfos[0].rate = 1.f; p.lfos[0].synced = true;
            p.macros = {0.4f, 0.35f, 0.3f, 0.35f, 0.2f, 0.25f, 0.3f, 0.f};
            p.macroNames = {"PUMP", "CUTOFF", "DETUNE", "OTT", "DECAY", "SPACE", "HYPER", "RATE"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.44f, false},
                {6, 25, 0, ModTarget::Cutoff, 0.38f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {27, 0, 0, ModTarget::Detune, 0.40f, false},
                {28, 0, 1, ModTarget::FxWet, 0.50f, false},
                {29, 0, 1, ModTarget::Decay, 0.55f, false},
                {30, 0, 3, ModTarget::FxWet, 0.50f, false},
                {31, 0, 0, ModTarget::FxWet, 0.55f, false},
                {32, 0, 0, ModTarget::LfoRate, 0.65f, false},
            };
            p.effects = {makeHyper(0.45f, 0.5f, 0.38f), makeOTT(0.55f, 3.5f), makeDelay(0.375f, 0.5f, 0.30f, 0.22f, true, true), makeReverb(2.8f, 0.92f, 0.28f)};
        }},
        {{"Kalimba FM Pluck", "Pluck", "Elexerum", "Organic percussive FM kalimba/marimba pluck with woody transient"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.74f;
            setTable(p.osc[0], 3); p.osc[0].enabled = true; p.osc[0].position = 0.14f; p.osc[0].level = 0.85f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 10); p.osc[1].enabled = true; p.osc[1].position = 0.25f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.34f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.22f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.46f, 0.18f, 0.12f, 1.f, 0.5f};
            p.env[0] = {0.002f, 0.f, 0.48f, 0.0f, 0.34f, 0.7f, 2.8f, 2.5f};
            p.env[1] = {0.001f, 0.f, 0.14f, 0.0f, 0.10f, 0.6f, 3.2f, 2.f};
            p.macros = {0.35f, 0.25f, 0.3f, 0.3f, 0.2f, 0.25f, 0.15f, 0.2f};
            p.macroNames = {"BRIGHT", "WOOD", "ECHO", "SPACE", "DECAY", "BELL", "RESO", "TONE"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.42f, false},
                {3, 0, 0, ModTarget::Position, 0.40f, false},
                {3, 0, 3, ModTarget::Level, 0.35f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.22f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {26, 0, 3, ModTarget::Level, 0.40f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 2, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Decay, 0.50f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 0, ModTarget::Resonance, 0.35f, false},
                {32, 0, 0, ModTarget::Position, 0.40f, false},
            };
            p.effects = {makeEQ(180.f, 2.f, 4500.f, 2.5f), makeDelay(0.375f, 0.25f, 0.36f, 0.26f, true, true), makeReverb(2.6f, 0.88f, 0.28f)};
        }},
        {{"Trance Detune Pluck", "Pluck", "Elexerum", "Crisp euphoric progressive trance pluck with dotted-8th ping-pong delay"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.70f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.55f; p.osc[0].unison = 6; p.osc[0].detune = 0.26f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 0); p.osc[1].enabled = true; p.osc[1].position = 0.4f; p.osc[1].pitch = 12.f; p.osc[1].unison = 4; p.osc[1].detune = 0.20f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.30f, 0.22f, 0.16f, 1.f, 0.45f};
            p.env[0] = {0.002f, 0.f, 0.36f, 0.08f, 0.24f, 0.8f, 2.6f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.22f, 0.04f, 0.15f, 0.7f, 2.8f, 2.f};
            p.macros = {0.3f, 0.35f, 0.3f, 0.25f, 0.2f, 0.25f, 0.3f, 0.15f};
            p.macroNames = {"CUTOFF", "DECAY", "DELAY", "REVERB", "DETUNE", "OCTAVE", "OTT", "DRIVE"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.52f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {26, 0, 1, ModTarget::Decay, 0.45f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 2, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Detune, 0.45f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 0, ModTarget::Drive, 0.45f, false},
            };
            p.effects = {makeOTT(0.35f, 2.5f), makeDelay(0.375f, 0.5f, 0.42f, 0.34f, true, true), makeReverb(3.2f, 0.92f, 0.28f)};
        }},
        {{"Muted Harp", "Pluck", "Elexerum", "Delicate plucked glass-triangle harp with gentle chorus and shimmer"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.74f;
            setTable(p.osc[0], 0); p.osc[0].enabled = true; p.osc[0].position = 0.22f; p.osc[0].unison = 2; p.osc[0].detune = 0.10f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 10); p.osc[1].enabled = true; p.osc[1].position = 0.18f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.48f, 0.14f, 0.06f, 1.f, 0.55f};
            p.env[0] = {0.003f, 0.f, 0.95f, 0.0f, 0.65f, 0.8f, 2.5f, 2.4f};
            p.env[1] = {0.002f, 0.f, 0.28f, 0.0f, 0.20f, 0.7f, 2.8f, 2.f};
            p.macros = {0.3f, 0.4f, 0.35f, 0.2f, 0.25f, 0.2f, 0.15f, 0.25f};
            p.macroNames = {"BRIGHT", "GLASS", "HALL", "ECHO", "CHORUS", "DECAY", "WARMTH", "DETUNE"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.36f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.20f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {26, 0, 1, ModTarget::Level, 0.45f, false},
                {27, 0, 2, ModTarget::FxWet, 0.50f, false},
                {28, 0, 1, ModTarget::FxWet, 0.45f, false},
                {29, 0, 0, ModTarget::FxWet, 0.50f, false},
                {30, 0, 0, ModTarget::Decay, 0.50f, false},
                {31, 0, 0, ModTarget::Drive, 0.35f, false},
                {32, 0, 0, ModTarget::Detune, 0.40f, false},
            };
            p.effects = {makeChorus(0.42f, 0.32f, 0.26f), makeDelay(0.375f, 0.5f, 0.32f, 0.20f, true, true), makeReverb(3.6f, 0.95f, 0.36f)};
        }},

        // ==================== KEYS (5) ====================
        {{"Neo-Soul Rhodes FM", "Keys", "Elexerum", "Silky electric piano with bell tine attack, stereo tremolo and warm chorus"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.72f;
            setTable(p.osc[0], 3); p.osc[0].enabled = true; p.osc[0].position = 0.08f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 0); p.osc[1].enabled = true; p.osc[1].position = 0.0f; p.osc[1].level = 0.46f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.60f, 0.12f, 0.18f, 1.f, 0.45f};
            p.env[0] = {0.004f, 0.f, 2.1f, 0.22f, 0.38f, 0.9f, 2.4f, 2.2f};
            p.env[1] = {0.002f, 0.f, 0.24f, 0.02f, 0.15f, 0.7f, 3.0f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 4.2f;
            p.macros = {0.35f, 0.4f, 0.3f, 0.25f, 0.25f, 0.2f, 0.2f, 0.2f};
            p.macroNames = {"TINE", "TREMOLO", "CHORUS", "REVERB", "WARMTH", "BARK", "TREM RT", "DECAY"};
            p.mods = {
                {3, 0, 0, ModTarget::Position, 0.28f, false},
                {3, 0, 0, ModTarget::Cutoff, 0.24f, false},
                {16, 0, 0, ModTarget::Position, 0.18f, false},
                {6, 26, 0, ModTarget::Pan, 0.65f, true},
                {25, 0, 0, ModTarget::Position, 0.32f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 3, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {30, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {31, 0, 0, ModTarget::LfoRate, 0.50f, false},
                {32, 0, 0, ModTarget::Decay, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.18f, 0.32f), makeChorus(0.45f, 0.42f, 0.34f), makeEQ(160.f, 2.5f, 4800.f, 2.f), makeReverb(2.4f, 0.88f, 0.26f)};
        }},
        {{"Cinematic Horn Brass", "Keys", "Elexerum", "Lush Brass Ensemble wavetable through expressive 24dB Ladder filter"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 15); p.osc[0].enabled = true; p.osc[0].position = 0.32f; p.osc[0].unison = 5; p.osc[0].detune = 0.18f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.25f; p.osc[1].pitch = -12.f; p.osc[1].unison = 3; p.osc[1].detune = 0.14f; p.osc[1].level = 0.45f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.36f, 0.22f, 0.24f, 1.f, 0.45f};
            p.env[0] = {0.065f, 0.f, 1.0f, 0.84f, 0.48f, 1.2f, 2.f, 2.f};
            p.env[1] = {0.095f, 0.f, 0.75f, 0.35f, 0.35f, 1.3f, 2.2f, 2.f};
            p.macros = {0.35f, 0.4f, 0.35f, 0.2f, 0.25f, 0.2f, 0.25f, 0.25f};
            p.macroNames = {"BLARE", "CUTOFF", "HALL", "ATTACK", "DETUNE", "DRIVE", "CHORUS", "SUB"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.42f, false},
                {3, 0, 0, ModTarget::Position, 0.35f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.18f, false},
                {25, 0, 0, ModTarget::Position, 0.55f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {27, 0, 2, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::Attack, 0.50f, false},
                {29, 0, 0, ModTarget::Detune, 0.40f, false},
                {30, 0, 0, ModTarget::Drive, 0.50f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 1, ModTarget::Level, 0.45f, false},
            };
            p.effects = {makeChorus(0.38f, 0.38f, 0.30f), makeEQ(150.f, 2.5f, 4500.f, 2.f), makeReverb(3.8f, 0.95f, 0.36f, 0.35f, 0.018f)};
        }},
        {{"Lo-Fi Dusty EP", "Keys", "Elexerum", "Warm detuned tape keys with pitch wobble, vinyl noise and gentle crunch"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.72f;
            setTable(p.osc[0], 8); p.osc[0].enabled = true; p.osc[0].position = 0.22f; p.osc[0].unison = 2; p.osc[0].detune = 0.12f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.50f, 0.16f, 0.24f, 1.f, 0.35f};
            p.env[0] = {0.010f, 0.f, 1.5f, 0.38f, 0.42f, 1.f, 2.2f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.85f;
            p.macros = {0.4f, 0.25f, 0.3f, 0.2f, 0.25f, 0.25f, 0.2f, 0.2f};
            p.macroNames = {"WOBBLE", "DUST", "TONE", "CRUSH", "CHORUS", "ROOM", "DRIVE", "DRAWBAR"};
            p.mods = {
                {6, 25, 0, ModTarget::Tuning, 0.45f, true},
                {26, 0, 3, ModTarget::Level, 0.40f, false},
                {27, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.50f, false},
                {29, 0, 1, ModTarget::FxWet, 0.50f, false},
                {30, 0, 3, ModTarget::FxWet, 0.50f, false},
                {31, 0, 0, ModTarget::Drive, 0.45f, false},
                {32, 0, 0, ModTarget::Position, 0.55f, false},
            };
            p.effects = {makeDist(1, 0.16f, 0.22f), makeChorus(0.35f, 0.45f, 0.32f), makeEQ(200.f, 2.f, 3800.f, -4.5f), makeReverb(2.1f, 0.78f, 0.26f)};
        }},
        {{"Retro Brass Poly", "Keys", "Elexerum", "Lush 80s Prophet-inspired poly brass with expressive filter envelope"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.46f; p.osc[0].unison = 4; p.osc[0].detune = 0.20f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.36f; p.osc[1].pitch = 0.08f; p.osc[1].unison = 3; p.osc[1].detune = 0.18f; p.osc[1].level = 0.62f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.38f, 0.28f, 0.26f, 1.f, 0.45f};
            p.env[0] = {0.032f, 0.f, 0.9f, 0.78f, 0.36f, 1.1f, 2.f, 2.f};
            p.env[1] = {0.055f, 0.f, 0.55f, 0.32f, 0.28f, 1.2f, 2.2f, 2.f};
            p.macros = {0.35f, 0.35f, 0.3f, 0.15f, 0.2f, 0.2f, 0.25f, 0.2f};
            p.macroNames = {"BRASS", "CHORUS", "REVERB", "ATTACK", "DETUNE", "RESO", "WARMTH", "ENV AMT"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.44f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.16f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {26, 0, 1, ModTarget::FxWet, 0.50f, false},
                {27, 0, 2, ModTarget::FxWet, 0.50f, false},
                {28, 0, 0, ModTarget::Attack, 0.45f, false},
                {29, 0, 0, ModTarget::Detune, 0.40f, false},
                {30, 0, 0, ModTarget::Resonance, 0.35f, false},
                {31, 0, 0, ModTarget::FxDrive, 0.45f, false},
                {32, 0, 1, ModTarget::Decay, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.20f, 0.32f), makeChorus(0.50f, 0.48f, 0.40f), makeReverb(2.6f, 0.90f, 0.28f)};
        }},
        {{"Crystal Bell Keys", "Keys", "Elexerum", "Sparkling crystalline FM & glass harmonics mallet keys with wide shimmer"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.72f;
            setTable(p.osc[0], 10); p.osc[0].enabled = true; p.osc[0].position = 0.42f; p.osc[0].unison = 3; p.osc[0].detune = 0.14f; p.osc[0].level = 0.76f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 3); p.osc[1].enabled = true; p.osc[1].position = 0.52f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.76f, 0.14f, 0.06f, 1.f, 0.5f};
            p.env[0] = {0.002f, 0.f, 1.8f, 0.08f, 1.15f, 0.7f, 2.6f, 2.4f};
            p.env[1] = {0.001f, 0.f, 0.38f, 0.05f, 0.25f, 0.7f, 2.8f, 2.f};
            p.macros = {0.4f, 0.45f, 0.35f, 0.3f, 0.2f, 0.25f, 0.25f, 0.2f};
            p.macroNames = {"SPARKLE", "SPACE", "ECHO", "BELL", "DETUNE", "TONE", "CHORUS", "DECAY"};
            p.mods = {
                {3, 0, 0, ModTarget::Position, 0.38f, false},
                {3, 0, 1, ModTarget::Position, 0.35f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.25f, false},
                {26, 0, 2, ModTarget::FxWet, 0.50f, false},
                {27, 0, 1, ModTarget::FxWet, 0.45f, false},
                {28, 0, 1, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::Detune, 0.40f, false},
                {30, 0, 0, ModTarget::Position, 0.45f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 0, ModTarget::Decay, 0.55f, false},
            };
            p.effects = {makeChorus(0.45f, 0.35f, 0.28f), makeDelay(0.375f, 0.5f, 0.36f, 0.28f, true, true), makeReverb(4.5f, 1.f, 0.42f)};
        }},

        // ==================== FX / ARP (3) ====================
        {{"Rhythmic Gate Arp", "FX", "Elexerum", "Synced 8-step rhythmic filter/amp sequence ready for instant EDM energy"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.6f; p.osc[0].unison = 5; p.osc[0].detune = 0.28f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 11); p.osc[1].enabled = true; p.osc[1].position = 0.3f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.28f, 0.38f, 0.24f, 1.f, 0.35f};
            p.env[0] = {0.004f, 0.f, 0.5f, 0.90f, 0.28f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 6); p.lfos[0].rate = 1.f; p.lfos[0].synced = true;
            p.macros = {0.5f, 0.35f, 0.3f, 0.25f, 0.25f, 0.2f, 0.25f, 0.3f};
            p.macroNames = {"GATE", "RATE", "DELAY", "SPACE", "GRIT", "RESO", "DETUNE", "OTT"};
            p.mods = {
                {6, 25, 0, ModTarget::Cutoff, 0.58f, false},
                {6, 25, 0, ModTarget::Amp, 0.65f, false},
                {26, 0, 0, ModTarget::LfoRate, 0.6f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 2, ModTarget::FxWet, 0.50f, false},
                {29, 0, 1, ModTarget::Position, 0.55f, false},
                {30, 0, 0, ModTarget::Resonance, 0.35f, false},
                {31, 0, 0, ModTarget::Detune, 0.45f, false},
                {32, 0, 0, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeOTT(0.45f, 3.f), makeDelay(0.375f, 0.5f, 0.40f, 0.30f, true, true), makeReverb(2.8f, 0.92f, 0.26f)};
        }},
        {{"Sci-Fi Riser", "FX", "Elexerum", "Dramatic ascending tension riser with pitch sweep, phaser and massive wash"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.68f;
            setTable(p.osc[0], 7); p.osc[0].enabled = true; p.osc[0].position = 0.1f; p.osc[0].unison = 6; p.osc[0].detune = 0.35f; p.osc[0].level = 0.72f; p.osc[0].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].level = 0.42f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Band, 2, 0.26f, 0.58f, 0.35f, 0.92f, 0.1f};
            p.env[0] = {0.25f, 0.f, 4.f, 0.95f, 1.4f, 1.4f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 3); p.lfos[0].rate = 0.125f; p.lfos[0].synced = true; p.lfos[0].oneShot = true;
            setLfoShape(p.lfos[1], 1); p.lfos[1].rate = 4.f; p.lfos[1].synced = true;
            p.macros = {0.4f, 0.5f, 0.5f, 0.3f, 0.35f, 0.25f, 0.25f, 0.25f};
            p.macroNames = {"SPEED", "PITCH", "SPACE", "NOISE", "PHASER", "DETUNE", "RESO", "DRIVE"};
            p.mods = {
                {6, 26, 0, ModTarget::Pitch, 32.f, false},
                {6, 0, 0, ModTarget::Cutoff, 0.58f, false},
                {6, 0, 0, ModTarget::Position, 0.85f, false},
                {6, 0, 1, ModTarget::LfoRate, 0.75f, false},
                {7, 0, 0, ModTarget::Pan, 0.8f, true},
                {25, 0, 0, ModTarget::LfoRate, 0.65f, false},
                {27, 0, 2, ModTarget::FxWet, 0.55f, false},
                {28, 0, 3, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::FxWet, 0.55f, false},
                {30, 0, 0, ModTarget::Detune, 0.45f, false},
                {31, 0, 0, ModTarget::Resonance, 0.35f, false},
                {32, 0, 0, ModTarget::Drive, 0.50f, false},
            };
            p.effects = {makePhaser(0.55f, 0.65f, 0.5f, 0.48f), makeDelay(0.25f, 0.375f, 0.46f, 0.34f, true, true), makeReverb(6.5f, 1.f, 0.54f)};
        }},
        {{"Sub Impact Drop", "FX", "Elexerum", "Cinematic trailer sub boom with fast pitch drop and cavernous reverb"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.76f;
            setTable(p.osc[0], 0); p.osc[0].enabled = true; p.osc[0].pitch = -12.f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.92f; p.osc[0].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.45f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.32f, 0.25f, 0.45f, 1.f, 0.1f};
            p.env[0] = {0.002f, 0.08f, 2.8f, 0.0f, 1.5f, 0.6f, 2.2f, 2.f};
            p.env[1] = {0.001f, 0.f, 0.42f, 0.0f, 0.2f, 0.5f, 3.0f, 2.f};
            p.macros = {0.5f, 0.4f, 0.45f, 0.3f, 0.25f, 0.2f, 0.35f, 0.25f};
            p.macroNames = {"PUNCH", "DRIVE", "TAIL", "NOISE", "DECAY", "TONE", "OTT", "SPACE"};
            p.mods = {
                {3, 25, 0, ModTarget::Pitch, 36.f, false},
                {3, 0, 0, ModTarget::Cutoff, 0.48f, false},
                {3, 0, 3, ModTarget::Level, 0.45f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {27, 0, 2, ModTarget::FxTime, 0.60f, false},
                {28, 0, 3, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::Decay, 0.55f, false},
                {30, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(0, 0.48f, 0.65f), makeOTT(0.45f, 3.5f), makeReverb(5.5f, 0.95f, 0.44f)};
        }},
    };
    return items;
}

} // namespace

int factoryPresetCount() { return static_cast<int>(catalog().size()); }

const FactoryPresetMeta& factoryPresetMeta(int index)
{
    const auto& list = catalog();
    return list[std::clamp(index, 0, static_cast<int>(list.size()) - 1)].meta;
}

std::shared_ptr<Patch> loadFactoryPreset(int index)
{
    const auto& list = catalog();
    const auto& entry = list[std::clamp(index, 0, static_cast<int>(list.size()) - 1)];
    auto p = initPatch();
    p->format = 3;
    p->name = entry.meta.name;
    p->category = entry.meta.category;
    p->author = entry.meta.author;
    entry.build(*p);
    p->original = serializeElxp(*p);
    return p;
}

} // namespace elexerum
