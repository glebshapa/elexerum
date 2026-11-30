#pragma once

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace elexerum {

inline constexpr int cycleSize = 2048;
inline constexpr int tableBands = 9;
inline constexpr std::size_t maxPresetBytes = 96 * 1024 * 1024;
inline constexpr float pi = 3.14159265359f;
inline float unit(float x) { return std::clamp(x, 0.f, 1.f); }
inline float mix(float a, float b, float x) { return a + (b - a) * x; }
inline float wrap(float x) { return x - std::floor(x); }
inline float cutoffHz(float x) { return 8.f * std::exp2(11.4284f * unit(x)); }

struct Audio {
    std::vector<float> left, right;
    double rate{44100};
    int root{-1};
    std::size_t loopStart{}, loopEnd{};
};

struct Table {
    int frames{};
    std::array<std::vector<float>, tableBands> bands;
    float at(float phase, float position, int band = 0) const noexcept;
};
std::shared_ptr<const Table> makeTable(std::vector<float> samples);
std::shared_ptr<const Table> basicTable(int shape = 0);

struct BuiltinTableInfo {
    const char* id;
    const char* name;
    const char* category;
};
inline constexpr int builtinTableCount = 30;
const BuiltinTableInfo& builtinTableInfo(int index);
int findBuiltinTable(std::string_view idOrName);
std::shared_ptr<const Table> builtinTable(int index);
std::shared_ptr<const Table> loadWavetableFile(const std::filesystem::path& path);

enum class OscKind { Table, Sample, Granular, Multisample, Noise };
enum class Warp { Off, Sync, BendUp, BendDown, BendBoth, Pulse, Asym, Mirror, Quantize,
                  FM, PD, AM, Ring, EvenOdd, Lowpass, Tube, Fold };
struct WarpSlot {
    Warp mode{};
    int source{-1};
    float amount{};
};
struct Region {
    int lowKey{0}, highKey{127}, lowVelocity{0}, highVelocity{127}, root{60};
    float tune{}, gain{1}, velocity{1};
    std::size_t loopStart{}, loopEnd{};
    bool loop{};
    std::shared_ptr<const Audio> audio;
};
struct Osc {
    bool enabled{}, tracking{true}, loop{}, pingPong{}, pink{};
    OscKind kind{OscKind::Table};
    float level{.75f}, pan{}, pitch{}, phase{.5f}, randomPhase{1.f}, position{};
    float detune{.2f}, width{1.f}, blend{.75f}, range{2.f};
    float filter1{}, filter2{}, direct{};
    float start{}, loopStart{}, loopEnd{1.f}, scan{1.f};
    float density{4.f}, grainLength{.25f}, grainJitter{}, grainPan{};
    int unison{1}, root{60}, stack{};
    int builtinTableIndex{-1};
    std::string label;
    std::shared_ptr<const Table> table;
    std::shared_ptr<const Audio> sample;
    std::vector<Region> regions;
    std::array<WarpSlot, 2> warps;
};
struct Envelope {
    float attack{.005f}, hold{}, decay{2.f}, sustain{1.f}, release{.075f};
    float attackCurve{1.f}, decayCurve{2.f}, releaseCurve{2.f};
};
enum class FilterMode { Low, High, Band, Notch, Peak, Comb, Ladder, Formant };
struct Filter {
    bool enabled{};
    FilterMode mode{FilterMode::Low};
    int stages{1};
    float cut{.65f}, resonance{.1f}, drive{}, wet{1.f}, keytrack{};
};
struct LFO {
    std::array<float, 256> curve{};
    bool synced{true}, oneShot{}, free{};
    float rate{1.f}, phase{}, delay{}, rise{};
};
enum class ModTarget { Level, Pan, Pitch, Position, Warp1, Warp2, Detune, Width,
                       Cutoff, Resonance, Drive, FilterMix, Amp, Tuning, Master,
                       Attack, Decay, Sustain, Release, LfoRate,
                       FxWet, FxDrive, FxRate, FxFrequency, FxResonance, FxTime,
                       FxFeedback, FxGain, FxWidth };
struct Mod {
    int source{}, aux{}, index{};
    ModTarget target{};
    float amount{};
    bool bipolar{};
};
enum class FxKind { Distortion, Delay, Reverb, Chorus, Flanger, Phaser, Compressor, EQ, Filter, Width, Shift };
struct Effect {
    FxKind kind{};
    int variant{};
    bool enabled{true};
    float wet{1.f}, drive{.25f}, time{.25f}, timeR{.25f}, rate{.3f}, feedback{.35f},
          depth{.35f}, frequency{.5f}, resonance{.1f}, gain{}, frequency2{5000.f},
          gain2{}, width{1.f}, damp{.2f}, preDelay{};
    bool sync{};
    Filter filter;
};
struct Patch {
    std::string name{"Init"}, author{"Elexerum"}, category{"Init"};
    // format: 0 = Init, 1 = Serum 1 (.fxp), 2 = Serum 2 (.SerumPreset), 3 = Elexerum (.elxp / Factory)
    int format{}, polyphony{16};
    bool legato{}, modified{}, serialFilters{}, glideAlways{};
    float master{.7f}, tuning{}, bendUp{2.f}, bendDown{2.f}, glide{};
    std::array<Osc, 5> osc;
    std::array<Envelope, 4> env;
    std::array<Filter, 2> filters;
    std::array<LFO, 10> lfos;
    std::array<float, 8> macros{};
    std::array<std::string, 8> macroNames;
    std::vector<Mod> mods;
    std::vector<Effect> effects;
    std::vector<std::string> issues;
    std::vector<std::uint8_t> original;
    std::filesystem::path origin, library;
};
std::shared_ptr<Patch> initPatch();
std::shared_ptr<Patch> importPreset(std::vector<std::uint8_t> bytes,
                                    const std::filesystem::path& origin,
                                    const std::filesystem::path& library = {});
std::shared_ptr<Patch> importFile(const std::filesystem::path& path,
                                  const std::filesystem::path& library = {});

// Native .elxp serialization / deserialization
std::vector<std::uint8_t> serializeElxp(const Patch& patch, bool embedCustomTables = true);
std::shared_ptr<Patch> parseElxp(std::span<const std::uint8_t> bytes,
                                 const std::filesystem::path& origin = {},
                                 const std::filesystem::path& library = {},
                                 const Patch* assetFallback = nullptr);
bool saveElxpFile(const Patch& patch, const std::filesystem::path& path);

// Built-in factory preset bank
struct FactoryPresetMeta {
    std::string name;
    std::string category;
    std::string author;
    std::string description;
};
int factoryPresetCount();
const FactoryPresetMeta& factoryPresetMeta(int index);
std::shared_ptr<Patch> loadFactoryPreset(int index);

enum Param : unsigned { Output, Cutoff, Resonance, Attack, Decay, Sustain, Release,
                        OscA, OscB, OscC, Sub, Noise, PositionA, PositionB, PositionC,
                        Macro1, Macro2, Macro3, Macro4, Macro5, Macro6, Macro7, Macro8,
                        PitchBend, ModWheel, SustainPedal, Pressure, ParamCount };
struct ParamSpec { const char* name; float initial; };
inline constexpr std::array<ParamSpec, ParamCount> paramSpec{{
    {"Output",.5f},{"Cutoff",.5f},{"Resonance",.5f},
    {"Attack",.5f},{"Decay",.5f},{"Sustain",.5f},{"Release",.5f},
    {"Osc A Level",.5f},{"Osc B Level",.5f},{"Osc C Level",.5f},
    {"Sub Level",.5f},{"Noise Level",.5f},
    {"Osc A Position",.5f},{"Osc B Position",.5f},{"Osc C Position",.5f},
    {"Macro 1",0.f},{"Macro 2",0.f},{"Macro 3",0.f},{"Macro 4",0.f},
    {"Macro 5",0.f},{"Macro 6",0.f},{"Macro 7",0.f},{"Macro 8",0.f},
    {"Pitch Bend",.5f},{"Mod Wheel",0.f},{"Sustain Pedal",0.f},{"Pressure",0.f}
}};
using Parameters = std::array<float, ParamCount>;

} // namespace elexerum
