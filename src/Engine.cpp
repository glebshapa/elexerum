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
float sourceValue(const std::array<float,39>& src, const Mod& mod) {
    const float x = src[mod.source];
    return (mod.bipolar ? 2.f * x - 1.f : x) * mod.amount * (mod.aux ? src[mod.aux] : 1.f);
}
}

float Engine::EnvelopeState::step(const Envelope& e, float dt)
{
    auto run = [&](float length) { progress = unit(progress + dt / std::max(length, dt)); };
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
    constexpr unsigned mask = 2047;
    float result[2]{};
    const float reso = unit(f.resonance);
    const float wet = unit(f.wet);
    const int stages = std::clamp(f.stages, 1, 2);
    float vals[]{in.l, in.r};
    const float drive = 1.f + 7.f * unit(f.drive);
    const float invDriveRoot = f.drive > .0001f ? 1.f / std::sqrt(drive) : 1.f;
    float stageDamp[2]{2.f - 1.94f * reso, 2.f - 1.94f * reso};
    if (stages == 2) {
        stageDamp[0] = 1.414f - .65f * reso;
        stageDamp[1] = 2.f - 1.90f * reso;
    }
    float stageA[2]{
        1.f / (1.f + g * (g + stageDamp[0])),
        1.f / (1.f + g * (g + stageDamp[1]))
    };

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
                case FilterMode::Comb: break;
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
    phase = impulse = lastIn = envelope = 0;
    bandEnv = {};
    feedback = low = high = held = dc = xLow = xHigh = {};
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
    reverbDamp = 1.f - std::exp(-2.f * pi * 2600.f * dt);
    compAttack = 1.f - std::exp(-dt / .002f);
    gainSmooth = 1.f - std::exp(-dt / .01f);
    peakDecay = std::exp(-dt / .035f);
    ottLowAlpha = std::clamp(1.f - std::exp(-2.f * pi * 180.f * dt), .0005f, .9f);
    ottHighAlpha = std::clamp(1.f - std::exp(-2.f * pi * 2500.f * dt), .001f, .9f);
    for (auto& effect : fx) effect.delay.resize(static_cast<size_t>(sr * 2.05f) + 8);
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
    control = 0;
    peak = 0;
    liveVoices = 0;
    liveEnv = {};
    liveLfo = {};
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
    std::copy_n(p->effects.begin(), fxCount, fxModel.begin());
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

void Engine::begin(Voice& v, int key, int id, int channel, float velocity, float from)
{
    v = {};
    v.key = key; v.id = id; v.channel = channel; v.velocity = unit(velocity);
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
        selectSample(v,i);
    }
    for (int i = 0; i < 10; ++i) v.lfoPhase[i] = p->lfos[i].phase;
    control = 0;
}

void Engine::noteOn(int note, int id, int channel, float velocity)
{
    if (!p || note < 0 || note > 127) return;
    if (velocity <= 0) { noteOff(note, id, channel, 0); return; }
    if (p->polyphony == 1) {
        if (heldCount == static_cast<int>(held.size())) {
            std::move(held.begin()+1, held.end(), held.begin());
            --heldCount;
        }
        held[heldCount++] = {note,id,channel,velocity};
        auto& voice = voices[0];
        if (p->legato && voice.key >= 0 && voice.held) {
            voice.key = note; voice.id = id; voice.channel = channel; voice.velocity = unit(velocity);
            control = 0;
            return;
        }
    }
    auto& voice = allocate(note);
    begin(voice, note, id, channel, velocity, p->glide > .0001f ? glissFrom : -1.f);
    glissFrom = static_cast<float>(note);
}

