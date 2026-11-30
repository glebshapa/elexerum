#pragma once
#include "Model.hpp"

namespace elexerum {

struct Stereo {
    float l{}, r{};
    Stereo& operator+=(Stereo v) { l += v.l; r += v.r; return *this; }
    Stereo operator*(float x) const { return {l*x, r*x}; }
};

class Engine {
public:
    void prepare(double sampleRate);
    void reset(const Patch* patch);
    void updatePatch(const Patch* patch);
    void noteOn(int note, int id, int channel, float velocity, float tuning = 0.f);
    void noteOff(int note, int id, int channel, float velocity);
    void polyPressure(int note, int id, int channel, float pressure);
    Stereo tick(const Parameters&, float tempo);
    float level() const { return peak; }
    int activeVoiceCount() const { return liveVoices; }
    float envTelemetry(int i) const { return i >= 0 && i < 4 ? liveEnv[i] : 0.f; }
    float lfoTelemetry(int i) const { return i >= 0 && i < 8 ? liveLfo[i] : 0.f; }
    float lfoFadeTelemetry(int i) const { return i >= 0 && i < 10 ? liveLfoFade[i] : 1.f; }
    float sourceTelemetry(int src) const { return src >= 0 && src < 39 ? liveSources[src] : 0.f; }
    float fxGrTelemetry(int slot, int band) const {
        return (slot >= 0 && slot < 24 && band >= 0 && band < 3) ? fx[slot].gr[band] : 0.f;
    }

private:
    struct EnvelopeState {
        enum Stage { Idle, Attack, Hold, Decay, Sustain, Release };
        Stage stage{Idle};
        float value{}, progress{}, releaseStart{};
        float step(const Envelope&, float dt);
        void start() { stage = Attack; value = progress = 0; }
        void release() {
            if (stage == Idle || stage == Release) return;
            releaseStart = value; progress = 0; stage = Release;
        }
    };
    struct FilterState {
        struct Pole { float one{}, two{}; };
        std::array<std::array<Pole,2>,2> poles{};
        std::array<std::array<float,4096>,2> ring{};
        unsigned cursor{};
        Stereo run(Stereo, const Filter&, float coefficient, float sampleRate);
    };
    struct Grain { float age{}, length{}, step{}, pan{}; double pos{}; };
    struct OscState {
        std::array<float,16> phase{}, step{}, left{}, right{}, smooth{};
        std::array<int,16> band{};
        float gain{}, frame{}, pink{}, pink1{}, pink2{}, noiseHold{}, noiseClock{}, regionGain{1}, regionTune{};
        std::array<float,2> warp{};
        Stereo previous{};
        double cursor{};
        float sampleStep{}, grainClock{}, direction{1.f};
        const Audio* sample{};
        int root{60};
        bool regionLoop{};
        std::size_t regionLoopStart{}, regionLoopEnd{};
        std::array<Grain,8> grains;
    };
    struct Voice {
        int key{-1}, id{-1}, channel{};
        unsigned long age{};
        float velocity{}, releaseVelocity{}, aftertouch{}, random1{}, random2{}, noteFloat{}, tuning{};
        bool held{}, sustained{};
        float seconds{}, amp{1}, master{};
        Stereo lastOut{};
        std::array<EnvelopeState,4> envelope;
        std::array<Envelope,4> env;
        std::array<OscState,5> osc;
        std::array<FilterState,2> filter;
        std::array<Filter,2> modelFilter;
        std::array<float,2> coef{};
        std::array<float,10> lfoPhase{}, lfoIncrement{}, lfoFade{};
        std::array<float,39> sources{};
    };
    struct BiquadState {
        std::array<float,2> z1{}, z2{};
        void clear() { z1 = {}; z2 = {}; }
    };
    struct EffectState {
        std::vector<Stereo> delay;
        std::size_t at{}, count{};
        std::array<std::vector<float>, 4> fdn;
        std::array<std::size_t, 4> fdnAt{};
        std::array<float, 4> fdnLp{}, fdnDc{};
        float phase{}, impulse{}, lastIn{}, envelope{};
        std::array<float,3> bandEnv{}, gr{};
        Stereo feedback{}, low{}, high{}, held{}, dc{};
        Stereo xLow{}, xHigh{};
        BiquadState eqLo, eqHi;
        std::array<std::array<float, 6>,2> allpass{};
        std::array<Stereo, 2> diff{};
        FilterState filter;
        Stereo past(float frames) const;
        void write(Stereo);
        void clear();
    };
    struct HeldNote { int key{}, id{}, channel{}; float velocity{}, tuning{}; };
    void recomputeModMask();
    Voice& allocate(int key);
    void begin(Voice&, int key, int id, int channel, float velocity, float from, float tuning);
    void selectSample(Voice&, int index);
    void updateVoice(Voice&, const Parameters&, float tempo);
    Stereo oscSample(Voice&, int index);
    Stereo effect(Stereo, const Effect&, EffectState&, float tempo);
    static Stereo sampleAt(const Audio&, double position);
    float rng();
    const Patch* p{};
    unsigned modSourcesMask{};
    float sr{44100}, dt{1.f/44100}, peak{}, glissFrom{-1}, outputGain{.6f};
    float dcAlpha{.0028f}, compAttack{.012f}, gainSmooth{.002f}, peakDecay{.9994f};
    float stealDecay{.988f};
    float ottLowAlpha{.025f}, ottHighAlpha{.32f};
    Stereo antiClick{};
    int liveVoices{};
    std::array<float,4> liveEnv{};
    std::array<float,8> liveLfo{};
    std::array<float,10> freeLfoPhase{};
    std::array<float,10> liveLfoFade{};
    std::array<float,39> liveSources{};
    bool pedal{};
    unsigned control{};
    unsigned long time{}, voiceAge{};
    std::uint32_t random{0xc01972e5};
    std::array<Voice,32> voices;
    std::array<HeldNote,32> held{};
    int heldCount{};
    std::array<EffectState,24> fx;
    std::array<Effect,24> fxModel;
};

} // namespace elexerum
