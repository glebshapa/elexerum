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
            case 7: {                                                               // 16-step synthwave pulse
                constexpr float steps[16]{1.f,0.18f,0.85f,0.22f, 0.95f,0.15f,0.75f,0.35f,
                                          1.f,0.20f,0.88f,0.12f, 0.92f,0.30f,0.80f,0.18f};
                l.curve[i] = steps[std::min<size_t>(15, static_cast<size_t>(x * 16.f))];
                break;
            }
            case 8: {                                                               // 4-step chiptune arp
                constexpr float steps[4]{0.f, 0.33f, 0.67f, 1.f};
                l.curve[i] = steps[std::min<size_t>(3, static_cast<size_t>(x * 4.f))];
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
Effect makeWidth(float width, float gain = 0.f, float wet = 1.f) {
    Effect e; e.kind = FxKind::Width; e.width = width; e.gain = gain; e.wet = wet; return e;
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
                {6, 1, 0, ModTarget::Tuning, 0.6f, true},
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
        {{"Warm Tape Strings", "Strings", "Elexerum", "Vintage polyphonic analog string ensemble with subtle drift and phaser"}, [](Patch& p) {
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
        {{"Cinematic Horn Brass", "Brass", "Elexerum", "Lush Brass Ensemble wavetable through expressive 24dB Ladder filter"}, [](Patch& p) {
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
        {{"Retro Brass Poly", "Brass", "Elexerum", "Lush 80s Prophet-inspired poly brass with expressive filter envelope"}, [](Patch& p) {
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

        // ==================== 0.4.0 EXPANSION: ICONIC HITS & INSTRUMENTS ====================
        // -------------------- BASS (+8) --------------------
        {{"M1 Organ House Bass", "Bass", "Elexerum", "Iconic 90s Korg M1 percussive house organ bass with woody knock and chorus"}, [](Patch& p) {
            p.polyphony = 8; p.master = 0.74f;
            setTable(p.osc[0], 8); p.osc[0].enabled = true; p.osc[0].position = 0.38f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 19); p.osc[1].enabled = true; p.osc[1].position = 0.14f; p.osc[1].pitch = 12.f; p.osc[1].randomPhase = 0.f; p.osc[1].level = 0.56f; p.osc[1].filter1 = 1.f;
            setSub(p.osc[4], 0, -12.f, 0.78f, false);
            p.filters[0] = {true, FilterMode::Low, 1, 0.40f, 0.24f, 0.18f, 1.f, 0.45f};
            p.env[0] = {0.001f, 0.f, 0.34f, 0.26f, 0.08f, 0.6f, 2.5f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.085f, 0.0f, 0.04f, 0.5f, 3.2f, 2.f};
            p.macros = {0.35f, 0.35f, 0.25f, 0.25f, 0.3f, 0.2f, 0.25f, 0.25f};
            p.macroNames = {"KNOCK", "ORGAN", "CHORUS", "DRIVE", "DECAY", "SUB", "PUNCH", "COMP"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.46f, false},
                {3, 0, 1, ModTarget::Level, 0.34f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {26, 0, 0, ModTarget::Position, 0.55f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 0, ModTarget::Decay, 0.55f, false},
                {30, 0, 4, ModTarget::Level, 0.40f, false},
                {31, 0, 1, ModTarget::Decay, 0.45f, false},
                {32, 0, 3, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.22f, 0.35f), makeChorus(0.42f, 0.36f, 0.24f), makeEQ(95.f, 3.f, 3200.f, 2.5f), makeComp(-16.f, 4.5f, 2.5f, 0.65f)};
        }},
        {{"Lately FM Funk Bass", "Bass", "Elexerum", "Legendary TX81Z 90s R&B / house FM bass with snappy slap-funk bite"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.035f; p.master = 0.74f;
            setTable(p.osc[0], 19); p.osc[0].enabled = true; p.osc[0].position = 0.22f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::FM, 1, 0.28f};
            setTable(p.osc[1], 0); p.osc[1].enabled = false; p.osc[1].position = 0.f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.85f;
            setSub(p.osc[4], 0, -12.f, 0.75f, true);
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.46f, 0.26f, 0.22f, 1.f, 0.45f};
            p.env[0] = {0.001f, 0.f, 0.42f, 0.32f, 0.08f, 0.6f, 2.4f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.14f, 0.06f, 0.06f, 0.6f, 3.0f, 2.f};
            p.macros = {0.4f, 0.35f, 0.3f, 0.25f, 0.25f, 0.2f, 0.2f, 0.25f};
            p.macroNames = {"FM BITE", "SLAP", "CUTOFF", "DRIVE", "DECAY", "SUB", "CHORUS", "COMP"};
            p.mods = {
                {3, 0, 0, ModTarget::Position, 0.52f, false},
                {3, 0, 0, ModTarget::Warp1, 0.34f, false},
                {3, 0, 0, ModTarget::Cutoff, 0.34f, false},
                {16, 0, 0, ModTarget::Position, 0.22f, false},
                {25, 0, 0, ModTarget::Warp1, 0.45f, false},
                {26, 0, 0, ModTarget::Position, 0.50f, false},
                {27, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 0, ModTarget::Decay, 0.50f, false},
                {30, 0, 4, ModTarget::Level, 0.40f, false},
                {31, 0, 3, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.20f, 0.38f), makeEQ(85.f, 3.5f, 2600.f, 3.f), makeComp(-16.f, 5.f, 3.f, 0.68f), makeChorus(0.55f, 0.28f, 0.18f)};
        }},
        {{"Daft Funky Talkbox Bass", "Bass", "Elexerum", "French Touch resonant talking electro-funk bass with serial Formant -> Ladder"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.055f; p.master = 0.72f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.62f; p.osc[0].unison = 2; p.osc[0].detune = 0.10f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Pulse, -1, 0.18f};
            setTable(p.osc[1], 6); p.osc[1].enabled = true; p.osc[1].position = 0.45f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.52f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Formant, 1, 0.18f, 0.62f, 0.45f, 0.85f, 0.f};
            p.filters[1] = {true, FilterMode::Ladder, 2, 0.68f, 0.25f, 0.25f, 1.f, 0.35f};
            p.serialFilters = true;
            p.env[0] = {0.003f, 0.f, 0.45f, 0.82f, 0.10f, 0.8f, 2.2f, 2.f};
            p.env[1] = {0.003f, 0.f, 0.22f, 0.15f, 0.10f, 0.8f, 2.6f, 2.f};
            p.macros = {0.4f, 0.35f, 0.3f, 0.3f, 0.35f, 0.25f, 0.3f, 0.15f};
            p.macroNames = {"VOWEL", "BITE", "PHASER", "DRIVE", "OTT", "TONE", "PWM", "ROOM"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.58f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.20f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.48f, false},
                {26, 0, 0, ModTarget::Resonance, 0.32f, false},
                {27, 0, 1, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 2, ModTarget::FxWet, 0.50f, false},
                {30, 0, 1, ModTarget::Cutoff, 0.35f, false},
                {31, 0, 0, ModTarget::Warp1, 0.55f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(2, 0.40f, 0.55f), makePhaser(0.65f, 0.55f, 0.52f, 0.34f), makeOTT(0.55f, 3.5f), makeReverb(0.85f, 0.72f, 0.14f)};
        }},
        {{"80s Synthwave Arp Bass", "Bass", "Elexerum", "Driving Blinding Lights / Outrun Juno-Prophet 16th-note analog bass"}, [](Patch& p) {
            p.polyphony = 8; p.master = 0.72f;
            setTable(p.osc[0], 26); p.osc[0].enabled = true; p.osc[0].position = 0.38f; p.osc[0].unison = 3; p.osc[0].detune = 0.16f; p.osc[0].randomPhase = 0.2f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 2); p.osc[1].enabled = true; p.osc[1].position = 0.35f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.62f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.26f, 0.36f, 0.28f, 1.f, 0.50f};
            p.env[0] = {0.002f, 0.f, 0.24f, 0.18f, 0.09f, 0.7f, 2.5f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.16f, 0.04f, 0.07f, 0.6f, 2.9f, 2.f};
            p.macros = {0.35f, 0.3f, 0.35f, 0.25f, 0.25f, 0.2f, 0.2f, 0.2f};
            p.macroNames = {"CUTOFF", "DECAY", "CHORUS", "DRIVE", "RESO", "SUB", "DETUNE", "DELAY"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.56f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.18f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.42f, false},
                {26, 0, 1, ModTarget::Decay, 0.55f, false},
                {27, 0, 1, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 0, ModTarget::Resonance, 0.40f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 0, ModTarget::Detune, 0.45f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(0, 0.22f, 0.42f), makeChorus(0.52f, 0.45f, 0.34f), makeEQ(90.f, 3.f, 4500.f, 2.f), makeDelay(0.25f, 0.375f, 0.26f, 0.16f, true, true, 0.42f)};
        }},
        {{"Slap Electric Bass", "Bass", "Elexerum", "Realistic thumb-slap electric bass guitar with velocity fret pop and punch"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.74f;
            setTable(p.osc[0], 21); p.osc[0].enabled = true; p.osc[0].position = 0.52f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Tube, -1, 0.18f};
            setTable(p.osc[1], 19); p.osc[1].enabled = true; p.osc[1].position = 0.65f; p.osc[1].randomPhase = 0.f; p.osc[1].level = 0.48f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.18f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.44f, 0.34f, 0.24f, 1.f, 0.55f};
            p.env[0] = {0.002f, 0.f, 0.65f, 0.24f, 0.10f, 0.6f, 2.4f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.09f, 0.02f, 0.05f, 0.5f, 3.2f, 2.f};
            p.macros = {0.4f, 0.35f, 0.3f, 0.25f, 0.3f, 0.25f, 0.35f, 0.15f};
            p.macroNames = {"SLAP", "FRET", "TONE", "AMP", "THUMB", "DECAY", "COMP", "ROOM"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.44f, false},
                {3, 0, 0, ModTarget::Position, 0.38f, false},
                {3, 0, 3, ModTarget::Level, 0.32f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.28f, false},
                {16, 0, 1, ModTarget::Level, 0.35f, false},
                {25, 0, 1, ModTarget::Level, 0.45f, false},
                {26, 0, 0, ModTarget::Position, 0.45f, false},
                {27, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 3, ModTarget::Level, 0.45f, false},
                {30, 0, 0, ModTarget::Decay, 0.50f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(0, 0.26f, 0.40f), makeEQ(110.f, 3.5f, 3400.f, 4.f), makeComp(-18.f, 6.f, 3.5f, 0.72f), makeReverb(0.75f, 0.65f, 0.12f)};
        }},
        {{"Upright Acoustic Bass", "Bass", "Elexerum", "Warm woody jazz & hip-hop double bass with resonant chamber body"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.76f;
            setTable(p.osc[0], 21); p.osc[0].enabled = true; p.osc[0].position = 0.14f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 17); p.osc[1].enabled = true; p.osc[1].position = 0.18f; p.osc[1].randomPhase = 0.f; p.osc[1].level = 0.58f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.16f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.34f, 0.18f, 0.14f, 1.f, 0.50f};
            p.filters[1] = {true, FilterMode::Peak, 1, 0.24f, 0.48f, 0.f, 0.45f, 0.2f};
            p.serialFilters = true;
            p.env[0] = {0.006f, 0.f, 0.85f, 0.08f, 0.22f, 0.8f, 2.3f, 2.2f};
            p.env[1] = {0.002f, 0.f, 0.075f, 0.0f, 0.04f, 0.6f, 3.0f, 2.f};
            p.macros = {0.35f, 0.35f, 0.25f, 0.25f, 0.3f, 0.25f, 0.3f, 0.2f};
            p.macroNames = {"WOOD", "PLUCK", "TONE", "FINGER", "DECAY", "WARMTH", "COMP", "ROOM"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {3, 0, 3, ModTarget::Level, 0.30f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.20f, false},
                {25, 0, 1, ModTarget::FilterMix, 0.55f, false},
                {26, 0, 0, ModTarget::Position, 0.45f, false},
                {27, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {28, 0, 3, ModTarget::Level, 0.40f, false},
                {29, 0, 0, ModTarget::Decay, 0.55f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeEQ(120.f, 3.5f, 2200.f, -3.5f), makeComp(-16.f, 3.5f, 2.f, 0.55f), makeReverb(1.15f, 0.72f, 0.20f, 0.52f, 0.008f)};
        }},
        {{"Phonk Cowbell Sub", "Bass", "Elexerum", "Aggressive Memphis drift phonk 808 with wavefold distortion and metallic grit"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.06f; p.master = 0.76f;
            setTable(p.osc[0], 17); p.osc[0].enabled = true; p.osc[0].position = 0.42f; p.osc[0].pitch = -12.f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.92f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Fold, -1, 0.22f};
            setTable(p.osc[1], 7); p.osc[1].enabled = true; p.osc[1].position = 0.24f; p.osc[1].pitch = 7.f; p.osc[1].level = 0.24f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.52f, 0.22f, 0.52f, 1.f, 0.25f};
            p.env[0] = {0.002f, 0.03f, 1.1f, 0.35f, 0.20f, 0.6f, 2.2f, 2.f};
            p.env[1] = {0.001f, 0.f, 0.045f, 0.0f, 0.02f, 0.5f, 3.4f, 2.f};
            p.macros = {0.45f, 0.35f, 0.45f, 0.25f, 0.25f, 0.3f, 0.3f, 0.2f};
            p.macroNames = {"CLIP", "FOLD", "PUNCH", "BELL", "TONE", "DECAY", "OTT", "WIDTH"};
            p.mods = {
                {3, 27, 0, ModTarget::Pitch, 22.f, false},
                {25, 0, 0, ModTarget::FxDrive, 0.60f, false},
                {26, 0, 0, ModTarget::Warp1, 0.55f, false},
                {28, 0, 1, ModTarget::Level, 0.50f, false},
                {29, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {30, 0, 0, ModTarget::Decay, 0.55f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWidth, 0.55f, false},
            };
            p.effects = {makeDist(2, 0.55f, 0.72f), makeOTT(0.45f, 3.5f), makeEQ(70.f, 4.5f, 3000.f, -2.5f), makeWidth(0.75f, 0.f, 1.f)};
        }},
        {{"Future Garage Donk", "Bass", "Elexerum", "Iconic resonant metallic FM donk bass with crisp percussive transient"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.74f;
            setTable(p.osc[0], 0); p.osc[0].enabled = true; p.osc[0].position = 0.0f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::FM, 1, 0.38f};
            setTable(p.osc[1], 3); p.osc[1].enabled = false; p.osc[1].position = 0.28f; p.osc[1].pitch = 19.f; p.osc[1].level = 0.85f;
            setSub(p.osc[4], 0, -12.f, 0.78f, true);
            p.filters[0] = {true, FilterMode::Low, 2, 0.42f, 0.32f, 0.24f, 1.f, 0.45f};
            p.env[0] = {0.001f, 0.f, 0.28f, 0.08f, 0.09f, 0.6f, 2.7f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.095f, 0.0f, 0.05f, 0.5f, 3.2f, 2.f};
            p.macros = {0.4f, 0.35f, 0.3f, 0.35f, 0.25f, 0.25f, 0.25f, 0.2f};
            p.macroNames = {"DONK", "TONE", "DRIVE", "OTT", "DECAY", "SUB", "CHORUS", "ROOM"};
            p.mods = {
                {3, 0, 0, ModTarget::Warp1, 0.48f, false},
                {3, 0, 0, ModTarget::Cutoff, 0.45f, false},
                {25, 0, 0, ModTarget::Warp1, 0.45f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {27, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {28, 0, 1, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Decay, 0.50f, false},
                {30, 0, 4, ModTarget::Level, 0.40f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(0, 0.30f, 0.48f), makeOTT(0.55f, 3.5f), makeChorus(0.5f, 0.35f, 0.22f), makeReverb(1.2f, 0.80f, 0.16f)};
        }},

        // -------------------- LEAD (+8) --------------------
        {{"80s Van Halen Jump Lead", "Lead", "Elexerum", "Iconic OB-Xa anthemic arena-rock detuned saw lead with lush 80s chorus"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 26); p.osc[0].enabled = true; p.osc[0].position = 0.68f; p.osc[0].unison = 5; p.osc[0].detune = 0.24f; p.osc[0].width = 0.9f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.52f; p.osc[1].pitch = 0.07f; p.osc[1].unison = 3; p.osc[1].detune = 0.18f; p.osc[1].level = 0.62f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.72f, 0.24f, 0.22f, 1.f, 0.50f};
            p.env[0] = {0.006f, 0.f, 0.8f, 0.88f, 0.28f, 0.9f, 2.f, 2.f};
            p.env[1] = {0.004f, 0.f, 0.18f, 0.35f, 0.15f, 0.8f, 2.4f, 2.f};
            p.macros = {0.35f, 0.35f, 0.35f, 0.25f, 0.25f, 0.2f, 0.25f, 0.3f};
            p.macroNames = {"BRIGHT", "DETUNE", "CHORUS", "DRIVE", "RESO", "PUNCH", "WAVE", "ARENA"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.25f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {26, 0, 0, ModTarget::Detune, 0.40f, false},
                {27, 0, 1, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.50f, false},
                {29, 0, 0, ModTarget::Resonance, 0.35f, false},
                {30, 0, 1, ModTarget::Decay, 0.45f, false},
                {31, 0, 0, ModTarget::Position, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(0, 0.22f, 0.35f), makeChorus(0.48f, 0.45f, 0.40f), makeEQ(160.f, 2.5f, 6500.f, 3.f), makeReverb(2.6f, 0.90f, 0.28f)};
        }},
        {{"G-Funk West Coast Whistle", "Lead", "Elexerum", "Iconic 90s West Coast hip-hop high portamento sine whine with vibrato"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.14f; p.master = 0.72f;
            setTable(p.osc[0], 0); p.osc[0].enabled = true; p.osc[0].position = 0.02f; p.osc[0].pitch = 12.f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 0); p.osc[1].enabled = true; p.osc[1].position = 0.20f; p.osc[1].pitch = 12.04f; p.osc[1].level = 0.32f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.76f, 0.28f, 0.15f, 1.f, 0.65f};
            p.env[0] = {0.015f, 0.f, 0.5f, 0.92f, 0.16f, 1.f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.8f; p.lfos[0].delay = 0.20f; p.lfos[0].rise = 0.38f;
            p.macros = {0.35f, 0.25f, 0.3f, 0.25f, 0.2f, 0.25f, 0.25f, 0.25f};
            p.macroNames = {"VIBRATO", "WARMTH", "CHORUS", "DELAY", "VIB RT", "TONE", "DRIVE", "SPACE"};
            p.mods = {
                {6, 25, 0, ModTarget::Tuning, 0.45f, true},
                {6, 1, 0, ModTarget::Tuning, 0.75f, true},
                {26, 0, 1, ModTarget::Level, 0.50f, false},
                {27, 0, 0, ModTarget::FxWet, 0.50f, false},
                {28, 0, 1, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::LfoRate, 0.45f, false},
                {30, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {31, 0, 0, ModTarget::Drive, 0.45f, false},
                {32, 0, 2, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeChorus(0.4f, 0.32f, 0.25f), makeDelay(0.25f, 0.375f, 0.30f, 0.22f, true, true, 0.45f), makeReverb(1.9f, 0.82f, 0.22f)};
        }},
        {{"Hard Sync Classic Rock", "Lead", "Elexerum", "Prophet-5 tearing swept hard-sync mono solo lead with warm tube drive"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.065f; p.master = 0.72f;
            setTable(p.osc[0], 16); p.osc[0].enabled = true; p.osc[0].position = 0.28f; p.osc[0].unison = 2; p.osc[0].detune = 0.12f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Sync, -1, 0.32f};
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.65f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.48f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.72f, 0.34f, 0.38f, 1.f, 0.50f};
            p.env[0] = {0.004f, 0.f, 0.65f, 0.86f, 0.18f, 0.9f, 2.f, 2.f};
            p.env[1] = {0.008f, 0.f, 0.38f, 0.15f, 0.18f, 0.8f, 2.4f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.5f; p.lfos[0].delay = 0.28f; p.lfos[0].rise = 0.40f;
            p.macros = {0.4f, 0.35f, 0.35f, 0.3f, 0.3f, 0.25f, 0.25f, 0.25f};
            p.macroNames = {"SYNC", "DRIVE", "VIBRATO", "CUTOFF", "SUB", "DECAY", "DELAY", "HALL"};
            p.mods = {
                {3, 0, 0, ModTarget::Warp1, 0.52f, false},
                {3, 0, 0, ModTarget::Position, 0.48f, false},
                {6, 27, 0, ModTarget::Tuning, 0.45f, true},
                {6, 1, 0, ModTarget::Tuning, 0.65f, true},
                {25, 0, 0, ModTarget::Warp1, 0.50f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {29, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 1, ModTarget::Decay, 0.50f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.36f, 0.55f), makeDelay(0.375f, 0.5f, 0.36f, 0.26f, true, true, 0.35f), makeReverb(2.4f, 0.86f, 0.24f)};
        }},
        {{"EDM Festival Big Room", "Lead", "Elexerum", "Mainstage euphoric 3-oscillator layered supersaw with pitch punch and OTT"}, [](Patch& p) {
            p.polyphony = 12; p.glide = 0.045f; p.master = 0.68f;
            setTable(p.osc[0], 12); p.osc[0].enabled = true; p.osc[0].position = 0.72f; p.osc[0].unison = 9; p.osc[0].detune = 0.36f; p.osc[0].width = 1.f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.80f; p.osc[1].pitch = 12.f; p.osc[1].unison = 5; p.osc[1].detune = 0.30f; p.osc[1].level = 0.54f; p.osc[1].filter1 = 1.f;
            setTable(p.osc[2], 2); p.osc[2].enabled = true; p.osc[2].position = 0.45f; p.osc[2].pitch = -12.f; p.osc[2].level = 0.36f; p.osc[2].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].level = 0.18f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.82f, 0.20f, 0.24f, 1.f, 0.45f};
            p.env[0] = {0.003f, 0.f, 0.48f, 0.84f, 0.26f, 0.8f, 2.f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.055f, 0.0f, 0.04f, 0.5f, 3.2f, 2.f};
            p.macros = {0.4f, 0.35f, 0.45f, 0.35f, 0.3f, 0.2f, 0.3f, 0.35f};
            p.macroNames = {"DETUNE", "PUNCH", "OTT", "BRIGHT", "OCTAVE", "NOISE", "DELAY", "HALL"};
            p.mods = {
                {3, 26, 0, ModTarget::Pitch, 2.5f, false},
                {25, 0, 0, ModTarget::Detune, 0.40f, false},
                {25, 0, 1, ModTarget::Detune, 0.40f, false},
                {27, 0, 1, ModTarget::FxWet, 0.45f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {29, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 3, ModTarget::Level, 0.45f, false},
                {31, 0, 3, ModTarget::FxWet, 0.50f, false},
                {32, 0, 4, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(0, 0.28f, 0.42f), makeOTT(0.62f, 4.f), makeEQ(180.f, -3.5f, 7200.f, 3.5f), makeDelay(0.375f, 0.5f, 0.38f, 0.26f, true, true), makeReverb(4.2f, 0.96f, 0.34f)};
        }},
        {{"Hyperpop Glitch Lead", "Lead", "Elexerum", "Hyper-bright wavefolded & ring-modded digital pop lead with step motion"}, [](Patch& p) {
            p.polyphony = 8; p.glide = 0.035f; p.master = 0.70f;
            setTable(p.osc[0], 11); p.osc[0].enabled = true; p.osc[0].position = 0.35f; p.osc[0].unison = 5; p.osc[0].detune = 0.28f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Fold, -1, 0.28f};
            setTable(p.osc[1], 28); p.osc[1].enabled = true; p.osc[1].position = 0.55f; p.osc[1].pitch = 12.f; p.osc[1].unison = 3; p.osc[1].detune = 0.22f; p.osc[1].level = 0.46f; p.osc[1].filter1 = 1.f;
            p.osc[1].warps[0] = {Warp::Ring, 0, 0.24f};
            p.filters[0] = {true, FilterMode::High, 1, 0.24f, 0.22f, 0.15f, 1.f, 0.2f};
            p.filters[1] = {true, FilterMode::Peak, 1, 0.72f, 0.42f, 0.18f, 0.75f, 0.35f};
            p.serialFilters = true;
            p.env[0] = {0.002f, 0.f, 0.38f, 0.78f, 0.16f, 0.8f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 6); p.lfos[0].rate = 4.f; p.lfos[0].synced = true;
            p.macros = {0.35f, 0.3f, 0.3f, 0.4f, 0.45f, 0.3f, 0.3f, 0.25f};
            p.macroNames = {"FOLD", "CRUSH", "RING", "HYPER", "OTT", "GLITCH", "DELAY", "SPACE"};
            p.mods = {
                {6, 30, 0, ModTarget::Position, 0.50f, false},
                {25, 0, 0, ModTarget::Warp1, 0.55f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {27, 0, 1, ModTarget::Warp1, 0.55f, false},
                {28, 0, 1, ModTarget::FxWet, 0.50f, false},
                {29, 0, 2, ModTarget::FxWet, 0.45f, false},
                {31, 0, 3, ModTarget::FxWet, 0.50f, false},
                {32, 0, 4, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(1, 0.26f, 0.36f), makeHyper(0.52f, 0.65f, 0.45f), makeOTT(0.68f, 4.5f), makeDelay(0.1875f, 0.25f, 0.38f, 0.28f, true, true), makeReverb(2.2f, 0.94f, 0.22f)};
        }},
        {{"Trance Acid Screamer", "Lead", "Elexerum", "Classic 90s/2000s biting resonant Ladder 24 trance riff lead with ping-pong"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.045f; p.master = 0.72f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.78f; p.osc[0].unison = 5; p.osc[0].detune = 0.22f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 6); p.osc[1].enabled = true; p.osc[1].position = 0.62f; p.osc[1].unison = 3; p.osc[1].detune = 0.16f; p.osc[1].level = 0.60f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.46f, 0.58f, 0.42f, 1.f, 0.55f};
            p.env[0] = {0.002f, 0.f, 0.32f, 0.72f, 0.14f, 0.7f, 2.3f, 2.f};
            p.env[1] = {0.001f, 0.f, 0.18f, 0.10f, 0.09f, 0.6f, 2.8f, 2.f};
            p.macros = {0.4f, 0.45f, 0.35f, 0.35f, 0.3f, 0.25f, 0.35f, 0.3f};
            p.macroNames = {"CUTOFF", "RESO", "DRIVE", "OTT", "ACID", "DECAY", "DELAY", "HALL"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.46f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {26, 0, 0, ModTarget::Resonance, 0.35f, false},
                {27, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {28, 0, 1, ModTarget::FxWet, 0.50f, false},
                {29, 0, 1, ModTarget::Position, 0.55f, false},
                {30, 0, 1, ModTarget::Decay, 0.50f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(2, 0.42f, 0.56f), makeOTT(0.48f, 3.f), makeDelay(0.375f, 0.25f, 0.44f, 0.34f, true, true, 0.28f), makeReverb(3.4f, 0.92f, 0.28f)};
        }},
        {{"Expressive Synth Sax", "Lead", "Elexerum", "Soulful 80s saxophone / EWI solo lead with breath chiff and delayed vibrato"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.055f; p.master = 0.74f;
            setTable(p.osc[0], 23); p.osc[0].enabled = true; p.osc[0].position = 0.62f; p.osc[0].unison = 2; p.osc[0].detune = 0.06f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Tube, -1, 0.18f};
            setTable(p.osc[1], 15); p.osc[1].enabled = true; p.osc[1].position = 0.28f; p.osc[1].level = 0.36f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.15f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.48f, 0.24f, 0.22f, 1.f, 0.62f};
            p.env[0] = {0.038f, 0.f, 0.65f, 0.86f, 0.16f, 1.2f, 2.f, 2.f};
            p.env[1] = {0.045f, 0.f, 0.42f, 0.45f, 0.14f, 1.2f, 2.2f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.2f; p.lfos[0].delay = 0.30f; p.lfos[0].rise = 0.45f;
            p.macros = {0.35f, 0.4f, 0.3f, 0.25f, 0.3f, 0.25f, 0.25f, 0.35f};
            p.macroNames = {"VIBRATO", "REED", "GROWL", "BREATH", "TONE", "CHORUS", "DELAY", "HALL"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {3, 0, 0, ModTarget::Position, 0.28f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.24f, false},
                {6, 25, 0, ModTarget::Tuning, 0.42f, true},
                {6, 1, 0, ModTarget::Tuning, 0.65f, true},
                {26, 0, 0, ModTarget::Position, 0.50f, false},
                {27, 0, 0, ModTarget::Warp1, 0.55f, false},
                {28, 0, 3, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {30, 0, 1, ModTarget::FxWet, 0.50f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeEQ(240.f, 2.f, 3800.f, 2.5f), makeChorus(0.32f, 0.26f, 0.18f), makeDelay(0.375f, 0.5f, 0.28f, 0.20f, true, true, 0.45f), makeReverb(2.8f, 0.88f, 0.34f, 0.38f, 0.016f)};
        }},
        {{"Celtic Breath Flute", "Lead", "Elexerum", "Expressive wooden flute / panpipe solo with overblown air-jet chiff"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.05f; p.master = 0.74f;
            setTable(p.osc[0], 22); p.osc[0].enabled = true; p.osc[0].position = 0.24f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 0); p.osc[1].enabled = true; p.osc[1].position = 0.f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.18f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].tracking = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.22f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.62f, 0.16f, 0.06f, 1.f, 0.70f};
            p.env[0] = {0.055f, 0.f, 0.7f, 0.88f, 0.22f, 1.2f, 2.f, 2.2f};
            p.env[1] = {0.015f, 0.f, 0.12f, 0.18f, 0.08f, 0.8f, 2.6f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.4f; p.lfos[0].delay = 0.28f; p.lfos[0].rise = 0.45f;
            p.macros = {0.35f, 0.35f, 0.3f, 0.3f, 0.25f, 0.2f, 0.25f, 0.4f};
            p.macroNames = {"VIBRATO", "BREATH", "OVERBLW", "TONE", "ATTACK", "OCTAVE", "ECHO", "CANYON"};
            p.mods = {
                {3, 0, 3, ModTarget::Level, 0.36f, false},
                {3, 0, 0, ModTarget::Position, 0.32f, false},
                {16, 0, 0, ModTarget::Position, 0.25f, false},
                {6, 25, 0, ModTarget::Tuning, 0.35f, true},
                {6, 25, 0, ModTarget::Amp, 0.18f, true},
                {6, 1, 0, ModTarget::Tuning, 0.55f, true},
                {26, 0, 3, ModTarget::Level, 0.45f, false},
                {27, 0, 0, ModTarget::Position, 0.55f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {29, 0, 0, ModTarget::Attack, 0.45f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeEQ(300.f, -2.5f, 6500.f, 2.f), makeDelay(0.375f, 0.5f, 0.34f, 0.24f, true, true, 0.42f), makeReverb(3.8f, 0.94f, 0.38f, 0.36f, 0.020f)};
        }},

        // -------------------- KEYS (+8) --------------------
        {{"DX7 80s Ballad EP", "Keys", "Elexerum", "Iconic 1983 Yamaha DX7 E.PIANO 1 crystalline tine & warm stereo chorus"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.72f;
            setTable(p.osc[0], 18); p.osc[0].enabled = true; p.osc[0].position = 0.14f; p.osc[0].unison = 2; p.osc[0].detune = 0.08f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 18); p.osc[1].enabled = true; p.osc[1].position = 0.78f; p.osc[1].pitch = 0.05f; p.osc[1].level = 0.32f; p.osc[1].filter1 = 1.f;
            setTable(p.osc[2], 0); p.osc[2].enabled = true; p.osc[2].position = 0.f; p.osc[2].level = 0.38f; p.osc[2].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.76f, 0.12f, 0.08f, 1.f, 0.50f};
            p.env[0] = {0.002f, 0.f, 2.6f, 0.18f, 0.55f, 0.7f, 2.4f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.22f, 0.02f, 0.14f, 0.6f, 3.2f, 2.f};
            p.macros = {0.4f, 0.45f, 0.35f, 0.3f, 0.25f, 0.2f, 0.25f, 0.3f};
            p.macroNames = {"TINE", "CHORUS", "HALL", "BRIGHT", "BELL", "DETUNE", "ECHO", "DECAY"};
            p.mods = {
                {3, 0, 0, ModTarget::Position, 0.55f, false},
                {3, 0, 1, ModTarget::Level, 0.38f, false},
                {16, 0, 0, ModTarget::Position, 0.22f, false},
                {25, 0, 0, ModTarget::Position, 0.45f, false},
                {26, 0, 0, ModTarget::FxWet, 0.55f, false},
                {27, 0, 3, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.28f, false},
                {29, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 0, ModTarget::Detune, 0.35f, false},
                {31, 0, 2, ModTarget::FxWet, 0.45f, false},
                {32, 0, 0, ModTarget::Decay, 0.55f, false},
            };
            p.effects = {makeChorus(0.45f, 0.48f, 0.44f), makeEQ(160.f, 2.f, 6800.f, 3.f), makeDelay(0.375f, 0.5f, 0.30f, 0.16f, true, true, 0.35f), makeReverb(3.4f, 0.94f, 0.32f, 0.30f, 0.015f)};
        }},
        {{"Concert Grand Piano", "Keys", "Elexerum", "Expressive acoustic grand piano with velocity hammer brightness and hall"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.74f;
            setTable(p.osc[0], 24); p.osc[0].enabled = true; p.osc[0].position = 0.16f; p.osc[0].unison = 3; p.osc[0].detune = 0.06f; p.osc[0].blend = 0.85f; p.osc[0].width = 0.55f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 24); p.osc[1].enabled = true; p.osc[1].position = 0.65f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.22f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.12f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.44f, 0.12f, 0.10f, 1.f, 0.68f};
            p.env[0] = {0.002f, 0.f, 3.2f, 0.04f, 0.45f, 0.6f, 2.5f, 2.4f};
            p.env[1] = {0.001f, 0.f, 0.35f, 0.02f, 0.18f, 0.6f, 3.0f, 2.f};
            p.env[2] = {0.001f, 0.f, 0.04f, 0.0f, 0.03f, 0.5f, 3.5f, 2.f};
            p.macros = {0.35f, 0.35f, 0.3f, 0.25f, 0.2f, 0.25f, 0.2f, 0.3f};
            p.macroNames = {"LID", "HALL", "HAMMER", "WARMTH", "UNISON", "DECAY", "AIR", "COMP"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {3, 0, 0, ModTarget::Position, 0.46f, false},
                {4, 0, 3, ModTarget::Level, 0.32f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.28f, false},
                {16, 0, 0, ModTarget::Position, 0.32f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.34f, false},
                {26, 0, 2, ModTarget::FxWet, 0.55f, false},
                {27, 0, 3, ModTarget::Level, 0.40f, false},
                {28, 0, 0, ModTarget::Drive, 0.45f, false},
                {29, 0, 0, ModTarget::Detune, 0.35f, false},
                {30, 0, 0, ModTarget::Decay, 0.55f, false},
                {31, 0, 1, ModTarget::Level, 0.45f, false},
                {32, 0, 1, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeEQ(140.f, 2.f, 5200.f, 2.5f), makeComp(-18.f, 3.f, 2.f, 0.45f), makeReverb(3.2f, 0.92f, 0.32f, 0.42f, 0.018f)};
        }},
        {{"Hammond B3 Rotary Organ", "Keys", "Elexerum", "Classic gospel / rock tonewheel B3 organ with tube grit and Leslie rotary"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.72f;
            setTable(p.osc[0], 8); p.osc[0].enabled = true; p.osc[0].position = 0.62f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 8); p.osc[1].enabled = true; p.osc[1].position = 0.25f; p.osc[1].pitch = 19.f; p.osc[1].level = 0.34f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.72f, 0.16f, 0.34f, 1.f, 0.30f};
            p.env[0] = {0.003f, 0.f, 0.2f, 0.96f, 0.06f, 0.8f, 2.f, 2.f};
            p.env[1] = {0.001f, 0.f, 0.032f, 0.0f, 0.02f, 0.5f, 3.5f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 1.1f; p.lfos[0].free = true;
            p.macros = {0.25f, 0.35f, 0.45f, 0.35f, 0.3f, 0.25f, 0.3f, 0.25f};
            p.macroNames = {"ROTARY", "DRIVE", "DRAWBAR", "PERC 3RD", "CLICK", "TONE", "CHORUS", "ROOM"};
            p.mods = {
                {4, 0, 3, ModTarget::Level, 0.20f, false},
                {3, 0, 3, ModTarget::Level, 0.35f, false},
                {3, 0, 1, ModTarget::Level, 0.35f, false},
                {6, 0, 0, ModTarget::Pan, 0.35f, true},
                {25, 0, 0, ModTarget::LfoRate, 0.58f, false},
                {25, 0, 1, ModTarget::FxRate, 0.65f, false},
                {25, 0, 2, ModTarget::FxRate, 0.60f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.60f, false},
                {27, 0, 0, ModTarget::Position, 0.55f, false},
                {28, 0, 1, ModTarget::Level, 0.48f, false},
                {29, 0, 3, ModTarget::Level, 0.45f, false},
                {30, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {31, 0, 2, ModTarget::FxWet, 0.55f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(0, 0.34f, 0.52f), makePhaser(1.1f, 0.42f, 0.56f, 0.34f), makeChorus(1.2f, 0.48f, 0.38f), makeReverb(2.2f, 0.86f, 0.24f)};
        }},
        {{"Wurlitzer Soul Reed", "Keys", "Elexerum", "Warm 70s barking electric reed piano with tube crunch and amp tremolo"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.74f;
            setTable(p.osc[0], 18); p.osc[0].enabled = true; p.osc[0].position = 0.26f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Tube, -1, 0.24f};
            setTable(p.osc[1], 0); p.osc[1].enabled = true; p.osc[1].position = 1.0f; p.osc[1].level = 0.44f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.54f, 0.18f, 0.32f, 1.f, 0.50f};
            p.env[0] = {0.003f, 0.f, 1.65f, 0.16f, 0.26f, 0.8f, 2.3f, 2.2f};
            p.env[1] = {0.002f, 0.f, 0.18f, 0.04f, 0.10f, 0.7f, 2.8f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.0f; p.lfos[0].free = true;
            p.macros = {0.35f, 0.4f, 0.3f, 0.25f, 0.25f, 0.25f, 0.2f, 0.25f};
            p.macroNames = {"BARK", "TREMOLO", "TREM RT", "WARMTH", "REED", "CHORUS", "DECAY", "ROOM"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {16, 0, 0, ModTarget::Drive, 0.42f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.22f, false},
                {6, 26, 0, ModTarget::Amp, 0.48f, true},
                {25, 0, 0, ModTarget::FxDrive, 0.60f, false},
                {27, 0, 0, ModTarget::LfoRate, 0.55f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {29, 0, 0, ModTarget::Position, 0.45f, false},
                {30, 0, 1, ModTarget::FxWet, 0.50f, false},
                {31, 0, 0, ModTarget::Decay, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.28f, 0.46f), makeChorus(0.4f, 0.32f, 0.22f), makeEQ(220.f, 2.5f, 4200.f, -2.f), makeReverb(1.8f, 0.80f, 0.24f)};
        }},
        {{"Gothic Pipe Organ", "Keys", "Elexerum", "Majestic cathedral baroque pipe organ with octave stops and huge stone hall"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 8); p.osc[0].enabled = true; p.osc[0].position = 0.82f; p.osc[0].unison = 3; p.osc[0].detune = 0.08f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 8); p.osc[1].enabled = true; p.osc[1].position = 0.55f; p.osc[1].pitch = 12.f; p.osc[1].unison = 2; p.osc[1].detune = 0.08f; p.osc[1].level = 0.52f; p.osc[1].filter1 = 1.f;
            setTable(p.osc[2], 15); p.osc[2].enabled = true; p.osc[2].position = 0.40f; p.osc[2].pitch = -12.f; p.osc[2].level = 0.56f; p.osc[2].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.78f, 0.14f, 0.12f, 1.f, 0.35f};
            p.env[0] = {0.045f, 0.f, 0.4f, 0.96f, 0.24f, 1.1f, 2.f, 2.f};
            p.macros = {0.5f, 0.4f, 0.35f, 0.4f, 0.2f, 0.35f, 0.25f, 0.3f};
            p.macroNames = {"STOPS", "PEDAL", "MIXTURE", "CATHDRL", "AIR", "TONE", "CHORUS", "TAIL"};
            p.mods = {
                {25, 0, 0, ModTarget::Position, 0.55f, false},
                {26, 0, 2, ModTarget::Level, 0.45f, false},
                {27, 0, 1, ModTarget::Level, 0.48f, false},
                {28, 0, 2, ModTarget::FxWet, 0.50f, false},
                {29, 0, 3, ModTarget::Level, 0.45f, false},
                {30, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxTime, 0.55f, false},
            };
            p.effects = {makeChorus(0.24f, 0.30f, 0.22f), makeEQ(110.f, 3.f, 6000.f, 2.5f), makeReverb(6.8f, 1.f, 0.52f, 0.32f, 0.028f)};
        }},
        {{"Funk Clavinet D6", "Keys", "Elexerum", "Stevie Wonder Superstition-style snappy electric clavinet with auto-wah"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.74f;
            setTable(p.osc[0], 2); p.osc[0].enabled = true; p.osc[0].position = 0.78f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 21); p.osc[1].enabled = true; p.osc[1].position = 0.82f; p.osc[1].randomPhase = 0.f; p.osc[1].level = 0.56f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Band, 1, 0.42f, 0.48f, 0.30f, 0.72f, 0.50f};
            p.env[0] = {0.001f, 0.f, 0.58f, 0.06f, 0.09f, 0.6f, 2.6f, 2.4f};
            p.env[1] = {0.001f, 0.f, 0.16f, 0.02f, 0.06f, 0.5f, 3.0f, 2.f};
            p.macros = {0.45f, 0.35f, 0.35f, 0.3f, 0.3f, 0.25f, 0.3f, 0.2f};
            p.macroNames = {"AUTOWAH", "PHASER", "AMP", "BITE", "RESO", "DECAY", "COMP", "ROOM"};
            p.mods = {
                {3, 25, 0, ModTarget::Cutoff, 0.48f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.24f, false},
                {26, 0, 1, ModTarget::FxWet, 0.55f, false},
                {27, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {28, 0, 0, ModTarget::Position, 0.35f, false},
                {29, 0, 0, ModTarget::Resonance, 0.38f, false},
                {30, 0, 0, ModTarget::Decay, 0.50f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(0, 0.30f, 0.45f), makePhaser(0.55f, 0.58f, 0.54f, 0.38f), makeComp(-18.f, 5.f, 3.f, 0.62f), makeReverb(1.2f, 0.78f, 0.16f)};
        }},
        {{"Juno-106 Poly Keys", "Keys", "Elexerum", "Classic 1984 Roland Juno-106 warm analog chords with signature stereo chorus"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.72f;
            setTable(p.osc[0], 26); p.osc[0].enabled = true; p.osc[0].position = 0.42f; p.osc[0].unison = 2; p.osc[0].detune = 0.10f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setSub(p.osc[4], 3, -12.f, 0.48f, false);
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.42f, 0.26f, 0.16f, 1.f, 0.55f};
            p.env[0] = {0.008f, 0.f, 0.95f, 0.55f, 0.42f, 1.f, 2.2f, 2.2f};
            p.env[1] = {0.006f, 0.f, 0.52f, 0.18f, 0.30f, 1.f, 2.4f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.55f;
            p.macros = {0.35f, 0.5f, 0.35f, 0.3f, 0.25f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"CUTOFF", "CHORUS", "PWM", "SUB", "RESO", "DECAY", "DELAY", "HALL"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.34f, false},
                {6, 0, 0, ModTarget::Position, 0.28f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {26, 0, 0, ModTarget::FxWet, 0.55f, false},
                {27, 0, 0, ModTarget::Position, 0.50f, false},
                {28, 0, 4, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::Resonance, 0.40f, false},
                {30, 0, 1, ModTarget::Decay, 0.55f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeChorus(0.52f, 0.62f, 0.52f), makeEQ(150.f, 2.f, 5500.f, 1.5f), makeDelay(0.375f, 0.5f, 0.34f, 0.20f, true, true, 0.42f), makeReverb(3.2f, 0.92f, 0.28f)};
        }},
        {{"Parisian Accordion", "Keys", "Elexerum", "Expressive musette accordion / bandoneon with detuned twin reeds and bellows"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.72f;
            setTable(p.osc[0], 23); p.osc[0].enabled = true; p.osc[0].position = 0.72f; p.osc[0].unison = 3; p.osc[0].detune = 0.16f; p.osc[0].width = 0.65f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 23); p.osc[1].enabled = true; p.osc[1].position = 0.45f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.10f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.64f, 0.22f, 0.16f, 1.f, 0.55f};
            p.filters[1] = {true, FilterMode::Peak, 1, 0.48f, 0.36f, 0.f, 0.42f, 0.25f};
            p.serialFilters = true;
            p.env[0] = {0.032f, 0.f, 0.6f, 0.90f, 0.14f, 1.2f, 2.f, 2.f};
            p.env[1] = {0.055f, 0.f, 0.45f, 0.60f, 0.14f, 1.2f, 2.f, 2.f};
            p.macros = {0.35f, 0.4f, 0.3f, 0.3f, 0.25f, 0.2f, 0.25f, 0.3f};
            p.macroNames = {"MUSETTE", "REED", "BELLOWS", "BASS", "TONE", "AIR", "CHORUS", "CAFE"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.24f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.20f, false},
                {25, 0, 0, ModTarget::Detune, 0.45f, false},
                {26, 0, 0, ModTarget::Position, 0.50f, false},
                {27, 0, 0, ModTarget::Attack, 0.50f, false},
                {28, 0, 1, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {30, 0, 3, ModTarget::Level, 0.40f, false},
                {31, 0, 0, ModTarget::FxWet, 0.45f, false},
                {32, 0, 2, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeChorus(0.35f, 0.28f, 0.22f), makeEQ(260.f, 2.5f, 3800.f, 2.f), makeReverb(2.0f, 0.85f, 0.28f, 0.42f, 0.012f)};
        }},

        // -------------------- PLUCK (+7) --------------------
        {{"Deadmau5 Progressive Pluck", "Pluck", "Elexerum", "Iconic Strobe / progressive house warm analog saw chord pluck with Ladder 24"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.70f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.56f; p.osc[0].unison = 7; p.osc[0].detune = 0.24f; p.osc[0].width = 0.92f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 26); p.osc[1].enabled = true; p.osc[1].position = 0.44f; p.osc[1].unison = 5; p.osc[1].detune = 0.20f; p.osc[1].level = 0.54f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.24f, 0.30f, 0.22f, 1.f, 0.45f};
            p.env[0] = {0.002f, 0.f, 0.46f, 0.06f, 0.32f, 0.7f, 2.6f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.28f, 0.02f, 0.20f, 0.7f, 2.8f, 2.f};
            p.macros = {0.35f, 0.35f, 0.35f, 0.35f, 0.25f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"OPEN", "DECAY", "DELAY", "HALL", "DETUNE", "RESO", "DRIVE", "OTT"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.56f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.18f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.46f, false},
                {26, 0, 1, ModTarget::Decay, 0.60f, false},
                {27, 0, 2, ModTarget::FxWet, 0.55f, false},
                {28, 0, 3, ModTarget::FxWet, 0.55f, false},
                {29, 0, 0, ModTarget::Detune, 0.45f, false},
                {30, 0, 0, ModTarget::Resonance, 0.40f, false},
                {31, 0, 0, ModTarget::Drive, 0.48f, false},
                {32, 0, 0, ModTarget::FxWet, 0.48f, false},
            };
            p.effects = {makeOTT(0.32f, 2.5f), makeEQ(150.f, -2.f, 6500.f, 2.5f), makeDelay(0.375f, 0.5f, 0.44f, 0.34f, true, true, 0.35f), makeReverb(4.2f, 0.96f, 0.34f, 0.34f, 0.018f)};
        }},
        {{"Kygo Tropical Marimba", "Pluck", "Elexerum", "Iconic Tropical House & Pop woody mallet marimba pluck with stereo ping-pong"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.74f;
            setTable(p.osc[0], 29); p.osc[0].enabled = true; p.osc[0].position = 0.14f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 3); p.osc[1].enabled = true; p.osc[1].position = 0.18f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.32f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.18f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.54f, 0.18f, 0.10f, 1.f, 0.55f};
            p.env[0] = {0.001f, 0.f, 0.38f, 0.0f, 0.24f, 0.6f, 2.9f, 2.5f};
            p.env[1] = {0.001f, 0.f, 0.095f, 0.0f, 0.07f, 0.5f, 3.4f, 2.f};
            p.macros = {0.3f, 0.35f, 0.35f, 0.3f, 0.25f, 0.25f, 0.25f, 0.25f};
            p.macroNames = {"MALLET", "BRIGHT", "DELAY", "SPACE", "STEEL", "DECAY", "CHORUS", "COMP"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {3, 0, 3, ModTarget::Level, 0.35f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.22f, false},
                {25, 0, 3, ModTarget::Level, 0.42f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.34f, false},
                {27, 0, 2, ModTarget::FxWet, 0.50f, false},
                {28, 0, 3, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Position, 0.65f, false},
                {30, 0, 0, ModTarget::Decay, 0.50f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 1, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeChorus(0.45f, 0.30f, 0.20f), makeComp(-18.f, 4.f, 2.5f, 0.55f), makeDelay(0.375f, 0.25f, 0.36f, 0.28f, true, true, 0.30f), makeReverb(2.6f, 0.90f, 0.26f)};
        }},
        {{"Nylon Acoustic Guitar", "Pluck", "Elexerum", "Warm fingerstyle classical Spanish guitar with wooden body resonance"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.74f;
            setTable(p.osc[0], 21); p.osc[0].enabled = true; p.osc[0].position = 0.20f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 21); p.osc[1].enabled = true; p.osc[1].position = 0.68f; p.osc[1].level = 0.30f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.42f, 0.16f, 0.08f, 1.f, 0.65f};
            p.filters[1] = {true, FilterMode::Peak, 1, 0.32f, 0.42f, 0.f, 0.38f, 0.15f};
            p.serialFilters = true;
            p.env[0] = {0.003f, 0.f, 1.45f, 0.0f, 0.36f, 0.7f, 2.6f, 2.4f};
            p.env[1] = {0.001f, 0.f, 0.24f, 0.0f, 0.14f, 0.6f, 3.0f, 2.f};
            p.env[2] = {0.001f, 0.f, 0.032f, 0.0f, 0.02f, 0.5f, 3.5f, 2.f};
            p.macros = {0.35f, 0.35f, 0.3f, 0.35f, 0.25f, 0.25f, 0.25f, 0.25f};
            p.macroNames = {"PICK", "NYLON", "BODY", "ROOM", "TONE", "DECAY", "CHORUS", "ECHO"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.40f, false},
                {3, 0, 0, ModTarget::Position, 0.32f, false},
                {4, 0, 3, ModTarget::Level, 0.36f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.24f, false},
                {25, 0, 3, ModTarget::Level, 0.40f, false},
                {26, 0, 0, ModTarget::Position, 0.58f, false},
                {27, 0, 1, ModTarget::FilterMix, 0.55f, false},
                {28, 0, 3, ModTarget::FxWet, 0.55f, false},
                {29, 0, 0, ModTarget::Cutoff, 0.34f, false},
                {30, 0, 0, ModTarget::Decay, 0.55f, false},
                {31, 0, 0, ModTarget::FxWet, 0.45f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeChorus(0.35f, 0.25f, 0.16f), makeEQ(180.f, 2.5f, 4500.f, 2.f), makeDelay(0.375f, 0.5f, 0.26f, 0.14f, true, true, 0.45f), makeReverb(2.4f, 0.88f, 0.30f, 0.40f, 0.014f)};
        }},
        {{"Electric Funk Guitar", "Pluck", "Elexerum", "Crisp clean Nile Rodgers / Daft Punk muted strat guitar with chorus snap"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.74f;
            setTable(p.osc[0], 21); p.osc[0].enabled = true; p.osc[0].position = 0.84f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 2); p.osc[1].enabled = true; p.osc[1].position = 0.72f; p.osc[1].level = 0.36f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::High, 1, 0.26f, 0.22f, 0.16f, 1.f, 0.2f};
            p.filters[1] = {true, FilterMode::Low, 1, 0.58f, 0.32f, 0.18f, 1.f, 0.55f};
            p.serialFilters = true;
            p.env[0] = {0.001f, 0.f, 0.42f, 0.04f, 0.10f, 0.6f, 2.8f, 2.4f};
            p.env[1] = {0.001f, 0.f, 0.14f, 0.02f, 0.07f, 0.5f, 3.2f, 2.f};
            p.macros = {0.4f, 0.35f, 0.3f, 0.3f, 0.25f, 0.3f, 0.25f, 0.2f};
            p.macroNames = {"SNAP", "CHORUS", "AMP", "PHASER", "DECAY", "COMP", "DELAY", "SPRING"};
            p.mods = {
                {3, 0, 1, ModTarget::Cutoff, 0.38f, false},
                {3, 0, 3, ModTarget::Level, 0.32f, false},
                {16, 0, 1, ModTarget::Cutoff, 0.22f, false},
                {25, 0, 1, ModTarget::Cutoff, 0.36f, false},
                {26, 0, 1, ModTarget::FxWet, 0.55f, false},
                {27, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {28, 0, 2, ModTarget::FxWet, 0.55f, false},
                {29, 0, 0, ModTarget::Decay, 0.50f, false},
                {30, 0, 3, ModTarget::FxWet, 0.50f, false},
                {31, 0, 4, ModTarget::FxWet, 0.45f, false},
                {32, 0, 5, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeDist(0, 0.20f, 0.35f), makeChorus(0.65f, 0.42f, 0.32f), makePhaser(0.45f, 0.45f, 0.58f, 0.18f), makeComp(-18.f, 5.f, 3.f, 0.65f), makeDelay(0.1875f, 0.25f, 0.26f, 0.14f, true, true, 0.35f), makeReverb(1.5f, 0.72f, 0.20f)};
        }},
        {{"Trinidad Steelpan", "Pluck", "Elexerum", "Joyful Caribbean steel drum with shimmering harmonic overtones and bounce"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.72f;
            setTable(p.osc[0], 29); p.osc[0].enabled = true; p.osc[0].position = 0.92f; p.osc[0].unison = 2; p.osc[0].detune = 0.08f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 3); p.osc[1].enabled = true; p.osc[1].position = 0.36f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.34f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.66f, 0.22f, 0.14f, 1.f, 0.55f};
            p.env[0] = {0.002f, 0.f, 0.72f, 0.0f, 0.42f, 0.6f, 2.7f, 2.4f};
            p.env[1] = {0.001f, 0.f, 0.15f, 0.0f, 0.10f, 0.6f, 3.0f, 2.f};
            p.macros = {0.4f, 0.35f, 0.3f, 0.35f, 0.25f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"SHIMMER", "TONE", "CHORUS", "DELAY", "DETUNE", "DECAY", "BELL", "ISLAND"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {3, 0, 1, ModTarget::Position, 0.35f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.20f, false},
                {25, 0, 1, ModTarget::Position, 0.50f, false},
                {26, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {27, 0, 0, ModTarget::FxWet, 0.50f, false},
                {28, 0, 2, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::Detune, 0.40f, false},
                {30, 0, 0, ModTarget::Decay, 0.55f, false},
                {31, 0, 1, ModTarget::Level, 0.45f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeChorus(0.55f, 0.36f, 0.26f), makeEQ(200.f, -2.f, 5800.f, 3.5f), makeDelay(0.375f, 0.25f, 0.36f, 0.26f, true, true, 0.32f), makeReverb(3.0f, 0.92f, 0.30f)};
        }},
        {{"Mystic Indian Sitar", "Pluck", "Elexerum", "Expressive sitar with jawari curved-bridge buzz and sympathetic Comb drone"}, [](Patch& p) {
            p.polyphony = 4; p.glide = 0.085f; p.master = 0.72f;
            setTable(p.osc[0], 25); p.osc[0].enabled = true; p.osc[0].position = 0.22f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 25); p.osc[1].enabled = true; p.osc[1].position = 0.68f; p.osc[1].pitch = 12.f; p.osc[1].level = 0.32f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.62f, 0.26f, 0.16f, 1.f, 0.55f};
            p.filters[1] = {true, FilterMode::Comb, 1, 0.52f, 0.56f, 0.12f, 0.42f, 0.65f};
            p.serialFilters = true;
            p.env[0] = {0.004f, 0.f, 2.2f, 0.02f, 0.68f, 0.8f, 2.4f, 2.2f};
            p.env[1] = {0.005f, 0.f, 0.95f, 0.05f, 0.35f, 0.8f, 2.2f, 2.f};
            p.macros = {0.45f, 0.4f, 0.35f, 0.3f, 0.3f, 0.25f, 0.3f, 0.35f};
            p.macroNames = {"JAWARI", "DRONE", "BEND", "TONE", "RESO", "DECAY", "DELAY", "TEMPLE"};
            p.mods = {
                {3, 0, 0, ModTarget::Position, 0.62f, false},
                {3, 27, 0, ModTarget::Pitch, 1.5f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.22f, false},
                {25, 0, 0, ModTarget::Position, 0.50f, false},
                {26, 0, 1, ModTarget::FilterMix, 0.55f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {29, 0, 1, ModTarget::Resonance, 0.35f, false},
                {30, 0, 0, ModTarget::Decay, 0.55f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeEQ(240.f, -2.5f, 4200.f, 3.5f), makeDelay(0.375f, 0.5f, 0.40f, 0.28f, true, true, 0.38f), makeReverb(4.6f, 0.96f, 0.38f, 0.34f, 0.020f)};
        }},
        {{"Pizzicato Concert Strings", "Pluck", "Elexerum", "Crisp orchestral plucked violin & cello ensemble in a resonant concert hall"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.74f;
            setTable(p.osc[0], 21); p.osc[0].enabled = true; p.osc[0].position = 0.34f; p.osc[0].unison = 4; p.osc[0].detune = 0.14f; p.osc[0].width = 0.80f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 20); p.osc[1].enabled = true; p.osc[1].position = 0.38f; p.osc[1].unison = 3; p.osc[1].detune = 0.12f; p.osc[1].level = 0.44f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.46f, 0.18f, 0.10f, 1.f, 0.55f};
            p.env[0] = {0.004f, 0.f, 0.32f, 0.0f, 0.22f, 0.8f, 2.8f, 2.4f};
            p.env[1] = {0.002f, 0.f, 0.14f, 0.0f, 0.10f, 0.7f, 3.0f, 2.f};
            p.macros = {0.35f, 0.35f, 0.35f, 0.25f, 0.25f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"BRIGHT", "SECTION", "HALL", "WOOD", "DECAY", "FINGER", "CHORUS", "TAIL"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.36f, false},
                {3, 0, 3, ModTarget::Level, 0.30f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.22f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {26, 0, 0, ModTarget::Detune, 0.40f, false},
                {27, 0, 2, ModTarget::FxWet, 0.55f, false},
                {28, 0, 1, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::Decay, 0.50f, false},
                {30, 0, 3, ModTarget::Level, 0.40f, false},
                {31, 0, 0, ModTarget::FxWet, 0.45f, false},
                {32, 0, 2, ModTarget::FxTime, 0.55f, false},
            };
            p.effects = {makeChorus(0.32f, 0.30f, 0.20f), makeEQ(180.f, 2.5f, 4800.f, 2.f), makeReverb(3.6f, 0.94f, 0.38f, 0.38f, 0.020f)};
        }},

        // -------------------- PAD (+5) --------------------
        {{"Blade Runner CS-80 Pad", "Pad", "Elexerum", "Iconic Vangelis sweeping poly-analog sci-fi brass pad in colossal space"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.68f;
            setTable(p.osc[0], 26); p.osc[0].enabled = true; p.osc[0].position = 0.54f; p.osc[0].unison = 5; p.osc[0].detune = 0.22f; p.osc[0].width = 0.95f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.42f; p.osc[1].pitch = 0.08f; p.osc[1].unison = 4; p.osc[1].detune = 0.20f; p.osc[1].level = 0.62f; p.osc[1].filter1 = 1.f;
            setTable(p.osc[2], 15); p.osc[2].enabled = true; p.osc[2].position = 0.32f; p.osc[2].pitch = -12.f; p.osc[2].level = 0.36f; p.osc[2].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.30f, 0.32f, 0.24f, 1.f, 0.45f};
            p.env[0] = {0.55f, 0.f, 2.2f, 0.85f, 2.1f, 1.3f, 2.f, 2.2f};
            p.env[1] = {0.85f, 0.f, 2.6f, 0.38f, 1.8f, 1.4f, 2.2f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.28f; p.lfos[0].free = true;
            setLfoShape(p.lfos[1], 1); p.lfos[1].synced = false; p.lfos[1].rate = 4.6f; p.lfos[1].delay = 0.6f; p.lfos[1].rise = 0.8f;
            p.macros = {0.4f, 0.55f, 0.35f, 0.3f, 0.3f, 0.25f, 0.35f, 0.3f};
            p.macroNames = {"SWEEP", "COSMOS", "DRIFT", "WARMTH", "VIBRATO", "ATTACK", "CHORUS", "RESO"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.46f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.18f, false},
                {1, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {6, 27, 0, ModTarget::Tuning, 0.26f, true},
                {7, 29, 0, ModTarget::Tuning, 0.38f, true},
                {25, 0, 0, ModTarget::Cutoff, 0.36f, false},
                {26, 0, 2, ModTarget::FxWet, 0.50f, false},
                {28, 0, 0, ModTarget::Drive, 0.50f, false},
                {30, 0, 0, ModTarget::Attack, 0.55f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 0, ModTarget::Resonance, 0.42f, false},
            };
            p.effects = {makeChorus(0.32f, 0.48f, 0.38f), makeDelay(0.5f, 0.75f, 0.45f, 0.26f, true, true, 0.42f), makeReverb(8.4f, 1.f, 0.58f, 0.34f, 0.032f)};
        }},
        {{"D-50 Fantasia Air Pad", "Pad", "Elexerum", "Iconic 1987 Roland D-50 crystalline bell attack blooming into airy choir pad"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 27); p.osc[0].enabled = true; p.osc[0].position = 0.38f; p.osc[0].unison = 6; p.osc[0].detune = 0.24f; p.osc[0].width = 1.f; p.osc[0].level = 0.76f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 10); p.osc[1].enabled = true; p.osc[1].position = 0.65f; p.osc[1].pitch = 12.f; p.osc[1].unison = 3; p.osc[1].detune = 0.16f; p.osc[1].level = 0.32f; p.osc[1].filter1 = 1.f;
            setTable(p.osc[2], 3); p.osc[2].enabled = true; p.osc[2].position = 0.55f; p.osc[2].pitch = 12.f; p.osc[2].level = 0.08f; p.osc[2].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.68f, 0.16f, 0.08f, 1.f, 0.45f};
            p.env[0] = {0.015f, 0.f, 2.2f, 0.80f, 1.85f, 1.1f, 2.f, 2.2f};
            p.env[1] = {0.002f, 0.f, 0.45f, 0.0f, 0.28f, 0.6f, 3.0f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.22f; p.lfos[0].free = true;
            p.macros = {0.45f, 0.4f, 0.45f, 0.35f, 0.3f, 0.25f, 0.35f, 0.3f};
            p.macroNames = {"BELL", "AIR VOX", "HALL", "GLASS", "CHORUS", "TONE", "ECHO", "SWELL"};
            p.mods = {
                {3, 25, 2, ModTarget::Level, 0.68f, false},
                {3, 0, 1, ModTarget::Position, 0.35f, false},
                {6, 0, 0, ModTarget::Position, 0.48f, false},
                {26, 0, 0, ModTarget::Position, 0.50f, false},
                {27, 0, 2, ModTarget::FxWet, 0.50f, false},
                {28, 0, 1, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::FxWet, 0.50f, false},
                {30, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 0, ModTarget::Attack, 0.55f, false},
            };
            p.effects = {makeChorus(0.42f, 0.50f, 0.42f), makeDelay(0.5f, 0.375f, 0.42f, 0.28f, true, true, 0.32f), makeReverb(6.4f, 1.f, 0.52f, 0.28f, 0.024f)};
        }},
        {{"Stranger Things Analog Pad", "Pad", "Elexerum", "Dark nostalgic 80s Prophet horror/synthwave detuned analog pad with tape sway"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.68f;
            setTable(p.osc[0], 1); p.osc[0].enabled = true; p.osc[0].position = 0.36f; p.osc[0].unison = 6; p.osc[0].detune = 0.26f; p.osc[0].level = 0.78f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 2); p.osc[1].enabled = true; p.osc[1].position = 0.32f; p.osc[1].pitch = -12.f; p.osc[1].unison = 3; p.osc[1].detune = 0.20f; p.osc[1].level = 0.54f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.38f, 0.28f, 0.26f, 1.f, 0.40f};
            p.env[0] = {0.48f, 0.f, 1.8f, 0.86f, 1.65f, 1.3f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.19f; p.lfos[0].free = true;
            setLfoShape(p.lfos[1], 0); p.lfos[1].synced = false; p.lfos[1].rate = 0.75f; p.lfos[1].free = true;
            p.macros = {0.35f, 0.4f, 0.4f, 0.3f, 0.25f, 0.25f, 0.3f, 0.25f};
            p.macroNames = {"DARK", "WOBBLE", "SPACE", "PWM", "PHASER", "HISS", "DRIVE", "RESO"};
            p.mods = {
                {6, 0, 0, ModTarget::Cutoff, 0.18f, true},
                {6, 0, 1, ModTarget::Position, 0.45f, false},
                {7, 26, 0, ModTarget::Tuning, 0.32f, true},
                {25, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {27, 0, 3, ModTarget::FxWet, 0.50f, false},
                {28, 0, 1, ModTarget::Position, 0.50f, false},
                {29, 0, 1, ModTarget::FxWet, 0.50f, false},
                {30, 0, 3, ModTarget::Level, 0.40f, false},
                {31, 0, 0, ModTarget::Drive, 0.50f, false},
                {32, 0, 0, ModTarget::Resonance, 0.40f, false},
            };
            p.effects = {makeChorus(0.36f, 0.48f, 0.38f), makePhaser(0.18f, 0.45f, 0.46f, 0.26f), makeEQ(160.f, 2.5f, 4500.f, -3.f), makeReverb(5.8f, 0.96f, 0.48f, 0.48f, 0.022f)};
        }},
        {{"Fairlight Breath Choir", "Pad", "Elexerum", "Iconic 80s Fairlight CMI breathy vocal pad with silky formant bloom"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 27); p.osc[0].enabled = true; p.osc[0].position = 0.28f; p.osc[0].unison = 5; p.osc[0].detune = 0.20f; p.osc[0].width = 0.95f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 5); p.osc[1].enabled = true; p.osc[1].position = 0.62f; p.osc[1].unison = 4; p.osc[1].detune = 0.18f; p.osc[1].level = 0.52f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.22f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.64f, 0.16f, 0.10f, 1.f, 0.45f};
            p.filters[1] = {true, FilterMode::Formant, 1, 0.40f, 0.28f, 0.f, 0.32f, 0.f};
            p.serialFilters = true;
            p.env[0] = {0.38f, 0.f, 1.5f, 0.88f, 1.45f, 1.2f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.16f; p.lfos[0].free = true;
            p.macros = {0.35f, 0.35f, 0.45f, 0.3f, 0.25f, 0.25f, 0.3f, 0.25f};
            p.macroNames = {"BREATH", "VOWEL", "CATHDRL", "AIR", "FORMANT", "ATTACK", "CHORUS", "DELAY"};
            p.mods = {
                {6, 0, 0, ModTarget::Position, 0.45f, false},
                {6, 0, 1, ModTarget::Position, 0.38f, false},
                {25, 0, 3, ModTarget::Level, 0.45f, false},
                {26, 0, 1, ModTarget::Cutoff, 0.60f, false},
                {27, 0, 3, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.30f, false},
                {29, 0, 1, ModTarget::FilterMix, 0.55f, false},
                {30, 0, 0, ModTarget::Attack, 0.55f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeChorus(0.36f, 0.46f, 0.38f), makeEQ(220.f, -2.f, 7500.f, 3.f), makeDelay(0.5f, 0.375f, 0.38f, 0.22f, true, true, 0.38f), makeReverb(6.2f, 1.f, 0.52f, 0.34f, 0.024f)};
        }},
        {{"Lo-Fi Tape Clouds", "Pad", "Elexerum", "Cozy chillhop VHS warped spectral pad with flutter, bitcrush and warm dusk"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 14); p.osc[0].enabled = true; p.osc[0].position = 0.30f; p.osc[0].unison = 4; p.osc[0].detune = 0.22f; p.osc[0].level = 0.78f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 26); p.osc[1].enabled = true; p.osc[1].position = 0.18f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.42f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.16f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 2, 0.46f, 0.20f, 0.22f, 1.f, 0.30f};
            p.env[0] = {0.42f, 0.f, 1.6f, 0.82f, 1.55f, 1.2f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 0.92f; p.lfos[0].free = true;
            setLfoShape(p.lfos[1], 0); p.lfos[1].synced = false; p.lfos[1].rate = 0.21f; p.lfos[1].free = true;
            p.macros = {0.45f, 0.3f, 0.25f, 0.4f, 0.35f, 0.3f, 0.3f, 0.3f};
            p.macroNames = {"FLUTTER", "CRUSH", "VINYL", "CHORDS", "WARMTH", "CHORUS", "ECHO", "CLOUDS"};
            p.mods = {
                {6, 25, 0, ModTarget::Tuning, 0.48f, true},
                {7, 0, 0, ModTarget::Position, 0.48f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.50f, false},
                {27, 0, 3, ModTarget::Level, 0.42f, false},
                {28, 0, 0, ModTarget::Position, 0.55f, false},
                {29, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {30, 0, 1, ModTarget::FxWet, 0.50f, false},
                {31, 0, 3, ModTarget::FxWet, 0.50f, false},
                {32, 0, 4, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(1, 0.16f, 0.24f), makeChorus(0.32f, 0.52f, 0.36f), makeEQ(200.f, 2.5f, 3400.f, -5.f), makeDelay(0.5f, 0.375f, 0.44f, 0.28f, true, true, 0.55f), makeReverb(4.8f, 0.92f, 0.42f, 0.55f, 0.018f)};
        }},

        // -------------------- BRASS (+4) --------------------
        {{"80s Jump OB-Xa Brass", "Brass", "Elexerum", "Punchy 1984 stadium-rock & synthpop power-chord OB-Xa polysynth brass"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 26); p.osc[0].enabled = true; p.osc[0].position = 0.72f; p.osc[0].unison = 5; p.osc[0].detune = 0.22f; p.osc[0].width = 0.92f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 15); p.osc[1].enabled = true; p.osc[1].position = 0.58f; p.osc[1].unison = 3; p.osc[1].detune = 0.18f; p.osc[1].level = 0.60f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.44f, 0.28f, 0.26f, 1.f, 0.50f};
            p.env[0] = {0.012f, 0.f, 0.75f, 0.84f, 0.28f, 0.9f, 2.f, 2.f};
            p.env[1] = {0.014f, 0.f, 0.36f, 0.42f, 0.22f, 0.9f, 2.2f, 2.f};
            p.env[2] = {0.002f, 0.f, 0.05f, 0.0f, 0.03f, 0.6f, 3.f, 2.f};
            p.macros = {0.4f, 0.35f, 0.35f, 0.25f, 0.3f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"PUNCH", "BLARE", "CHORUS", "LIP", "DETUNE", "DRIVE", "RESO", "STADIUM"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.44f, false},
                {4, 28, 0, ModTarget::Pitch, -0.55f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.18f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.34f, false},
                {26, 0, 1, ModTarget::Position, 0.50f, false},
                {27, 0, 1, ModTarget::FxWet, 0.55f, false},
                {29, 0, 0, ModTarget::Detune, 0.40f, false},
                {30, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {31, 0, 0, ModTarget::Resonance, 0.38f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeDist(0, 0.22f, 0.36f), makeChorus(0.48f, 0.46f, 0.42f), makeEQ(150.f, 2.5f, 6200.f, 3.f), makeReverb(3.2f, 0.94f, 0.32f)};
        }},
        {{"Hans Zimmer Braaam", "Brass", "Elexerum", "Thunderous cinematic sci-fi trailer sub-brass horn blast with huge cavern"}, [](Patch& p) {
            p.polyphony = 6; p.master = 0.72f;
            setTable(p.osc[0], 15); p.osc[0].enabled = true; p.osc[0].position = 0.62f; p.osc[0].pitch = -12.f; p.osc[0].unison = 7; p.osc[0].detune = 0.28f; p.osc[0].width = 0.95f; p.osc[0].level = 0.86f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 9); p.osc[1].enabled = true; p.osc[1].position = 0.45f; p.osc[1].pitch = -12.f; p.osc[1].unison = 5; p.osc[1].detune = 0.30f; p.osc[1].level = 0.64f; p.osc[1].filter1 = 1.f;
            setSub(p.osc[4], 1, -24.f, 0.86f, true);
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.34f, 0.28f, 0.55f, 1.f, 0.30f};
            p.env[0] = {0.085f, 0.f, 1.8f, 0.90f, 1.45f, 1.1f, 2.f, 2.2f};
            p.env[1] = {0.11f, 0.f, 1.4f, 0.45f, 1.1f, 1.2f, 2.2f, 2.f};
            p.macros = {0.45f, 0.4f, 0.45f, 0.4f, 0.35f, 0.3f, 0.3f, 0.25f};
            p.macroNames = {"BRAAAM", "DRIVE", "OTT", "CAVERN", "SUB", "DETUNE", "SWELL", "WIDTH"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.48f, false},
                {3, 0, 0, ModTarget::Position, 0.38f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.40f, false},
                {26, 0, 0, ModTarget::FxDrive, 0.60f, false},
                {27, 0, 1, ModTarget::FxWet, 0.50f, false},
                {28, 0, 3, ModTarget::FxWet, 0.55f, false},
                {29, 0, 4, ModTarget::Level, 0.40f, false},
                {30, 0, 0, ModTarget::Detune, 0.45f, false},
                {31, 0, 0, ModTarget::Attack, 0.55f, false},
                {32, 0, 0, ModTarget::Width, 0.45f, false},
            };
            p.effects = {makeDist(0, 0.42f, 0.62f), makeOTT(0.62f, 4.f), makeEQ(80.f, 4.f, 4800.f, 3.f), makeReverb(7.2f, 1.f, 0.52f, 0.36f, 0.025f)};
        }},
        {{"Jazz Trumpet Solo", "Brass", "Elexerum", "Expressive solo jazz trumpet / flugelhorn with lip attack and delayed vibrato"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.045f; p.master = 0.74f;
            setTable(p.osc[0], 15); p.osc[0].enabled = true; p.osc[0].position = 0.42f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 23); p.osc[1].enabled = true; p.osc[1].position = 0.78f; p.osc[1].level = 0.32f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.12f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.42f, 0.24f, 0.20f, 1.f, 0.62f};
            p.env[0] = {0.028f, 0.f, 0.55f, 0.86f, 0.14f, 1.1f, 2.f, 2.f};
            p.env[1] = {0.036f, 0.f, 0.34f, 0.42f, 0.14f, 1.1f, 2.2f, 2.f};
            p.env[2] = {0.002f, 0.f, 0.045f, 0.0f, 0.02f, 0.5f, 3.2f, 2.f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.4f; p.lfos[0].delay = 0.32f; p.lfos[0].rise = 0.48f;
            p.macros = {0.35f, 0.4f, 0.3f, 0.25f, 0.3f, 0.25f, 0.25f, 0.35f};
            p.macroNames = {"VIBRATO", "BLARE", "FLUGEL", "LIP", "BREATH", "DRIVE", "DELAY", "CLUB"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {3, 0, 0, ModTarget::Position, 0.35f, false},
                {4, 28, 0, ModTarget::Pitch, -0.45f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.25f, false},
                {6, 25, 0, ModTarget::Tuning, 0.38f, true},
                {6, 1, 0, ModTarget::Tuning, 0.62f, true},
                {26, 0, 0, ModTarget::Position, 0.55f, false},
                {27, 0, 0, ModTarget::Cutoff, -0.35f, false},
                {29, 0, 3, ModTarget::Level, 0.40f, false},
                {30, 0, 0, ModTarget::Drive, 0.48f, false},
                {31, 0, 1, ModTarget::FxWet, 0.48f, false},
                {32, 0, 2, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeEQ(260.f, 2.f, 4400.f, 2.5f), makeDelay(0.375f, 0.5f, 0.26f, 0.16f, true, true, 0.45f), makeReverb(2.6f, 0.88f, 0.32f, 0.40f, 0.015f)};
        }},
        {{"Epic French Horns", "Brass", "Elexerum", "Warm majestic Hollywood orchestral horn section with noble swelling attack"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 15); p.osc[0].enabled = true; p.osc[0].position = 0.22f; p.osc[0].unison = 6; p.osc[0].detune = 0.16f; p.osc[0].width = 0.88f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 20); p.osc[1].enabled = true; p.osc[1].position = 0.26f; p.osc[1].pitch = -12.f; p.osc[1].unison = 3; p.osc[1].detune = 0.14f; p.osc[1].level = 0.44f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.32f, 0.18f, 0.18f, 1.f, 0.48f};
            p.env[0] = {0.14f, 0.f, 1.2f, 0.88f, 0.72f, 1.3f, 2.f, 2.2f};
            p.env[1] = {0.18f, 0.f, 0.95f, 0.45f, 0.55f, 1.3f, 2.2f, 2.f};
            p.macros = {0.4f, 0.4f, 0.45f, 0.3f, 0.25f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"SWELL", "NOBLE", "HALL", "ATTACK", "DETUNE", "LOW HORN", "CHORUS", "TAIL"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {3, 0, 0, ModTarget::Position, 0.35f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.22f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.36f, false},
                {26, 0, 0, ModTarget::Position, 0.55f, false},
                {27, 0, 2, ModTarget::FxWet, 0.55f, false},
                {28, 0, 0, ModTarget::Attack, 0.55f, false},
                {29, 0, 0, ModTarget::Detune, 0.40f, false},
                {30, 0, 1, ModTarget::Level, 0.45f, false},
                {31, 0, 0, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxTime, 0.55f, false},
            };
            p.effects = {makeChorus(0.30f, 0.32f, 0.24f), makeEQ(160.f, 3.f, 3800.f, 2.f), makeReverb(5.2f, 0.98f, 0.44f, 0.36f, 0.026f)};
        }},

        // -------------------- STRINGS (+4) --------------------
        {{"Symphonic String Ensemble", "Strings", "Elexerum", "Lush full Hollywood orchestral violin, viola & cello section with rosin air"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.68f;
            setTable(p.osc[0], 20); p.osc[0].enabled = true; p.osc[0].position = 0.46f; p.osc[0].unison = 7; p.osc[0].detune = 0.22f; p.osc[0].width = 0.96f; p.osc[0].level = 0.80f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 20); p.osc[1].enabled = true; p.osc[1].position = 0.62f; p.osc[1].pitch = 12.f; p.osc[1].unison = 5; p.osc[1].detune = 0.20f; p.osc[1].level = 0.48f; p.osc[1].filter1 = 1.f;
            setTable(p.osc[2], 20); p.osc[2].enabled = true; p.osc[2].position = 0.24f; p.osc[2].pitch = -12.f; p.osc[2].unison = 3; p.osc[2].detune = 0.16f; p.osc[2].level = 0.44f; p.osc[2].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.10f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.62f, 0.14f, 0.08f, 1.f, 0.50f};
            p.env[0] = {0.32f, 0.f, 1.2f, 0.88f, 0.85f, 1.3f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 4.8f; p.lfos[0].delay = 0.45f; p.lfos[0].rise = 0.65f;
            p.macros = {0.4f, 0.45f, 0.35f, 0.3f, 0.25f, 0.3f, 0.3f, 0.3f};
            p.macroNames = {"BOW", "HALL", "VIOLINS", "CELLOS", "ATTACK", "VIBRATO", "ROSIN", "CHORUS"};
            p.mods = {
                {1, 0, 0, ModTarget::Cutoff, 0.32f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.18f, false},
                {6, 30, 0, ModTarget::Tuning, 0.24f, true},
                {25, 0, 0, ModTarget::Position, 0.50f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.28f, false},
                {26, 0, 2, ModTarget::FxWet, 0.55f, false},
                {27, 0, 1, ModTarget::Level, 0.45f, false},
                {28, 0, 2, ModTarget::Level, 0.45f, false},
                {29, 0, 0, ModTarget::Attack, 0.55f, false},
                {31, 0, 3, ModTarget::Level, 0.40f, false},
                {32, 0, 0, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeChorus(0.36f, 0.38f, 0.30f), makeEQ(180.f, 2.f, 5600.f, 2.5f), makeReverb(5.0f, 1.f, 0.44f, 0.36f, 0.025f)};
        }},
        {{"Solo Expressive Cello", "Strings", "Elexerum", "Deep singing solo cello with legato bow glide, wood resonance and vibrato"}, [](Patch& p) {
            p.polyphony = 1; p.legato = true; p.glide = 0.075f; p.master = 0.74f;
            setTable(p.osc[0], 20); p.osc[0].enabled = true; p.osc[0].position = 0.34f; p.osc[0].pitch = -12.f; p.osc[0].unison = 2; p.osc[0].detune = 0.05f; p.osc[0].level = 0.88f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.22f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.28f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.12f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.50f, 0.18f, 0.14f, 1.f, 0.62f};
            p.filters[1] = {true, FilterMode::Peak, 1, 0.30f, 0.40f, 0.f, 0.40f, 0.15f};
            p.serialFilters = true;
            p.env[0] = {0.11f, 0.f, 0.9f, 0.88f, 0.36f, 1.2f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 1); p.lfos[0].synced = false; p.lfos[0].rate = 5.1f; p.lfos[0].delay = 0.28f; p.lfos[0].rise = 0.50f;
            p.macros = {0.4f, 0.4f, 0.35f, 0.3f, 0.25f, 0.25f, 0.25f, 0.35f};
            p.macroNames = {"VIBRATO", "BOW", "WOOD", "TONE", "ATTACK", "ROSIN", "VIB RT", "CHAMBER"};
            p.mods = {
                {16, 0, 0, ModTarget::Cutoff, 0.22f, false},
                {6, 25, 0, ModTarget::Tuning, 0.36f, true},
                {6, 1, 0, ModTarget::Tuning, 0.58f, true},
                {26, 0, 0, ModTarget::Position, 0.55f, false},
                {27, 0, 1, ModTarget::FilterMix, 0.55f, false},
                {28, 0, 0, ModTarget::Cutoff, 0.35f, false},
                {29, 0, 0, ModTarget::Attack, 0.50f, false},
                {30, 0, 3, ModTarget::Level, 0.40f, false},
                {31, 0, 0, ModTarget::LfoRate, 0.45f, false},
                {32, 0, 1, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeEQ(150.f, 3.f, 3600.f, 2.f), makeReverb(3.4f, 0.90f, 0.36f, 0.40f, 0.018f)};
        }},
        {{"70s Solina String Machine", "Strings", "Elexerum", "Iconic ARP Solina / Jean-Michel Jarre triple-chorus & phaser string synth"}, [](Patch& p) {
            p.polyphony = 16; p.master = 0.70f;
            setTable(p.osc[0], 2); p.osc[0].enabled = true; p.osc[0].position = 0.58f; p.osc[0].unison = 4; p.osc[0].detune = 0.14f; p.osc[0].level = 0.78f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 20); p.osc[1].enabled = true; p.osc[1].position = 0.55f; p.osc[1].pitch = 12.f; p.osc[1].unison = 3; p.osc[1].detune = 0.14f; p.osc[1].level = 0.52f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::High, 1, 0.22f, 0.14f, 0.08f, 1.f, 0.15f};
            p.filters[1] = {true, FilterMode::Low, 1, 0.68f, 0.18f, 0.12f, 1.f, 0.45f};
            p.serialFilters = true;
            p.env[0] = {0.26f, 0.f, 0.8f, 0.90f, 0.78f, 1.1f, 2.f, 2.f};
            p.macros = {0.5f, 0.4f, 0.35f, 0.35f, 0.3f, 0.25f, 0.25f, 0.35f};
            p.macroNames = {"ENSEMBL", "PHASER", "OCTAVE", "TONE", "ATTACK", "PWM", "DELAY", "SPACE"};
            p.mods = {
                {25, 0, 0, ModTarget::FxWet, 0.55f, false},
                {26, 0, 1, ModTarget::FxWet, 0.55f, false},
                {27, 0, 1, ModTarget::Level, 0.48f, false},
                {28, 0, 1, ModTarget::Cutoff, 0.32f, false},
                {29, 0, 0, ModTarget::Attack, 0.55f, false},
                {30, 0, 0, ModTarget::Position, 0.50f, false},
                {31, 0, 2, ModTarget::FxWet, 0.50f, false},
                {32, 0, 3, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makeHyper(0.55f, 0.85f, 0.56f), makePhaser(0.28f, 0.52f, 0.52f, 0.38f), makeDelay(0.375f, 0.5f, 0.34f, 0.20f, true, true, 0.40f), makeReverb(4.4f, 0.96f, 0.38f)};
        }},
        {{"Cinematic Tremolo Strings", "Strings", "Elexerum", "Dramatic film-score rapid bowed suspense tremolo strings in dark hall"}, [](Patch& p) {
            p.polyphony = 12; p.master = 0.70f;
            setTable(p.osc[0], 20); p.osc[0].enabled = true; p.osc[0].position = 0.65f; p.osc[0].unison = 6; p.osc[0].detune = 0.20f; p.osc[0].width = 0.92f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 20); p.osc[1].enabled = true; p.osc[1].position = 0.40f; p.osc[1].pitch = 12.f; p.osc[1].unison = 4; p.osc[1].detune = 0.18f; p.osc[1].level = 0.46f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.54f, 0.22f, 0.16f, 1.f, 0.45f};
            p.env[0] = {0.14f, 0.f, 1.0f, 0.88f, 0.65f, 1.2f, 2.f, 2.2f};
            setLfoShape(p.lfos[0], 0); p.lfos[0].rate = 4.f; p.lfos[0].synced = true;
            p.macros = {0.5f, 0.35f, 0.4f, 0.4f, 0.3f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"TREMOLO", "SPEED", "TENSION", "HALL", "OCTAVE", "DETUNE", "CHORUS", "DRIVE"};
            p.mods = {
                {6, 25, 0, ModTarget::Amp, 0.48f, true},
                {6, 25, 0, ModTarget::Cutoff, 0.18f, false},
                {26, 0, 0, ModTarget::LfoRate, 0.60f, false},
                {27, 0, 0, ModTarget::Cutoff, 0.36f, false},
                {28, 0, 2, ModTarget::FxWet, 0.55f, false},
                {29, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 0, ModTarget::Detune, 0.40f, false},
                {31, 0, 0, ModTarget::FxWet, 0.45f, false},
                {32, 0, 0, ModTarget::Drive, 0.45f, false},
            };
            p.effects = {makeChorus(0.38f, 0.36f, 0.26f), makeEQ(160.f, 2.f, 5200.f, 3.f), makeReverb(5.4f, 0.98f, 0.46f, 0.38f, 0.022f)};
        }},

        // -------------------- FX / ARP (+4) --------------------
        {{"80s Stranger Arp Pulse", "FX", "Elexerum", "Driving retro synthwave 16-step rhythmic Ladder filter sequence"}, [](Patch& p) {
            p.polyphony = 8; p.master = 0.72f;
            setTable(p.osc[0], 26); p.osc[0].enabled = true; p.osc[0].position = 0.55f; p.osc[0].unison = 4; p.osc[0].detune = 0.20f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.48f; p.osc[1].pitch = -12.f; p.osc[1].level = 0.52f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.22f, 0.42f, 0.28f, 1.f, 0.35f};
            p.env[0] = {0.004f, 0.f, 0.5f, 0.92f, 0.24f, 0.9f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 7); p.lfos[0].rate = 0.5f; p.lfos[0].synced = true;
            p.macros = {0.55f, 0.35f, 0.3f, 0.35f, 0.3f, 0.25f, 0.25f, 0.3f};
            p.macroNames = {"PULSE", "CUTOFF", "RATE", "DELAY", "CHORUS", "RESO", "DRIVE", "SPACE"};
            p.mods = {
                {6, 25, 0, ModTarget::Cutoff, 0.58f, false},
                {6, 25, 0, ModTarget::Amp, 0.55f, true},
                {26, 0, 0, ModTarget::Cutoff, 0.38f, false},
                {27, 0, 0, ModTarget::LfoRate, 0.60f, false},
                {28, 0, 1, ModTarget::FxWet, 0.50f, false},
                {29, 0, 0, ModTarget::FxWet, 0.50f, false},
                {30, 0, 0, ModTarget::Resonance, 0.38f, false},
                {31, 0, 0, ModTarget::Drive, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.50f, false},
            };
            p.effects = {makeChorus(0.45f, 0.42f, 0.32f), makeDelay(0.375f, 0.5f, 0.42f, 0.32f, true, true, 0.38f), makeReverb(3.2f, 0.92f, 0.26f)};
        }},
        {{"8-Bit Arcade Powerup", "FX", "Elexerum", "Authentic retro NES / C64 stepped chiptune arpeggio & coin-up FX"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.72f;
            setTable(p.osc[0], 28); p.osc[0].enabled = true; p.osc[0].position = 0.35f; p.osc[0].randomPhase = 0.f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 28); p.osc[1].enabled = true; p.osc[1].position = 0.05f; p.osc[1].pitch = -12.f; p.osc[1].randomPhase = 0.f; p.osc[1].level = 0.45f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Low, 1, 0.92f, 0.14f, 0.f, 1.f, 0.f};
            p.env[0] = {0.001f, 0.f, 0.45f, 0.80f, 0.08f, 0.6f, 2.f, 2.f};
            setLfoShape(p.lfos[0], 8); p.lfos[0].rate = 4.f; p.lfos[0].synced = true;
            setLfoShape(p.lfos[1], 6); p.lfos[1].rate = 2.f; p.lfos[1].synced = true;
            p.macros = {0.5f, 0.35f, 0.3f, 0.25f, 0.3f, 0.25f, 0.2f, 0.15f};
            p.macroNames = {"ARP", "SPEED", "WAVE", "CRUSH", "SUB TRI", "DELAY", "FILTER", "ROOM"};
            p.mods = {
                {6, 25, 0, ModTarget::Pitch, 12.f, false},
                {7, 0, 0, ModTarget::Position, 0.45f, false},
                {26, 0, 0, ModTarget::LfoRate, 0.65f, false},
                {27, 0, 0, ModTarget::Position, 0.65f, false},
                {28, 0, 0, ModTarget::FxDrive, 0.55f, false},
                {29, 0, 1, ModTarget::Level, 0.45f, false},
                {30, 0, 1, ModTarget::FxWet, 0.50f, false},
                {31, 0, 0, ModTarget::Cutoff, -0.55f, false},
                {32, 0, 2, ModTarget::FxWet, 0.45f, false},
            };
            p.effects = {makeDist(1, 0.28f, 0.40f), makeDelay(0.1875f, 0.25f, 0.32f, 0.24f, true, true, 0.25f), makeReverb(1.4f, 0.80f, 0.15f)};
        }},
        {{"Berlin Techno Chord Stab", "FX", "Elexerum", "Hypnotic Berghain dub techno minor-chord stab with damped ping-pong wash"}, [](Patch& p) {
            p.polyphony = 8; p.master = 0.72f;
            setTable(p.osc[0], 14); p.osc[0].enabled = true; p.osc[0].position = 0.32f; p.osc[0].unison = 5; p.osc[0].detune = 0.22f; p.osc[0].level = 0.82f; p.osc[0].filter1 = 1.f;
            setTable(p.osc[1], 1); p.osc[1].enabled = true; p.osc[1].position = 0.55f; p.osc[1].pitch = 7.f; p.osc[1].unison = 3; p.osc[1].detune = 0.18f; p.osc[1].level = 0.46f; p.osc[1].filter1 = 1.f;
            p.osc[3].enabled = true; p.osc[3].pink = true; p.osc[3].label = "Pink"; p.osc[3].level = 0.14f; p.osc[3].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Ladder, 2, 0.22f, 0.48f, 0.36f, 1.f, 0.35f};
            p.env[0] = {0.002f, 0.f, 0.28f, 0.0f, 0.18f, 0.6f, 2.9f, 2.4f};
            p.env[1] = {0.001f, 0.f, 0.19f, 0.0f, 0.12f, 0.6f, 3.0f, 2.f};
            p.macros = {0.4f, 0.45f, 0.4f, 0.35f, 0.3f, 0.3f, 0.25f, 0.3f};
            p.macroNames = {"CUTOFF", "DUB DLY", "FDBK", "CAVERN", "CHORD", "RESO", "DECAY", "DRIVE"};
            p.mods = {
                {3, 0, 0, ModTarget::Cutoff, 0.52f, false},
                {16, 0, 0, ModTarget::Cutoff, 0.20f, false},
                {25, 0, 0, ModTarget::Cutoff, 0.42f, false},
                {26, 0, 1, ModTarget::FxWet, 0.55f, false},
                {27, 0, 1, ModTarget::FxFeedback, 0.42f, false},
                {28, 0, 2, ModTarget::FxWet, 0.55f, false},
                {29, 0, 0, ModTarget::Position, 0.55f, false},
                {30, 0, 0, ModTarget::Resonance, 0.38f, false},
                {31, 0, 1, ModTarget::Decay, 0.55f, false},
                {32, 0, 0, ModTarget::FxDrive, 0.55f, false},
            };
            p.effects = {makeDist(0, 0.34f, 0.50f), makeDelay(0.375f, 0.5f, 0.58f, 0.44f, true, true, 0.62f), makeReverb(6.4f, 0.98f, 0.42f, 0.52f, 0.020f)};
        }},
        {{"Cyberpunk Laser Sweep", "FX", "Elexerum", "Futuristic sci-fi FM & sync pitch-diving zap transition with phaser echo"}, [](Patch& p) {
            p.polyphony = 4; p.master = 0.72f;
            setTable(p.osc[0], 7); p.osc[0].enabled = true; p.osc[0].position = 0.45f; p.osc[0].unison = 3; p.osc[0].detune = 0.22f; p.osc[0].level = 0.84f; p.osc[0].filter1 = 1.f;
            p.osc[0].warps[0] = {Warp::Sync, -1, 0.35f};
            setTable(p.osc[1], 16); p.osc[1].enabled = true; p.osc[1].position = 0.55f; p.osc[1].level = 0.48f; p.osc[1].filter1 = 1.f;
            p.filters[0] = {true, FilterMode::Band, 2, 0.34f, 0.56f, 0.32f, 0.88f, 0.25f};
            p.env[0] = {0.002f, 0.f, 0.85f, 0.0f, 0.55f, 0.6f, 2.2f, 2.2f};
            p.env[1] = {0.001f, 0.f, 0.48f, 0.0f, 0.25f, 0.5f, 2.8f, 2.f};
            p.macros = {0.55f, 0.4f, 0.35f, 0.35f, 0.3f, 0.3f, 0.35f, 0.35f};
            p.macroNames = {"ZAP", "SYNC", "SPEED", "PHASER", "METAL", "RESO", "DELAY", "SPACE"};
            p.mods = {
                {3, 25, 0, ModTarget::Pitch, 36.f, false},
                {3, 0, 0, ModTarget::Cutoff, 0.55f, false},
                {3, 0, 0, ModTarget::Warp1, 0.48f, false},
                {26, 0, 0, ModTarget::Warp1, 0.48f, false},
                {27, 0, 1, ModTarget::Decay, 0.65f, false},
                {28, 0, 0, ModTarget::FxWet, 0.55f, false},
                {29, 0, 0, ModTarget::Position, 0.55f, false},
                {30, 0, 0, ModTarget::Resonance, 0.35f, false},
                {31, 0, 1, ModTarget::FxWet, 0.50f, false},
                {32, 0, 2, ModTarget::FxWet, 0.55f, false},
            };
            p.effects = {makePhaser(1.2f, 0.68f, 0.54f, 0.46f), makeDelay(0.1875f, 0.25f, 0.48f, 0.36f, true, true, 0.30f), makeReverb(4.6f, 0.96f, 0.38f)};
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