void Engine::noteOff(int note, int id, int channel, float velocity)
{
    if (!p) return;
    if (p->polyphony == 1) {
        for (int i = heldCount-1; i >= 0; --i) {
            const auto& n = held[i];
            if (channel != n.channel || (id >= 0 && n.id >= 0 ? id != n.id : note != n.key)) continue;
            std::move(held.begin()+i+1, held.begin()+heldCount, held.begin()+i);
            --heldCount;
            break;
        }
    }
    const int limit = std::clamp(p->polyphony, 1, static_cast<int>(voices.size()));
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[i];
        if (v.key < 0 || !v.held || v.channel != channel || (id >= 0 && v.id >= 0 ? v.id != id : v.key != note)) continue;
        if (p->polyphony == 1 && heldCount > 0) {
            auto n = held[heldCount-1];
            if (p->legato) { v.key = n.key; v.id = n.id; v.channel = n.channel; v.velocity = n.velocity; }
            else begin(v,n.key,n.id,n.channel,n.velocity,v.noteFloat);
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
        const float phase = lfo.free ? wrap(static_cast<float>(std::fmod(time * dt * hz + lfo.phase, 1.0))) :
                            lfo.oneShot ? std::min(1.f, v.lfoPhase[i]) : wrap(v.lfoPhase[i]);
        const float x = phase * (lfo.curve.size()-1);
        const auto k = static_cast<size_t>(x);
        const float elapsed = v.seconds - lfo.delay;
        const float fade = elapsed < 0 ? 0 : lfo.rise > 0 ? unit(elapsed / lfo.rise) : 1.f;
        s[6+i] = fade * mix(lfo.curve[k],lfo.curve[std::min(k+1,lfo.curve.size()-1)], x-k);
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
    float tune = p->tuning;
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
        const float a = sourceValue(s,m);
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
        const bool needed = o.enabled || ((modSourcesMask & (1u << i)) != 0 && o.table != nullptr);
        if (!needed) continue;
        d.gain = square(unit(level[i])) * 2.f * params[levels[i]] * d.regionGain;
        const float pitch = (o.tracking ? v.noteFloat : 60.f) + semis[i] + tune + d.regionTune;
        d.sampleStep = d.sample ? static_cast<float>(d.sample->rate * dt) * ratio(pitch - d.root) : 0;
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
            const float mod = 1.f + 5.f * (std::abs(d.warp[0])+std::abs(d.warp[1]));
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
        const float white = rng()*2.f-1.f;
        d.pink = .95f*d.pink + .05f*white;
        const float y = o.pink ? d.pink*3.4f : white;
        value = {y,y};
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
    if (!e.enabled) return in;
    const float wet = unit(e.wet);
    if (wet < .00001f) {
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
                s.phase += (44100.f * dt) / (1.f + 23.f * unit(e.drive));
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
            const Stereo y{l.l,r.r};
            s.write({softLimit(in.l + (e.variant ? y.r : y.l)*f),
                     softLimit(in.r + (e.variant ? y.l : y.r)*f)});
            return {in.l+wet*y.l,in.r+wet*y.r};
        }
        case FxKind::Reverb: {
            // 2-stage input diffusion allpasses + 6-tap modulated cross-coupled stereo FDN
            constexpr float gDiff = 0.52f;
            Stereo diffused = in;
            for (int st = 0; st < 2; ++st) {
                const float dl = s.diff[st].l - gDiff * diffused.l;
                s.diff[st].l = diffused.l + gDiff * dl;
                diffused.l = dl;
                const float dr = s.diff[st].r - gDiff * diffused.r;
                s.diff[st].r = diffused.r + gDiff * dr;
                diffused.r = dr;
            }
            s.phase = wrap(s.phase + 0.42f * dt);
            const float mod = std::sin(2.f * pi * s.phase) * 0.0006f;
            constexpr float seconds[]{.0297f,.0371f,.0437f,.0531f,.0671f,.0793f};
            constexpr float gains[]{.18f,-.15f,.16f,-.14f,.15f,-.13f};
            Stereo y{};
            for (int i = 0; i < 6; ++i) {
                const float t = seconds[i] + (i % 2 ? mod : -mod);
                const auto a = s.past(t * sr);
                const float g = gains[i];
                if (i % 2) y += {a.r * g, a.l * g};
                else y += a * g;
            }
            s.low.l += reverbDamp*(y.l-s.low.l);
            s.low.r += reverbDamp*(y.r-s.low.r);
            s.dc.l += .0005f*(s.low.l-s.dc.l);
            s.dc.r += .0005f*(s.low.r-s.dc.r);
            const Stereo damped{s.low.l - s.dc.l, s.low.r - s.dc.r};
            const float tail = std::clamp(std::exp(-.36f/std::max(.15f,e.time)),.12f,.95f);
            s.write({softLimit(diffused.l+tail*damped.r), softLimit(diffused.r+tail*damped.l)});
            const float mono = .5f*(y.l+y.r);
            return {in.l*(1.f-.35f*wet)+wet*mix(mono,y.l,unit(e.width)),
                    in.r*(1.f-.35f*wet)+wet*mix(mono,y.r,unit(e.width))};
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
                        // Upward OTT lift capped at +10dB
                        gain = std::min(3.16f, std::pow((threshold * 0.45f) / env, 0.38f));
                    }
                    sum += bands[b] * (gain * bandBoost[b]);
                }
                out = sum * db(e.gain);
            } else {
                const float x = std::max(std::abs(in.l),std::abs(in.r));
                s.envelope += (x-s.envelope) * (x > s.envelope ? compAttack : release);
                const float amount = s.envelope > threshold ?
                    std::pow(threshold / s.envelope, invRatio) : 1.f;
                out = in * (amount * db(e.gain));
            }
            break;
        }
        case FxKind::EQ: {
            const float a = std::clamp(2.f*pi*e.frequency*dt,.0001f,.8f);
            const float b = std::clamp(2.f*pi*e.frequency2*dt,.0001f,.8f);
            s.low.l += a*(in.l-s.low.l); s.low.r += a*(in.r-s.low.r);
            s.high.l += b*(in.l-s.high.l); s.high.r += b*(in.r-s.high.r);
            const float l = db(e.gain) - 1.f, h = db(e.gain2) - 1.f;
            out = {in.l + l*s.low.l + h*(in.l-s.high.l),in.r + l*s.low.r + h*(in.r-s.high.r)};
            if (e.variant % 3 == 1) { out.l -= .65f*s.low.l; out.r -= .65f*s.low.r; }
            if (e.variant / 3 == 1) { out.l -= .65f*(in.l-s.high.l); out.r -= .65f*(in.r-s.high.r); }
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
    Stereo sum{}, direct{};
    const Voice* newest{};
    int activeCount = 0;
    const int limit = std::clamp(p->polyphony, 1, static_cast<int>(voices.size()));
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[i];
        if (v.key < 0) continue;
        v.noteFloat = p->glide > .0001f ?
            mix(v.noteFloat,static_cast<float>(v.key),std::min(1.f,dt*4.f/p->glide)) : static_cast<float>(v.key);
        for (int e = 0; e < 4; ++e) v.envelope[e].step(v.env[e],dt);
        if (v.envelope[0].stage == EnvelopeState::Idle) { v.key = -1; continue; }
        ++activeCount;
        if (update) updateVoice(v,params,tempo);
        if (!newest || newest->age < v.age) newest = &v;
        for (int l = 0; l < 10; ++l) {
            if (v.seconds < p->lfos[l].delay) continue;
            const float next = v.lfoPhase[l] + v.lfoIncrement[l];
            v.lfoPhase[l] = p->lfos[l].oneShot ? unit(next) : wrap(next);
        }

        Stereo dry{}, byPass{};
        std::array<Stereo,2> filtered{};
        std::array<Stereo,5> raw{};
        for (int o = 0; o < 5; ++o) {
            const auto& src = p->osc[o];
            const bool needed = src.enabled || ((modSourcesMask & (1u << o)) != 0 && src.table != nullptr);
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
        for (int j = 0; j < 2; ++j)
            if (v.modelFilter[j].enabled) dry += v.filter[j].run(filtered[j],v.modelFilter[j],v.coef[j],sr);
        const float amp = v.envelope[0].value * std::clamp(v.amp,0.f,2.f) * mix(.7f,1.f,v.velocity);
        sum += dry * amp;
        direct += byPass * amp;
        v.seconds += dt;
    }

    liveVoices = activeCount;
    if (newest) {
        for (int i = 0; i < 4; ++i) {
            liveEnv[i] = newest->envelope[i].value;
            liveLfo[i] = newest->lfoPhase[i];
        }
    } else {
        for (int i = 0; i < 4; ++i) {
            liveEnv[i] *= 0.92f;
        }
    }

    const auto fxCount = std::min(p->effects.size(), fxModel.size());
    if (update) {
        std::copy_n(p->effects.begin(), fxCount, fxModel.begin());
        std::array<float,39> defaultSources{};
        defaultSources[1] = params[ModWheel];
        for (int i = 0; i < 8; ++i) defaultSources[25+i] = params[Macro1+i];
        defaultSources[38] = 1.f;
        for (const auto& m : p->mods) {
            if (m.target < ModTarget::FxWet || m.index < 0 || static_cast<size_t>(m.index) >= fxCount) continue;
            auto& e = fxModel[m.index];
            const float a = sourceValue(newest ? newest->sources : defaultSources,m);
            switch (m.target) {
                case ModTarget::FxWet: e.wet += a; break;
                case ModTarget::FxDrive: e.drive += a; break;
                case ModTarget::FxRate: e.rate = e.kind == FxKind::Shift ? e.rate+500.f*a : e.rate*std::exp2(5.f*a); break;
                case ModTarget::FxFrequency:
                    e.frequency = e.kind == FxKind::EQ ? e.frequency*std::exp2(8.f*a) : e.frequency+a;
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
