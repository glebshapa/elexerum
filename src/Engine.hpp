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
    void noteOn(int note, int id, int channel, float velocity);
    void noteOff(int note, int id, int channel, float velocity);
    void polyPressure(int note, int id, int channel, float pressure);
    Stereo tick(const Parameters&, float tempo);
    float level() const { return peak; }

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
        std::array<std::array<float,2048>,2> ring{};
        unsigned cursor{};
        Stereo run(Stereo, const Filter&, float coefficient, float sampleRate);
    };
    struct Grain { float age{}, length{}, step{}, pan{}; double pos{}; };
    struct OscState {
        std::array<float,16> phase{}, step{}, left{}, right{}, smooth{};
        std::array<int,16> band{};
        float gain{}, frame{}, pink{}, regionGain{1}, regionTune{};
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
        float velocity{}, releaseVelocity{}, aftertouch{}, random1{}, random2{}, noteFloat{};
        bool held{}, sustained{};
        float seconds{}, amp{1}, master{};
        std::array<EnvelopeState,4> envelope;
        std::array<Envelope,4> env;
        std::array<OscState,5> osc;
        std::array<FilterState,2> filter;
        std::array<Filter,2> modelFilter;
        std::array<float,2> coef{};
        std::array<float,10> lfoPhase{}, lfoIncrement{};
        std::array<float,39> sources{};
    };
    struct EffectState {
        std::vector<Stereo> delay;
        std::size_t at{}, count{};
        float phase{}, impulse{}, lastIn{}, envelope{};
        Stereo feedback{}, low{}, high{}, held{}, dc{};
        std::array<std::array<float, 6>,2> allpass{};
        FilterState filter;
        Stereo past(float frames) const;
        void write(Stereo);
        void clear();
    };
    struct HeldNote { int key{}, id{}, channel{}; float velocity{}; };
    Voice& allocate(int key);
    void begin(Voice&, int key, int id, int channel, float velocity, float from);
    void selectSample(Voice&, int index);
    void updateVoice(Voice&, const Parameters&, float tempo);
    Stereo oscSample(Voice&, int index);
    Stereo effect(Stereo, const Effect&, EffectState&, float tempo);
    static Stereo sampleAt(const Audio&, double position);
    float rng();
    const Patch* p{};
    float sr{44100}, dt{1.f/44100}, peak{}, glissFrom{-1}, outputGain{.6f};
    float reverbDamp{.23f}, compAttack{.012f}, gainSmooth{.002f}, peakDecay{.9994f};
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
