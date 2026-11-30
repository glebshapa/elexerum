#include "Engine.hpp"

namespace elexerum {
namespace {
float square(float x) { return x*x; }
float db(float value) { return std::exp2(std::clamp(value,-100.f,36.f) / 6.0206f); }
float soft(float x) { return x / (1.f + std::abs(x)); }
float softLimit(float x) {
    const float a = std::abs(x);
    return a <= 1.25f ? x : std::copysign(1.25f + .75f * soft((a - 1.25f) * 1.333f), x);
}
float panLeft(float pan) { return std::sqrt(.5f * (1.f - std::clamp(pan,-1.f,1.f))); }
float panRight(float pan) { return std::sqrt(.5f * (1.f + std::clamp(pan,-1.f,1.f))); }
void pan(Stereo& s, float p) { s.l *= panLeft(p); s.r *= panRight(p); }
float ratio(float semis) { return std::exp2(std::clamp(semis,-144.f,144.f) / 12.f); }
float filterCoef(float normalized, float sr) {
    return std::tan(pi * std::clamp(cutoffHz(normalized) / sr, .00002f, .43f));
}
float filterCoefHz(float hz, float sr) {
    return std::tan(pi * std::clamp(hz / sr, .00002f, .43f));
}
float sourceValue(const std::array<float,39>& src, const std::array<float,10>& lfoFade, const Mod& mod) {
    if (mod.source <= 0 || mod.source >= 39) return 0.f;
    const float x = src[mod.source];
    const float fade = (mod.source >= 6 && mod.source < 16) ? lfoFade[mod.source - 6] : 1.f;
    float aux = 1.f;
    if (mod.aux > 0 && mod.aux < 39) {
        aux = src[mod.aux];
        if (mod.aux >= 6 && mod.aux < 16) aux *= lfoFade[mod.aux - 6];
    }
    return (mod.bipolar ? 2.f * x - 1.f : x) * fade * mod.amount * aux;
}
bool oscHasSignal(const Osc& o) {
    return o.table != nullptr || o.sample != nullptr || o.kind == OscKind::Noise || !o.regions.empty();
}
float evalLfoCurve(const LFO& lfo, float phase) {
    const float x = unit(phase) * static_cast<float>(lfo.curve.size() - 1);
    const auto k = static_cast<size_t>(x);
    return mix(lfo.curve[k], lfo.curve[std::min(k + 1, lfo.curve.size() - 1)], x - static_cast<float>(k));
}

struct BiquadCoeffs { float b0{1}, b1{}, b2{}, a1{}, a2{}; };
BiquadCoeffs makeBiquad(int type, float freq, float gainDb, float Q, float sr) {
    // type: 0=LowShelf, 1=HighShelf, 2=Peaking, 3=HighPass, 4=LowPass
    const float fc = std::clamp(freq, 18.f, sr * 0.46f);
    const float w0 = 2.f * pi * fc / sr;
    const float cw = std::cos(w0);
    const float sw = std::sin(w0);
    const float q = std::clamp(Q, 0.35f, 12.f);
    const float A = std::pow(10.f, std::clamp(gainDb, -24.f, 24.f) / 40.f);
    const float alpha = sw / (2.f * q);
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a0 = 1.f, a1 = 0.f, a2 = 0.f;
    switch (type) {
        case 0: { // Low Shelf
            const float sq = 2.f * std::sqrt(A) * sw / (2.f * std::max(0.5f, q));
            b0 = A * ((A + 1.f) - (A - 1.f) * cw + sq);
            b1 = 2.f * A * ((A - 1.f) - (A + 1.f) * cw);
            b2 = A * ((A + 1.f) - (A - 1.f) * cw - sq);
            a0 = (A + 1.f) + (A - 1.f) * cw + sq;
            a1 = -2.f * ((A - 1.f) + (A + 1.f) * cw);
            a2 = (A + 1.f) + (A - 1.f) * cw - sq;
            break;
        }
        case 1: { // High Shelf
            const float sq = 2.f * std::sqrt(A) * sw / (2.f * std::max(0.5f, q));
            b0 = A * ((A + 1.f) + (A - 1.f) * cw + sq);
            b1 = -2.f * A * ((A - 1.f) + (A + 1.f) * cw);
            b2 = A * ((A + 1.f) + (A - 1.f) * cw - sq);
            a0 = (A + 1.f) - (A - 1.f) * cw + sq;
            a1 = 2.f * ((A - 1.f) - (A + 1.f) * cw);
            a2 = (A + 1.f) - (A - 1.f) * cw - sq;
            break;
        }
        case 2: { // Peaking EQ
            b0 = 1.f + alpha * A;
            b1 = -2.f * cw;
            b2 = 1.f - alpha * A;
            a0 = 1.f + alpha / A;
            a1 = -2.f * cw;
            a2 = 1.f - alpha / A;
            break;
        }
        case 3: { // High-Pass (Low Cut)
            b0 = (1.f + cw) * 0.5f;
            b1 = -(1.f + cw);
            b2 = (1.f + cw) * 0.5f;
            a0 = 1.f + alpha;
            a1 = -2.f * cw;
            a2 = 1.f - alpha;
            break;
        }
        case 4: { // Low-Pass (High Cut)
            b0 = (1.f - cw) * 0.5f;
            b1 = 1.f - cw;
            b2 = (1.f - cw) * 0.5f;
            a0 = 1.f + alpha;
            a1 = -2.f * cw;
            a2 = 1.f - alpha;
            break;
        }
    }
    const float inv = 1.f / std::max(std::abs(a0), 1.e-6f);
    return {b0 * inv, b1 * inv, b2 * inv, a1 * inv, a2 * inv};
}
} // namespace

float Engine::EnvelopeState::step(const Envelope& e, float dt)
{
    const float minTime = std::max(dt, 0.0005f);
    auto run = [&](float length) { progress = unit(progress + dt / std::max(length, minTime)); };
    switch (stage) {
        case Idle: return 0;
        case Attack:
            run(e.attack);
            value = std::pow(progress, e.attackCurve);
            if (progress >= 1.f) {
                stage = e.hold > 0.f ? Hold : Decay;
                progress = 0;
            }
            break;
        case Hold:
            run(e.hold);
            if (progress >= 1.f) { stage = Decay; progress = 0; }
            break;
        case Decay:
            run(e.decay);
            value = mix(e.sustain, 1.f, std::pow(1.f - progress, e.decayCurve));
            if (progress >= 1.f) { stage = Sustain; progress = 0; }
            break;
        case Sustain: value = e.sustain; break;
        case Release:
            run(e.release);
            value = releaseStart * std::pow(1.f - progress, e.releaseCurve);
            if (progress >= 1.f || value < 1.e-7f) { stage = Idle; value = 0; }
            break;
    }
    return value;
}

Stereo Engine::FilterState::run(Stereo in, const Filter& f, float g, float sr)
{
    constexpr unsigned mask = 4095;
    float result[2]{};
    const float reso = unit(f.resonance);
    const float wet = unit(f.wet);
    const int stages = std::clamp(f.stages, 1, 2);
    float vals[]{in.l, in.r};
    const float drive = 1.f + 7.f * unit(f.drive);
    const float invDriveRoot = f.drive > .0001f ? 1.f / std::sqrt(drive) : 1.f;

    if (f.mode == FilterMode::Comb) {
        const float back = std::clamp(sr / cutoffHz(f.cut), 1.f, static_cast<float>(mask - 1));
        const unsigned whole = static_cast<unsigned>(back);
        const float frac = back - static_cast<float>(whole);
        const unsigned idx0 = (cursor - whole) & mask;
        const unsigned idx1 = (cursor - whole - 1) & mask;
        const float fbGain = std::clamp(reso * .94f, 0.f, .94f);
        for (int c = 0; c < 2; ++c) {
            float x = vals[c];
            if (f.drive > .0001f) x = std::tanh(x * drive) * invDriveRoot;
            auto& line = ring[c];
            const float feedback = mix(line[idx0], line[idx1], frac);
            line[cursor & mask] = soft(x + feedback * fbGain);
            result[c] = mix(vals[c], .65f * (x + feedback), wet);
        }
        ++cursor;
        return {result[0], result[1]};
    }

    if (f.mode == FilterMode::Ladder) {
        // 4-pole Zero-Delay Feedback Moog/303 Ladder with internal stage saturation
        const float G = g / (1.f + g);
        const float G2 = G * G;
        const float G3 = G2 * G;
        const float G4 = G2 * G2;
        const float k = 3.92f * reso;
        const float comp = 1.f + 0.42f * k;
        const float invDen = 1.f / (1.f + k * G4);
        for (int c = 0; c < 2; ++c) {
            float x = vals[c];
            if (f.drive > .0001f) x = std::tanh(x * drive) * invDriveRoot;
            float& s0 = poles[c][0].one;
            float& s1 = poles[c][0].two;
            float& s2 = poles[c][1].one;
            float& s3 = poles[c][1].two;
            const float S = (1.f - G) * (G3 * s0 + G2 * s1 + G * s2 + s3);
            float u = (x * comp - k * S) * invDen;
            u = std::tanh(u * (1.f + 0.6f * unit(f.drive)));
            auto stage = [&](float inS, float& st) {
                const float v = (inS - st) * G;
                const float y = v + st;
                st = y + v;
                return y;
            };
            float y = stage(u, s0);
            y = stage(std::tanh(y), s1);
            y = stage(y, s2);
            y = stage(y, s3);
            result[c] = mix(vals[c], y, wet);
        }
        ++cursor;
        return {result[0], result[1]};
    }

    if (f.mode == FilterMode::Formant) {
        // Dual parallel resonant bandpass vowel filter (A -> E -> I -> O -> U)
        constexpr float f1v[5]{730.f, 530.f, 270.f, 570.f, 300.f};
        constexpr float f2v[5]{1090.f, 1840.f, 2290.f, 840.f, 870.f};
        const float seg = unit(f.cut) * 4.f;
        const int k = std::clamp(static_cast<int>(seg), 0, 3);
        const float t = seg - static_cast<float>(k);
        const float g1 = filterCoefHz(mix(f1v[k], f1v[k + 1], t), sr);
        const float g2 = filterCoefHz(mix(f2v[k], f2v[k + 1], t), sr);
        const float damp = mix(0.45f, 0.08f, reso);
        const float a1 = 1.f / (1.f + g1 * (g1 + damp));
        const float a2 = 1.f / (1.f + g2 * (g2 + damp));
        const float gainNorm = mix(1.0f, 0.42f, reso);
        for (int c = 0; c < 2; ++c) {
            float x = vals[c];
            if (f.drive > .0001f) x = std::tanh(x * drive) * invDriveRoot;
            auto& p1 = poles[c][0];
            const float b1 = a1 * (p1.one + g1 * (x - p1.two));
            const float l1 = p1.two + g1 * b1;
            p1.one = 2.f * b1 - p1.one;
            p1.two = 2.f * l1 - p1.two;

            auto& p2 = poles[c][1];
            const float b2 = a2 * (p2.one + g2 * (x - p2.two));
            const float l2 = p2.two + g2 * b2;
            p2.one = 2.f * b2 - p2.one;
            p2.two = 2.f * l2 - p2.two;

            const float y = std::tanh((b1 * 0.90f + b2 * 0.72f) * gainNorm * 1.35f);
            result[c] = mix(vals[c], y, wet);
        }
        ++cursor;
        return {result[0], result[1]};
    }

    float stageDamp[2]{2.f - 1.94f * reso, 2.f - 1.94f * reso};
    if (stages == 2) {
        stageDamp[0] = 1.414f - .65f * reso;
        stageDamp[1] = 2.f - 1.90f * reso;
    }
    float stageA[2]{
        1.f / (1.f + g * (g + stageDamp[0])),
        1.f / (1.f + g * (g + stageDamp[1]))
    };

    for (int c = 0; c < 2; ++c) {
        float x = vals[c];
        if (f.drive > .0001f) x = std::tanh(x * drive) * invDriveRoot;
        for (int stage = 0; stage < stages; ++stage) {
            auto& z = poles[c][stage];
            const float damp = stageDamp[stage];
            const float a = stageA[stage];
            const float b = a * (z.one + g * (x - z.two));
            const float low = z.two + g * b;
            const float high = x - damp * b - low;
            z.one = 2.f * b - z.one;
            z.two = 2.f * low - z.two;
            switch (f.mode) {
                case FilterMode::Low: x = low; break;
                case FilterMode::High: x = high; break;
                case FilterMode::Band: x = b; break;
                case FilterMode::Notch: x = high + low; break;
                case FilterMode::Peak: x = low - high; break;
                case FilterMode::Comb:
                case FilterMode::Ladder:
                case FilterMode::Formant: break;
            }
        }
        result[c] = mix(vals[c], x, wet);
    }
    ++cursor;
    return {result[0], result[1]};
}

void Engine::EffectState::clear()
{
    at = count = 0;
    for (auto& buf : fdn) std::fill(buf.begin(), buf.end(), 0.f);
    fdnAt = {};
    fdnLp = {};
    fdnDc = {};
    phase = impulse = lastIn = envelope = 0;
    bandEnv = {};
    gr = {};
    feedback = low = high = held = dc = xLow = xHigh = {};
    eqLo.clear();
    eqHi.clear();
    allpass = {};
    diff = {};
    filter = {};
}

Stereo Engine::EffectState::past(float frames) const
{
    if (delay.size() < 4) return {};
    frames = std::clamp(frames, 1.f, static_cast<float>(delay.size() - 2));
    const auto a = static_cast<size_t>(frames);
    if (a + 1 > count) return {};
    const auto i = (at + delay.size() - a) % delay.size();
    const auto j = (i + delay.size() - 1) % delay.size();
    const float frac = frames - static_cast<float>(a);
    Stereo value = delay[i] * (1.f - frac);
    return value += delay[j] * frac;
}

void Engine::EffectState::write(Stereo s)
{
    if (delay.empty()) return;
    delay[at] = s;
    if (++at == delay.size()) at = 0;
    count = std::min(count + 1, delay.size());
}

void Engine::recomputeModMask()
{
    modSourcesMask = 0;
    if (!p) return;
    for (int i = 0; i < 5; ++i) {
        const auto& o = p->osc[i];
        if (!o.enabled) continue;
        for (int w = 0; w < 2; ++w) {
            const auto& slot = o.warps[w];
            if (slot.source >= 0 && slot.source < 5 &&
                (slot.mode == Warp::FM || slot.mode == Warp::PD ||
                 slot.mode == Warp::AM || slot.mode == Warp::Ring)) {
                modSourcesMask |= (1u << slot.source);
            }
        }
    }
}

void Engine::prepare(double sampleRate)
{
    sr = static_cast<float>(std::clamp(sampleRate, 8000.0, 384000.0));
    dt = 1.f / sr;
    dcAlpha = std::clamp(1.f - std::exp(-2.f * pi * 20.f * dt), 1.e-5f, .1f);
    compAttack = 1.f - std::exp(-dt / .002f);
    gainSmooth = 1.f - std::exp(-dt / .01f);
    peakDecay = std::exp(-dt / .035f);
    stealDecay = std::exp(-dt / .002f);
    ottLowAlpha = std::clamp(1.f - std::exp(-2.f * pi * 180.f * dt), .0005f, .9f);
    ottHighAlpha = std::clamp(1.f - std::exp(-2.f * pi * 2500.f * dt), .001f, .9f);
    const auto fdnLen = static_cast<size_t>(sr * 0.10f) + 64;
    for (auto& effect : fx) {
        effect.delay.resize(static_cast<size_t>(sr * 2.05f) + 8);
        for (auto& buf : effect.fdn) buf.resize(fdnLen, 0.f);
    }
    reset(p);
}

void Engine::reset(const Patch* patch)
{
    p = patch;
    recomputeModMask();
    for (auto& v : voices) v = {};
    for (auto& e : fx) e.clear();
    if (p) {
        const auto fxCount = std::min(p->effects.size(), fxModel.size());
        std::copy_n(p->effects.begin(), fxCount, fxModel.begin());
    }
    antiClick = {};
    control = 0;
    peak = 0;
    liveVoices = 0;
    liveEnv = {};
    liveLfo = {};
    freeLfoPhase = {};
    liveLfoFade.fill(1.f);
    liveSources = {};
    pedal = false;
    heldCount = 0;
    glissFrom = -1;
    time = 0;
    const float m = p ? unit(p->master) : 0.f;
    outputGain = m * m * m * 1.8f;
}

void Engine::updatePatch(const Patch* patch)
{
    const Patch* prev = p;
    p = patch;
    recomputeModMask();
    if (!p) {
        reset(nullptr);
        return;
    }
    const auto fxCount = std::min(p->effects.size(), fxModel.size());
    for (size_t i = 0; i < fxCount; ++i) {
        if (!prev || i >= prev->effects.size() || prev->effects[i].kind != p->effects[i].kind)
            fx[i].clear();
    }
    for (size_t i = fxCount; i < fx.size(); ++i) fx[i].gr = {};
    std::copy_n(p->effects.begin(), fxCount, fxModel.begin());

    // Gracefully release voices beyond a reduced polyphony limit (prevents ghost voices)
    if (!prev || prev->polyphony != p->polyphony) heldCount = 0;
    const int limit = std::clamp(p->polyphony, 1, static_cast<int>(voices.size()));
    for (int i = limit; i < static_cast<int>(voices.size()); ++i) {
        if (voices[i].key >= 0) {
            voices[i].held = false;
            voices[i].sustained = false;
            for (auto& env : voices[i].envelope) env.release();
        }
    }

    // Re-sync sample pointers safely for playing voices if an oscillator's sample/regions changed
    for (auto& v : voices) {
        if (v.key < 0) continue;
        for (int i = 0; i < 5; ++i) {
            const auto& o = p->osc[i];
            if (!prev || prev->osc[i].sample.get() != o.sample.get() ||
                prev->osc[i].kind != o.kind || prev->osc[i].regions.size() != o.regions.size()) {
                selectSample(v, i);
            }
        }
    }
    control = 0;
}

float Engine::rng()
{
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    return static_cast<float>(random >> 8) * (1.f / 16777216.f);
}

Engine::Voice& Engine::allocate(int key)
{
    const int limit = std::clamp(p->polyphony, 1, static_cast<int>(voices.size()));
    auto* voice = &voices[0];
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[i];
        if (v.key < 0) return v;
        const bool vRel = v.envelope[0].stage == EnvelopeState::Release;
        const bool bestRel = voice->envelope[0].stage == EnvelopeState::Release;
        const bool vSameRel = vRel && v.key == key;
        const bool bestSameRel = bestRel && voice->key == key;
        if ((vSameRel && !bestSameRel) ||
            (vSameRel == bestSameRel && vRel && !bestRel) ||
            (vSameRel == bestSameRel && vRel == bestRel && v.age < voice->age))
            voice = &v;
    }
    return *voice;
}

void Engine::selectSample(Voice& v, int i)
{
    const auto& o = p->osc[i];
    auto& s = v.osc[i];
    s.sample = o.sample.get();
    s.root = o.root;
    s.regionGain = 1.f;
    s.regionTune = 0.f;
    s.regionLoop = false;
    s.regionLoopStart = 0;
    s.regionLoopEnd = 0;
    if (o.kind == OscKind::Multisample) {
        const int vel = static_cast<int>(std::lround(v.velocity * 127.f));
        for (const auto& r : o.regions) {
            if (v.key < r.lowKey || v.key > r.highKey || vel < r.lowVelocity || vel > r.highVelocity) continue;
            s.sample = r.audio.get();
            s.root = r.root;
            s.regionGain = r.gain * mix(1.f, std::sqrt(v.velocity), r.velocity);
            s.regionTune = r.tune;
            s.regionLoop = r.loop;
            s.regionLoopStart = r.loopStart;
            s.regionLoopEnd = r.loopEnd;
            break;
        }
    }
    if (s.sample && !s.sample->left.empty())
        s.cursor = (o.kind == OscKind::Noise ? wrap(o.phase + o.randomPhase * rng()) : o.start)
                 * static_cast<double>(s.sample->left.size() - 1);
}

void Engine::begin(Voice& v, int key, int id, int channel, float velocity, float from, float tuning)
{
    // Anti-click crossfade residual when stealing an audible voice
    if (v.key >= 0 && v.envelope[0].stage != EnvelopeState::Idle) {
        antiClick += v.lastOut;
    }
    v = {};
    v.key = key; v.id = id; v.channel = channel; v.velocity = unit(velocity);
    v.tuning = std::clamp(tuning, -48.f, 48.f);
    v.noteFloat = from < 0 ? static_cast<float>(key) : from;
    v.age = ++voiceAge;
    v.held = true;
    v.random1 = rng(); v.random2 = rng();
    v.env = p->env;
    for (auto& env : v.envelope) env.start();
    for (int i = 0; i < 5; ++i) {
        const auto& o = p->osc[i];
        auto& s = v.osc[i];
        for (int j = 0; j < 16; ++j)
            s.phase[j] = wrap(o.phase + (o.randomPhase > 0 ? o.randomPhase * (rng() - .5f) : 0.f));
        selectSample(v, i);
    }
    for (int i = 0; i < 10; ++i) v.lfoPhase[i] = p->lfos[i].phase;
    control = 0;
}

void Engine::noteOn(int note, int id, int channel, float velocity, float tuning)
{
    if (!p || note < 0 || note > 127) return;
    if (velocity <= 0) { noteOff(note, id, channel, 0); return; }
    if (p->polyphony == 1) {
        if (heldCount == static_cast<int>(held.size())) {
            std::move(held.begin()+1, held.end(), held.begin());
            --heldCount;
        }
        held[heldCount++] = {note, id, channel, velocity, tuning};
        auto& voice = voices[0];
        if (p->legato && voice.key >= 0 && voice.held) {
            voice.key = note; voice.id = id; voice.channel = channel;
            voice.velocity = unit(velocity); voice.tuning = std::clamp(tuning, -48.f, 48.f);
            glissFrom = static_cast<float>(note);
            control = 0;
            return;
        }
    }
    bool shouldGlide = false;
    if (p->glide > .0001f && glissFrom >= 0.f) {
        if (p->glideAlways || p->polyphony == 1) {
            shouldGlide = true;
        } else {
            // In poly mode without Always, only glide when legato from an already-held note (>15ms old)
            for (const auto& v : voices) {
                if (v.key >= 0 && v.held && v.seconds > 0.015f) { shouldGlide = true; break; }
            }
        }
    }
    auto& voice = allocate(note);
    begin(voice, note, id, channel, velocity, shouldGlide ? glissFrom : -1.f, tuning);
    glissFrom = static_cast<float>(note);
}

void Engine::noteOff(int note, int id, int channel, float velocity)
{
    if (!p) return;
    if (heldCount > 0) {
        for (int i = heldCount-1; i >= 0; --i) {
            const auto& n = held[i];
            if (channel != n.channel || (id >= 0 && n.id >= 0 ? id != n.id : note != n.key)) continue;
            std::move(held.begin()+i+1, held.begin()+heldCount, held.begin()+i);
            --heldCount;
            break;
        }
    }
    for (auto& v : voices) {
        if (v.key < 0 || !v.held || v.channel != channel || (id >= 0 && v.id >= 0 ? v.id != id : v.key != note)) continue;
        if (p->polyphony == 1 && heldCount > 0 && &v == &voices[0]) {
            auto n = held[heldCount-1];
            if (p->legato) {
                v.key = n.key; v.id = n.id; v.channel = n.channel;
                v.velocity = unit(n.velocity); v.tuning = std::clamp(n.tuning, -48.f, 48.f);
            } else {
                begin(v, n.key, n.id, n.channel, n.velocity, v.noteFloat, n.tuning);
            }
            glissFrom = static_cast<float>(n.key);
            control = 0;
            return;
        }
        v.held = false;
        v.releaseVelocity = unit(velocity);
        v.sustained = pedal;
        if (!pedal) for (auto& env : v.envelope) env.release();
    }
}

void Engine::polyPressure(int note, int id, int channel, float pressure)
{
    for (auto& v : voices)
        if (v.key >= 0 && v.channel == channel && (id >= 0 && v.id >= 0 ? v.id == id : v.key == note))
            v.aftertouch = unit(pressure);
}

void Engine::updateVoice(Voice& v, const Parameters& params, float tempo)
{
    using M = ModTarget;
    auto& s = v.sources;
    s[1] = params[ModWheel];
    for (int i = 0; i < 4; ++i) s[2+i] = v.envelope[i].value;
    for (int i = 0; i < 10; ++i) {
        const auto& lfo = p->lfos[i];
        const float hz = lfo.rate * (lfo.synced ? tempo / 60.f : 1.f);
        const float phase = lfo.free ? wrap(freeLfoPhase[i] + lfo.phase) :
                            lfo.oneShot ? std::min(1.f, v.lfoPhase[i]) : wrap(v.lfoPhase[i]);
        const float elapsed = v.seconds - lfo.delay;
        const float fade = elapsed < 0 ? 0.f : lfo.rise > 0 ? unit(elapsed / lfo.rise) : 1.f;
        v.lfoFade[i] = fade;
        s[6+i] = evalLfoCurve(lfo, phase);
        v.lfoIncrement[i] = hz * dt;
    }
    s[16] = v.velocity; s[17] = v.key / 127.f; s[18] = params[Pressure]; s[19] = v.aftertouch;
    s[20] = unit(.5f+.5f*(v.osc[3].previous.l + v.osc[3].previous.r));
    s[21] = v.random1; s[22] = v.random2; s[23] = v.age & 1; s[24] = (v.age >> 1) & 1;
    for (int i = 0; i < 8; ++i) s[25+i] = params[Macro1+i];
    s[33] = params[PitchBend]; s[37] = v.releaseVelocity; s[38] = 1.f;
    v.env = p->env;
    v.modelFilter = p->filters;
    std::array<float,5> level, semis, balance, frame, detune, width;
    float tune = p->tuning + v.tuning;
    v.amp = 1;
    v.master = p->master;
    constexpr std::array<Param,5> levels{OscA,OscB,OscC,Noise,Sub};
    for (int i = 0; i < 5; ++i) {
        const auto& o = p->osc[i];
        level[i] = o.level;
        semis[i] = o.pitch;
        balance[i] = o.pan;
        frame[i] = o.position + (i < 3 ? (params[PositionA+i]-.5f)*2.f : 0);
        detune[i] = o.detune; width[i] = o.width;
        for (int w = 0; w < 2; ++w) v.osc[i].warp[w] = o.warps[w].amount;
    }
    for (const auto& m : p->mods) {
        const float a = sourceValue(s, v.lfoFade, m);
        const int i = m.index;
        if (i < 0) continue;
        if (i < 5) {
            switch (m.target) {
                case M::Level: level[i] += a; break;
                case M::Pan: balance[i] += a; break;
                case M::Pitch: semis[i] += a; break;
                case M::Position: frame[i] += a; break;
                case M::Warp1: v.osc[i].warp[0] += a; break;
                case M::Warp2: v.osc[i].warp[1] += a; break;
                case M::Detune: detune[i] += a; break;
                case M::Width: width[i] += a; break;
                default: break;
            }
        }
        if (i < 2) {
            auto& f = v.modelFilter[i];
            switch (m.target) {
                case M::Cutoff: f.cut += a; break;
                case M::Resonance: f.resonance += a; break;
                case M::Drive: f.drive += a; break;
                case M::FilterMix: f.wet += a; break;
                default: break;
            }
        }
        if (i < 4) {
            auto& e = v.env[i];
            switch (m.target) {
                case M::Attack: e.attack += a * 2.f; break;
                case M::Decay: e.decay += a * 3.f; break;
                case M::Sustain: e.sustain += a; break;
                case M::Release: e.release += a * 3.f; break;
                default: break;
            }
        }
        if (m.target == M::LfoRate && i < 10) v.lfoIncrement[i] *= std::exp2(std::clamp(a,-1.f,1.f)*5.f);
        if (m.target == M::Tuning) tune += a;
        if (m.target == M::Amp) v.amp += a;
        if (m.target == M::Master) v.master += a;
    }
    const float bend = 2.f * params[PitchBend] - 1.f;
    tune += bend * (bend >= 0 ? p->bendUp : p->bendDown);
    auto timeTrim = [&](Param id) { return std::exp2(6.f*(params[id]-.5f)); };
    v.env[0].attack *= timeTrim(Attack);
    v.env[0].decay *= timeTrim(Decay);
    v.env[0].sustain += 2.f * (params[Sustain]-.5f);
    v.env[0].release *= timeTrim(Release);
    for (auto& e : v.env) e.sustain = unit(e.sustain);
    for (int i = 0; i < 2; ++i) {
        auto& f = v.modelFilter[i];
        const float delta = params[Cutoff] - .5f;
        if (!f.enabled && i == 0 && delta < -.0005f) { f.enabled = true; f.cut = 1.f; }
        f.cut = unit(f.cut + delta * 1.5f + f.keytrack * (v.noteFloat - 60.f) / 137.f);
        f.resonance = unit(f.resonance + 2.f * (params[Resonance]-.5f));
        v.coef[i] = filterCoef(f.cut,sr);
    }
    for (int i = 0; i < 5; ++i) {
        const auto& o = p->osc[i]; auto& d = v.osc[i];
        const bool needed = o.enabled || ((modSourcesMask & (1u << i)) != 0 && oscHasSignal(o));
        if (!needed) continue;
        d.gain = square(unit(level[i])) * 2.f * params[levels[i]] * d.regionGain;
        const float pitch = (o.tracking ? v.noteFloat : 60.f) + semis[i] + tune + d.regionTune;
        d.sampleStep = d.sample ? static_cast<float>(d.sample->rate * dt) * ratio(pitch - d.root)
                                : ratio(pitch - 60.f);
        if (o.table) d.frame = unit(frame[i]) * (o.table->frames - 1);
        const int unison = std::clamp(o.unison, 1, 16);
        for (int j = 0; j < unison; ++j) {
            const float cross = unison == 1 ? 0 : 2.f * j / (unison - 1) - 1.f;
            const float diff = cross * std::sqrt(unit(detune[i])) * o.range * .5f;
            const float hz = 440.f * ratio(pitch - 69.f + diff + (j%2 ? o.stack : 0));
            d.step[j] = std::min(.49f,hz*dt);
            const float spread = std::clamp(balance[i] + cross * unit(width[i]),-1.f,1.f);
            const float weight = unison == 1 ? 1.f :
                mix(1.f, 1.35f - .65f * std::abs(cross), o.blend) / std::sqrt(static_cast<float>(unison));
            d.left[j] = weight * panLeft(spread);
            d.right[j] = weight * panRight(spread);
            const float w0 = o.warps[0].mode != Warp::Off ? std::abs(d.warp[0]) : 0.f;
            const float w1 = o.warps[1].mode != Warp::Off ? std::abs(d.warp[1]) : 0.f;
            const float mod = 1.f + 5.f * (w0 + w1);
            const float h = sr * .45f / std::max(hz*mod,1.f);
            d.band[j] = h >= 1024.f ? 0 : std::clamp(1+static_cast<int>(std::ceil(std::log2(512.f / h))),1,tableBands-1);
        }
        if (!o.table) { d.left[0] = panLeft(balance[i]); d.right[0] = panRight(balance[i]); }
    }
}

Stereo Engine::sampleAt(const Audio& sample, double x)
{
    if (sample.left.empty() || x < 0 || x >= sample.left.size()) return {};
    const auto a = static_cast<size_t>(x);
    const auto b = std::min(a+1,sample.left.size()-1);
    const auto frac = static_cast<float>(x-a);
    const float l = mix(sample.left[a],sample.left[b],frac);
    return {l, sample.right.empty() ? l : mix(sample.right[a],sample.right[b],frac)};
}

Stereo Engine::oscSample(Voice& v, int i)
{
    auto& d = v.osc[i];
    const auto& o = p->osc[i];
    auto modulator = [&](int index) {
        if (index < 0 || index >= 5) return 0.f;
        const auto s = v.osc[index].previous;
        return std::clamp((s.l + s.r)*.7071f,-2.f,2.f);
    };
    Stereo value{};
    if (o.table) {
        const int unison = std::clamp(o.unison, 1, 16);
        const float srScale = std::clamp(44100.f * dt, .1f, 2.f);
        for (int j = 0; j < unison; ++j) {
            float phase = d.phase[j];
            for (int w = 0; w < 2; ++w) {
                const auto& warp = o.warps[w];
                const float a = std::clamp(d.warp[w],-1.f,1.f);
                if (std::abs(a) < .0001f) continue;
                switch (warp.mode) {
                    case Warp::Sync: phase = wrap(phase*(1.f + 7.f*std::abs(a))); break;
                    case Warp::BendUp: phase = mix(phase,phase*phase,std::abs(a)); break;
                    case Warp::BendDown: phase = mix(phase,1.f-square(1.f-phase),std::abs(a)); break;
                    case Warp::BendBoth: phase += a*.15f*std::sin(2.f*pi*phase); break;
                    case Warp::Pulse: {
                        const float m = std::clamp(.5f+.47f*a,.03f,.97f);
                        phase = phase < m ? phase*.5f/m : .5f + (phase-m)*.5f/(1.f-m);
                        break;
                    }
                    case Warp::Asym: phase = mix(phase,wrap(phase+phase*(1.f-phase)),a); break;
                    case Warp::Mirror: phase = mix(phase,1.f-std::abs(2.f*phase-1.f),std::abs(a)); break;
                    case Warp::Quantize: {
                        const float q = 2.f + 62.f * (1.f - std::abs(a));
                        phase = std::floor(phase*q)/q;
                        break;
                    }
                    case Warp::FM: phase += modulator(warp.source) * a * (.12f + .58f*std::abs(a)); break;
                    case Warp::PD: phase += .43f * modulator(warp.source) * a; break;
                    default: break;
                }
                phase = wrap(phase);
            }
            float y = o.table->at(phase,d.frame,d.band[j]);
            for (int w = 0; w < 2; ++w) {
                const auto& warp = o.warps[w];
                const float a = unit(std::abs(d.warp[w]));
                if (a < .0001f) continue;
                switch (warp.mode) {
                    case Warp::AM: y *= mix(1.f,.5f+.5f*modulator(warp.source),a); break;
                    case Warp::Ring: y *= mix(1.f,modulator(warp.source),a); break;
                    case Warp::EvenOdd: y += a * .75f * o.table->at(wrap(2.f*phase),d.frame,d.band[j]); break;
                    case Warp::Tube: y = mix(y,std::tanh(y*(1.f+9.f*a)),a); break;
                    case Warp::Fold: y = mix(y,std::sin(y*(1.f+7.f*a)),a); break;
                    case Warp::Lowpass: {
                        const float alpha = std::clamp((.2f - .18f*a) * srScale, .002f, .95f);
                        d.smooth[j] += alpha * (y - d.smooth[j]);
                        y = mix(y,d.smooth[j],a);
                        break;
                    }
                    default: break;
                }
            }
            value += {y*d.left[j],y*d.right[j]};
            d.phase[j] = wrap(d.phase[j] + d.step[j]);
        }
    } else if (d.sample && !d.sample->left.empty() && o.kind == OscKind::Granular) {
        const auto len = static_cast<double>(d.sample->left.size());
        d.grainClock -= dt;
        if (d.grainClock <= 0.f) {
            for (auto& g : d.grains) {
                if (g.length > g.age) continue;
                g.age = 0;
                g.length = o.grainLength * mix(.75f,1.25f,rng());
                g.pan = o.grainPan * (2.f*rng()-1.f);
                g.step = d.sampleStep;
                g.pos = std::fmod(d.cursor + rng()*o.grainJitter*len, len);
                if (g.pos < 0) g.pos += len;
                break;
            }
            d.grainClock = std::max(.015f, o.grainLength / std::max(1.5f,o.density*.4f));
        }
        for (auto& g : d.grains) {
            if (g.age >= g.length) continue;
            auto sample = sampleAt(*d.sample,g.pos);
            pan(sample,g.pan);
            const float x = g.age / g.length;
            value += sample * (4.f * x * (1.f-x) * .55f);
            g.age += dt;
            g.pos += g.step;
            if (g.pos >= len) g.pos = std::fmod(g.pos, len);
        }
        d.cursor += d.sampleStep * o.scan * .2;
        const auto lo = std::min(o.loopStart,o.loopEnd) * (len - 1.0);
        const auto hi = std::max(o.loopStart,o.loopEnd) * (len - 1.0);
        if (d.cursor > hi) d.cursor = lo;
        if (d.cursor < lo) d.cursor = hi;
    } else if (d.sample && !d.sample->left.empty()) {
        value = sampleAt(*d.sample,d.cursor);
        d.cursor += d.sampleStep*d.direction;
        const bool hasRegionLoop = d.regionLoop && d.regionLoopEnd > d.regionLoopStart + 2 &&
                                   d.regionLoopEnd <= d.sample->left.size();
        const bool hasSampleLoop = d.sample->loopEnd > d.sample->loopStart + 2 &&
                                   d.sample->loopEnd <= d.sample->left.size();
        const double loopEnd = hasRegionLoop ? static_cast<double>(d.regionLoopEnd) :
            hasSampleLoop ? static_cast<double>(d.sample->loopEnd) :
            o.loopEnd * static_cast<double>(d.sample->left.size());
        const double loopStart = hasRegionLoop ? static_cast<double>(d.regionLoopStart) :
            hasSampleLoop ? static_cast<double>(d.sample->loopStart) :
            o.loopStart * static_cast<double>(d.sample->left.size());
        const bool shouldLoop = o.loop || hasRegionLoop || (o.kind == OscKind::Multisample && hasSampleLoop);
        if (shouldLoop && loopEnd > loopStart + 2.0) {
            if (d.cursor >= loopEnd) {
                d.cursor = o.pingPong ? std::max(loopStart,loopEnd-(d.cursor-loopEnd)-1.0) :
                    loopStart+std::fmod(d.cursor-loopStart,loopEnd-loopStart);
                if (o.pingPong) d.direction = -1;
            } else if (d.direction < 0 && d.cursor < loopStart) {
                d.cursor = std::min(loopEnd-1.0,2.0*loopStart-d.cursor);
                d.direction = 1;
            }
        }
    } else if (o.kind == OscKind::Noise) {
        // Sample-rate-independent pitched S&H + 3-pole Paul Kellet Pink approximation
        const float rate = std::clamp(d.sampleStep * (44100.f * dt), 0.002f, 1.f);
        d.noiseClock += rate;
        if (d.noiseClock >= 1.f || rate >= 0.999f) {
            d.noiseClock = rate >= 0.999f ? 0.f : wrap(d.noiseClock);
            const float white = rng() * 2.f - 1.f;
            if (o.pink) {
                const float sc = std::clamp(44100.f * dt, 0.1f, 2.f);
                const float a0 = std::clamp(0.00235f * sc, 0.0002f, 0.5f);
                const float a1 = std::clamp(0.0391f * sc, 0.001f, 0.6f);
                const float a2 = std::clamp(0.312f * sc, 0.01f, 0.85f);
                d.pink  += a0 * (white - d.pink);
                d.pink1 += a1 * (white - d.pink1);
                d.pink2 += a2 * (white - d.pink2);
                d.noiseHold = std::clamp((d.pink * 1.4f + d.pink1 * 0.9f + d.pink2 * 0.5f + white * 0.12f) * 1.15f, -1.5f, 1.5f);
            } else {
                d.noiseHold = white;
            }
        }
        value = {d.noiseHold, d.noiseHold};
    }
    if (!o.table) {
        for (int w = 0; w < 2; ++w) {
            const auto& warp = o.warps[w]; const float a = unit(std::abs(d.warp[w]));
            if (warp.mode == Warp::AM) value = value * mix(1.f,.5f+.5f*modulator(warp.source),a);
            if (warp.mode == Warp::Ring) value = value * mix(1.f,modulator(warp.source),a);
            if (warp.mode == Warp::Fold) value = {std::sin(value.l*(1+6*a)),std::sin(value.r*(1+6*a))};
            if (warp.mode == Warp::FM || warp.mode == Warp::PD)
                d.cursor = std::max(0.0,d.cursor + d.sampleStep * modulator(warp.source) * a * .3f);
        }
        value.l *= d.left[0]; value.r *= d.right[0];
    }
    return value;
}

Stereo Engine::effect(Stereo in, const Effect& e, EffectState& s, float tempo)
{
    if (!e.enabled) { s.gr = {}; return in; }
    const float wet = unit(e.wet);
    if (wet < .00001f) {
        s.gr = {};
        if (!s.count) return in;
        if (e.kind != FxKind::Delay && e.kind != FxKind::Reverb &&
            e.kind != FxKind::Chorus && e.kind != FxKind::Flanger) return in;
    }
    Stereo out = in;
    switch (e.kind) {
        case FxKind::Distortion: {
            const float gain = 1.f + 24.f * square(unit(e.drive));
            auto curve = [&](float x) {
                if (e.variant == 2) return std::tanh(gain * (x > 0 ? .55f : 1.f) * x);
                if (e.variant == 3) return std::clamp(gain*x,-1.f,1.f);
                if (e.variant == 4) return std::sin(gain*x);
                return std::tanh(gain*x);
            };
            if (e.variant == 1) {
                s.phase += 1.f / (1.f + 23.f * unit(e.drive) * (sr / 44100.f));
                if (s.phase >= 1.f) { s.phase = wrap(s.phase); s.held = in; }
                out = s.held;
            } else out = {curve(in.l),curve(in.r)};
            if (e.filter.enabled) {
                out = s.filter.run(out, e.filter, filterCoef(e.filter.cut, sr), sr);
            }
            break;
        }
        case FxKind::Delay: {
            const float clock = e.sync ? 120.f / tempo : 1.f;
            const auto l = s.past(std::clamp(e.time*clock,.004f,2.f)*sr);
            const auto r = s.past(std::clamp(e.timeR*clock,.004f,2.f)*sr);
            const float f = std::clamp(e.feedback,-.89f,.89f);
            Stereo y{l.l, r.r};
            // Feedback lowpass tape damping
            const float damp = unit(e.damp);
            if (damp > 0.01f) {
                const float cut = mix(18000.f, 650.f, std::sqrt(damp));
                const float alpha = std::clamp(1.f - std::exp(-2.f * pi * cut * dt), 0.002f, 0.99f);
                s.low.l += alpha * (y.l - s.low.l);
                s.low.r += alpha * (y.r - s.low.r);
                y = s.low;
            }
            s.write({softLimit(in.l + (e.variant ? y.r : y.l)*f),
                     softLimit(in.r + (e.variant ? y.l : y.r)*f)});
            return {in.l+wet*y.l,in.r+wet*y.r};
        }
        case FxKind::Reverb: {
            // Pre-delay + 2-stage input diffusion + 4-channel modulated Hadamard FDN
            s.write(in);
            const Stereo pre = e.preDelay > 0.001f
                ? s.past(std::clamp(e.preDelay, 0.001f, 0.25f) * sr)
                : in;
            constexpr float gDiff = 0.52f;
            Stereo diffused = pre;
            for (int st = 0; st < 2; ++st) {
                const float dl = s.diff[st].l - gDiff * diffused.l;
                s.diff[st].l = diffused.l + gDiff * dl;
                diffused.l = dl;
                const float dr = s.diff[st].r - gDiff * diffused.r;
                s.diff[st].r = diffused.r + gDiff * dr;
                diffused.r = dr;
            }
            s.phase = wrap(s.phase + 0.37f * dt);
            const float angle = 2.f * pi * s.phase;
            const float mod0 = std::sin(angle) * 0.00055f;
            const float mod1 = std::cos(angle) * 0.00055f;
            constexpr float lengths[4]{0.0297f, 0.0371f, 0.0437f, 0.0531f};
            const float mods[4]{mod0, mod1, -mod0, -mod1};
            const float dampCut = mix(14000.f, 1100.f, unit(e.damp));
            const float lpAlpha = std::clamp(1.f - std::exp(-2.f * pi * dampCut * dt), 0.004f, 0.99f);
            const float decay = std::max(0.15f, e.time);

            float d[4]{};
            for (int k = 0; k < 4; ++k) {
                const auto& buf = s.fdn[k];
                const size_t sz = buf.size();
                if (sz < 8) continue;
                const float frames = std::clamp((lengths[k] + mods[k]) * sr, 1.f, static_cast<float>(sz - 3));
                const auto whole = static_cast<size_t>(frames);
                const float frac = frames - static_cast<float>(whole);
                const size_t i0 = (s.fdnAt[k] + sz - whole) % sz;
                const size_t i1 = (i0 + sz - 1) % sz;
                float val = mix(buf[i0], buf[i1], frac);
                // Per-line high-cut damping + sample-rate-independent DC blocker
                s.fdnLp[k] += lpAlpha * (val - s.fdnLp[k]);
                s.fdnDc[k] += dcAlpha * (s.fdnLp[k] - s.fdnDc[k]);
                const float g = std::clamp(std::pow(10.f, -3.f * lengths[k] / decay), 0.12f, 0.968f);
                d[k] = (s.fdnLp[k] - s.fdnDc[k]) * g;
            }
            // Orthonormal 4x4 Hadamard feedback matrix
            const float h[4]{
                0.5f * (d[0] + d[1] + d[2] + d[3]),
                0.5f * (d[0] - d[1] + d[2] - d[3]),
                0.5f * (d[0] + d[1] - d[2] - d[3]),
                0.5f * (d[0] - d[1] - d[2] + d[3]),
            };
            const float inj[4]{diffused.l * 0.55f, diffused.r * 0.55f, diffused.l * 0.45f, -diffused.r * 0.45f};
            for (int k = 0; k < 4; ++k) {
                auto& buf = s.fdn[k];
                if (buf.empty()) continue;
                buf[s.fdnAt[k]] = softLimit(inj[k] + h[k]);
                if (++s.fdnAt[k] >= buf.size()) s.fdnAt[k] = 0;
            }
            const Stereo y{(d[0] + d[2]) * 0.58f, (d[1] + d[3]) * 0.58f};
            const float mono = .5f * (y.l + y.r);
            return {in.l * (1.f - .35f * wet) + wet * mix(mono, y.l, unit(e.width)),
                    in.r * (1.f - .35f * wet) + wet * mix(mono, y.r, unit(e.width))};
        }
        case FxKind::Chorus:
        case FxKind::Flanger: {
            const float angle = 2.f*pi*s.phase;
            s.phase = wrap(s.phase+std::clamp(e.rate,.01f,30.f)*dt);
            if (e.kind == FxKind::Chorus && e.variant == 1) {
                // 4-voice Hyper / Dimension expander
                const float base = std::max(0.006f, e.time);
                const float d = unit(e.depth);
                const auto t1 = s.past(std::max(1.f, base*sr*(0.75f + 0.45f*d*std::sin(angle))));
                const auto t2 = s.past(std::max(1.f, base*sr*(0.92f + 0.45f*d*std::cos(angle))));
                const auto t3 = s.past(std::max(1.f, base*sr*(1.18f - 0.40f*d*std::sin(angle + 1.1f))));
                const auto t4 = s.past(std::max(1.f, base*sr*(1.41f - 0.40f*d*std::cos(angle + 1.1f))));
                out = {(t1.l + t3.r + 0.7f*t2.r) * 0.40f, (t2.r + t4.l + 0.7f*t1.l) * 0.40f};
                s.write({softLimit(in.l + 0.12f*out.r), softLimit(in.r + 0.12f*out.l)});
            } else {
                const auto a = s.past(std::max(1.f,e.time*sr*(1.f+.8f*unit(e.depth)*std::sin(angle))));
                const auto b = s.past(std::max(1.f,e.time*sr*(1.f+.8f*unit(e.depth)*std::cos(angle))));
                out = {a.l,b.r};
                const float feedback = std::clamp(e.feedback,-.8f,.8f);
                s.write({softLimit(in.l + feedback*out.l), softLimit(in.r + feedback*out.r)});
                if (e.kind == FxKind::Flanger) return {in.l+wet*.7f*out.l,in.r+wet*.7f*out.r};
            }
            break;
        }
        case FxKind::Phaser: {
            const float angle = 2.f*pi*s.phase;
            s.phase = wrap(s.phase + std::clamp(e.rate,.01f,30.f)*dt);
            float input[]{in.l,in.r}, result[2]{};
            const float base = unit(e.frequency);
            const float fb = std::clamp(e.feedback, -.75f, .75f);
            float fbVals[]{s.feedback.l, s.feedback.r};
            for (int c = 0; c < 2; ++c) {
                const float g = filterCoef(base + .27f*unit(e.depth)*std::sin(angle + c*.7f),sr);
                const float a = (1.f-g)/(1.f+g);
                float x = softLimit(input[c] + fb * fbVals[c]);
                for (auto& z : s.allpass[c]) {
                    const float y = z - a*x;
                    z = x + a*y;
                    x = y;
                }
                fbVals[c] = x;
                result[c] = .5f * (input[c]+x);
            }
            s.feedback = {fbVals[0], fbVals[1]};
            out = {result[0],result[1]};
            break;
        }
        case FxKind::Compressor: {
            const float release = 1.f - std::exp(-dt / std::max(.01f, e.time));
            const float threshold = db(std::clamp(e.frequency,-60.f,0.f));
            const float invRatio = 1.f - 1.f / std::clamp(e.depth, 1.f, 20.f);
            if (e.variant == 1) {
                // 3-band OTT-style upward + downward multiband compressor
                s.xLow.l += ottLowAlpha * (in.l - s.xLow.l);
                s.xLow.r += ottLowAlpha * (in.r - s.xLow.r);
                s.xHigh.l += ottHighAlpha * (in.l - s.xHigh.l);
                s.xHigh.r += ottHighAlpha * (in.r - s.xHigh.r);
                const Stereo bLow = s.xLow;
                const Stereo bHigh{in.l - s.xHigh.l, in.r - s.xHigh.r};
                const Stereo bMid{s.xHigh.l - s.xLow.l, s.xHigh.r - s.xLow.r};
                const std::array<Stereo,3> bands{bLow, bMid, bHigh};
                constexpr float bandBoost[3]{1.05f, 1.0f, 1.18f};
                Stereo sum{};
                for (int b = 0; b < 3; ++b) {
                    const float mag = std::max(std::abs(bands[b].l), std::abs(bands[b].r));
                    s.bandEnv[b] += (mag - s.bandEnv[b]) * (mag > s.bandEnv[b] ? compAttack : release);
                    const float env = std::max(s.bandEnv[b], 1.e-4f);
                    float gain = 1.f;
                    if (env > threshold) {
                        gain = std::pow(threshold / env, invRatio);
                    } else if (env < threshold * 0.45f) {
                        // Upward OTT lift capped at +10dB, smoothly gated below -54dB so silent tails stay clean
                        const float gate = unit((env - 0.0004f) / 0.0025f);
                        const float lift = std::min(3.16f, std::pow((threshold * 0.45f) / env, 0.38f));
                        gain = mix(1.f, lift, gate);
                    }
                    // Normalized telemetry: 0..1 activity (compression down or upward lift)
                    const float grMag = mag > 1.e-4f ? std::clamp(std::abs(std::log2(std::max(gain, 0.05f))) * 0.45f, 0.f, 1.f) : 0.f;
                    s.gr[b] = std::max(grMag, s.gr[b] * peakDecay);
                    sum += bands[b] * (gain * bandBoost[b]);
                }
                out = sum * db(e.gain);
            } else {
                const float x = std::max(std::abs(in.l),std::abs(in.r));
                s.envelope += (x-s.envelope) * (x > s.envelope ? compAttack : release);
                const float amount = s.envelope > threshold ?
                    std::pow(threshold / s.envelope, invRatio) : 1.f;
                const float grNorm = std::clamp(1.f - amount, 0.f, 1.f);
                s.gr[0] = std::max(grNorm, s.gr[0] * peakDecay);
                s.gr[1] = s.gr[2] = 0.f;
                out = in * (amount * db(e.gain));
            }
            break;
        }
        case FxKind::EQ: {
            // True 2-band RBJ Biquad EQ (Band 1: LowShelf/HighPass/Peak, Band 2: HighShelf/LowPass/Peak)
            const int loMode = ((e.variant % 3) + 3) % 3;
            const int hiMode = (((e.variant / 3) % 3) + 3) % 3;
            const float q = 0.65f + 5.0f * unit(e.resonance) * unit(e.resonance);
            auto runBq = [](Stereo x, const BiquadCoeffs& c, BiquadState& st) -> Stereo {
                const float yl = c.b0 * x.l + st.z1[0];
                st.z1[0] = c.b1 * x.l - c.a1 * yl + st.z2[0];
                st.z2[0] = c.b2 * x.l - c.a2 * yl;
                const float yr = c.b0 * x.r + st.z1[1];
                st.z1[1] = c.b1 * x.r - c.a1 * yr + st.z2[1];
                st.z2[1] = c.b2 * x.r - c.a2 * yr;
                return {yl, yr};
            };
            const float shelfQ = 0.50f + 1.5f * unit(e.resonance);
            Stereo y = in;
            if (loMode == 1 || std::abs(e.gain) > 0.05f) {
                const int bqType = loMode == 1 ? 3 : loMode == 2 ? 2 : 0;
                y = runBq(y, makeBiquad(bqType, e.frequency, e.gain, loMode == 0 ? shelfQ : q, sr), s.eqLo);
            } else {
                s.eqLo.clear();
            }
            if (hiMode == 1 || std::abs(e.gain2) > 0.05f) {
                const int bqType = hiMode == 1 ? 4 : hiMode == 2 ? 2 : 1;
                y = runBq(y, makeBiquad(bqType, e.frequency2, e.gain2, hiMode == 0 ? shelfQ : q, sr), s.eqHi);
            } else {
                s.eqHi.clear();
            }
            out = y;
            break;
        }
        case FxKind::Filter: {
            auto f = e.filter;
            f.cut = unit(e.frequency); f.resonance = unit(e.resonance); f.drive = unit(e.drive); f.wet = 1;
            out = s.filter.run(in,f,filterCoef(f.cut,sr),sr);
            break;
        }
        case FxKind::Width: {
            const float mono = .5f * (in.l+in.r);
            const float side = .5f * (in.l-in.r) * std::clamp(e.width,0.f,2.f);
            out = Stereo{mono+side,mono-side} * db(e.gain);
            break;
        }
        case FxKind::Shift: {
            s.phase = wrap(s.phase + std::clamp(e.rate,-1200.f,1200.f)*dt);
            out = {in.l * std::sin(2.f*pi*s.phase),in.r * std::cos(2.f*pi*s.phase)};
            break;
        }
    }
    return {mix(in.l,out.l,wet),mix(in.r,out.r,wet)};
}

Stereo Engine::tick(const Parameters& params, float tempo)
{
    if (!p) return {};
    tempo = std::isfinite(tempo) ? std::clamp(tempo, 20.f, 500.f) : 120.f;
    const bool pressed = params[SustainPedal] >= .5f;
    if (pedal && !pressed)
        for (auto& v : voices)
            if (!v.held && v.sustained) {
                v.sustained = false;
                for (auto& env : v.envelope) env.release();
            }
    pedal = pressed;

    const bool update = control == 0;
    if (++control == 16) control = 0;

    // Advance global free-running LFO phase accumulators smoothly (no phase jump on rate/tempo change!)
    for (int l = 0; l < 10; ++l) {
        const auto& lfo = p->lfos[l];
        if (!lfo.free) continue;
        float inc = lfo.rate * (lfo.synced ? tempo / 60.f : 1.f) * dt;
        // Apply newest voice's LfoRate modulation if active
        for (const auto& m : p->mods) {
            if (m.target == ModTarget::LfoRate && m.index == l) {
                inc *= std::exp2(std::clamp(sourceValue(liveSources, liveLfoFade, m), -1.f, 1.f) * 5.f);
            }
        }
        freeLfoPhase[l] = wrap(freeLfoPhase[l] + inc);
    }

    Stereo sum{}, direct{};
    const Voice* newest{};
    int activeCount = 0;
    const float glideAlpha = p->glide > .0001f ? (1.f - std::exp(-dt * 4.5f / p->glide)) : 1.f;
    for (auto& v : voices) {
        if (v.key < 0) continue;
        v.noteFloat = p->glide > .0001f ?
            mix(v.noteFloat, static_cast<float>(v.key), glideAlpha) : static_cast<float>(v.key);
        for (int e = 0; e < 4; ++e) v.envelope[e].step(v.env[e],dt);
        if (v.envelope[0].stage == EnvelopeState::Idle) { v.key = -1; v.lastOut = {}; continue; }
        ++activeCount;
        if (update) updateVoice(v,params,tempo);
        if (!newest || newest->age < v.age) newest = &v;
        for (int l = 0; l < 10; ++l) {
            if (p->lfos[l].free || v.seconds < p->lfos[l].delay) continue;
            const float next = v.lfoPhase[l] + v.lfoIncrement[l];
            v.lfoPhase[l] = p->lfos[l].oneShot ? unit(next) : wrap(next);
        }

        Stereo dry{}, byPass{};
        std::array<Stereo,2> filtered{};
        std::array<Stereo,5> raw{};
        for (int o = 0; o < 5; ++o) {
            const auto& src = p->osc[o];
            const bool needed = src.enabled || ((modSourcesMask & (1u << o)) != 0 && oscHasSignal(src));
            if (!needed) continue;
            raw[o] = oscSample(v,o);
            if (!src.enabled) continue;
            const auto sig = raw[o]*v.osc[o].gain;
            if (src.direct > .5f) { byPass += sig; continue; }
            const float f2 = v.modelFilter[1].enabled ? src.filter2 : 0;
            const float f1 = v.modelFilter[0].enabled ?
                (p->filters[0].enabled ? src.filter1 : 1.f-f2) : 0;
            filtered[0] += sig*f1;
            filtered[1] += sig*f2;
            dry += sig*(1.f-unit(f1+f2));
        }
        for (int j = 0; j < 5; ++j) v.osc[j].previous = raw[j];
        if (p->serialFilters && v.modelFilter[0].enabled && v.modelFilter[1].enabled) {
            const Stereo f1Out = v.filter[0].run(filtered[0], v.modelFilter[0], v.coef[0], sr);
            dry += v.filter[1].run({f1Out.l + filtered[1].l, f1Out.r + filtered[1].r},
                                   v.modelFilter[1], v.coef[1], sr);
        } else {
            for (int j = 0; j < 2; ++j)
                if (v.modelFilter[j].enabled) dry += v.filter[j].run(filtered[j],v.modelFilter[j],v.coef[j],sr);
        }
        const float amp = v.envelope[0].value * std::clamp(v.amp,0.f,2.f) * mix(.7f,1.f,v.velocity);
        const Stereo vDry = dry * amp;
        const Stereo vDir = byPass * amp;
        v.lastOut = {vDry.l + vDir.l, vDry.r + vDir.r};
        sum += vDry;
        direct += vDir;
        v.seconds += dt;
    }

    // Smooth voice-steal anti-click tail
    sum += antiClick;
    antiClick = antiClick * stealDecay;

    liveVoices = activeCount;
    if (newest) {
        liveSources = newest->sources;
        liveLfoFade = newest->lfoFade;
        for (int i = 0; i < 4; ++i) liveEnv[i] = newest->envelope[i].value;
        for (int i = 0; i < 8; ++i) {
            const auto& lfo = p->lfos[i];
            liveLfo[i] = lfo.free ? wrap(freeLfoPhase[i] + lfo.phase)
                       : lfo.oneShot ? unit(newest->lfoPhase[i])
                       : wrap(newest->lfoPhase[i]);
        }
    } else {
        for (int i = 0; i < 4; ++i) liveEnv[i] *= peakDecay;
        liveSources[1] = params[ModWheel];
        for (int i = 0; i < 4; ++i) liveSources[2+i] = liveEnv[i];
        for (int i = 0; i < 10; ++i) {
            const auto& lfo = p->lfos[i];
            if (lfo.free) {
                const float ph = wrap(freeLfoPhase[i] + lfo.phase);
                if (i < 8) liveLfo[i] = ph;
                liveSources[6+i] = evalLfoCurve(lfo, ph);
                liveLfoFade[i] = 1.f;
            } else {
                liveSources[6+i] = 0.f;
                liveLfoFade[i] = 0.f;
            }
        }
        for (int i = 0; i < 8; ++i) liveSources[25+i] = params[Macro1+i];
        liveSources[18] = params[Pressure];
        liveSources[33] = params[PitchBend];
        liveSources[38] = 1.f;
    }

    const auto fxCount = std::min(p->effects.size(), fxModel.size());
    if (update) {
        std::copy_n(p->effects.begin(), fxCount, fxModel.begin());
        for (const auto& m : p->mods) {
            if (m.target < ModTarget::FxWet || m.index < 0 || static_cast<size_t>(m.index) >= fxCount) continue;
            auto& e = fxModel[m.index];
            const float a = sourceValue(liveSources, liveLfoFade, m);
            switch (m.target) {
                case ModTarget::FxWet: e.wet += a; break;
                case ModTarget::FxDrive: e.drive += a; break;
                case ModTarget::FxRate: e.rate = e.kind == FxKind::Shift ? e.rate+500.f*a : e.rate*std::exp2(5.f*a); break;
                case ModTarget::FxFrequency:
                    if (e.kind == FxKind::EQ) e.frequency *= std::exp2(8.f*a);
                    else if (e.kind == FxKind::Compressor) e.frequency += 36.f*a;
                    else e.frequency += a;
                    break;
                case ModTarget::FxResonance: e.resonance += a; break;
                case ModTarget::FxTime: e.time += .5f*a; e.timeR += .5f*a; break;
                case ModTarget::FxFeedback: e.feedback += a; break;
                case ModTarget::FxGain: e.gain += 24.f*a; break;
                case ModTarget::FxWidth: e.width += a; break;
                default: break;
            }
        }
    }
    sum = sum * .55f;
    for (size_t i = 0; i < fxCount; ++i) sum = effect(sum,fxModel[i],fx[i],tempo);
    sum += direct * .55f;
    const float targetMaster = unit(newest ? newest->master : p->master);
    const float targetGain = targetMaster * targetMaster * targetMaster * 1.8f * db(36.f*(params[Output]-.5f));
    outputGain += gainSmooth * (targetGain - outputGain);
    auto output = [&](float s) {
        const float x = s * outputGain;
        if (!std::isfinite(x)) return 0.f;
        const float a = std::abs(x);
        return a <= .85f ? x : std::copysign(.85f + .149f*soft((a-.85f)*6.f),x);
    };
    sum = {output(sum.l), output(sum.r)};
    peak = std::max({std::abs(sum.l),std::abs(sum.r),peak*peakDecay});
    ++time;
    return sum;
}

} // namespace elexerum
