#include "Plugin.hpp"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <CoreFoundation/CoreFoundation.h>
#include <bit>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace elexerum {
namespace {

struct DenormalGuard {
#if defined(__x86_64__)
    unsigned int saved{};
    DenormalGuard() {
        saved = _mm_getcsr();
        _mm_setcsr(saved | 0x8040u); // FTZ + DAZ
    }
    ~DenormalGuard() { _mm_setcsr(saved); }
#elif defined(__aarch64__)
    std::uint64_t saved{};
    DenormalGuard() {
        asm volatile("mrs %0, fpcr" : "=r"(saved));
        std::uint64_t next = saved | (1ull << 24); // FZ
        asm volatile("msr fpcr, %0" : : "r"(next));
    }
    ~DenormalGuard() { asm volatile("msr fpcr, %0" : : "r"(saved)); }
#endif
};

bool same(const TUID a, const TUID b) { return std::memcmp(a,b,16) == 0; }

void utf16(const char* text, TChar* out)
{
    size_t i{};
    while (i < 127 && text[i]) { out[i] = static_cast<unsigned char>(text[i]); ++i; }
    out[i] = 0;
}

bool transfer(IBStream* s, void* ptr, size_t size, bool reading)
{
    if (!s) return false;
    auto* out = static_cast<char*>(ptr);
    while (size) {
        int32 count{};
        const auto n = static_cast<int32>(std::min<size_t>(size, 1024 * 1024));
        auto result = reading ? s->read(out,n,&count) : s->write(out,n,&count);
        if ((result != kResultOk && result != kResultFalse) || count <= 0 || count > n) return false;
        out += count;
        size -= static_cast<size_t>(count);
    }
    return true;
}

bool stateNumber(IBStream* s, std::uint32_t& v, bool reading)
{
    std::array<unsigned char,4> a{};
    if (!reading) for (int i = 0; i < 4; ++i) a[i] = static_cast<unsigned char>(v >> (i * 8));
    if (!transfer(s,a.data(),a.size(),reading)) return false;
    if (reading) {
        v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(a[i]) << (i * 8);
    }
    return true;
}

bool stateString(IBStream* s, std::string& text, bool reading)
{
    if (text.size() > 32768) return false;
    std::uint32_t length = static_cast<std::uint32_t>(text.size());
    if (!stateNumber(s,length,reading) || length > 32768) return false;
    if (reading) text.resize(length);
    return transfer(s,text.data(),length,reading);
}

bool isMidi(ParamID id) { return id >= PitchBend && id < ParamCount; }

} // namespace

Plugin::Plugin()
{
    published = initPatch();
    current = published;
    for (unsigned i = 0; i < ParamCount; ++i) values[i].store(paramSpec[i].initial);
    engine.reset(current.get());
}

Plugin::~Plugin() { if (handler) handler->release(); }
uint32 Plugin::addRef() { return ++references; }
uint32 Plugin::release() { auto left = --references; if (!left) delete this; return left; }

tresult Plugin::queryInterface(const TUID id, void** out)
{
    if (!out) return kInvalidArgument;
    *out = nullptr;
    if (same(id,IComponent_iid) || same(id,FUnknown_iid) || same(id,IPluginBase_iid))
        *out = static_cast<IComponent*>(this);
    else if (same(id,IAudioProcessor_iid)) *out = static_cast<IAudioProcessor*>(this);
    else if (same(id,IEditController_iid)) *out = static_cast<IEditController*>(this);
    else if (same(id,IMidiMapping_iid)) *out = static_cast<IMidiMapping*>(this);
    else if (same(id,IProcessContextRequirements_iid)) *out = static_cast<IProcessContextRequirements*>(this);
    if (!*out) return kNoInterface;
    addRef();
    return kResultOk;
}

tresult Plugin::initialize(FUnknown*)
{
    if (initialized) return kResultFalse;
    initialized = true;
    return kResultOk;
}
tresult Plugin::terminate()
{
    if (!initialized) return kResultFalse;
    setComponentHandler(nullptr);
    initialized = active = false;
    return kResultOk;
}
tresult Plugin::getControllerClassId(TUID id)
{
    if (id) std::memset(id,0,16);
    return kNotImplemented;
}
int32 Plugin::getBusCount(MediaType type, BusDirection direction)
{
    return (type == kAudio && direction == kOutput) || (type == kEvent && direction == kInput) ? 1 : 0;
}
tresult Plugin::getBusInfo(MediaType type, BusDirection direction, int32 index, BusInfo& info)
{
    if (index != 0 || !getBusCount(type,direction)) return kInvalidArgument;
    info = {};
    info.mediaType = type; info.direction = direction;
    info.channelCount = type == kAudio ? SpeakerArr::getChannelCount(arrangement) : 16;
    info.busType = kMain; info.flags = BusInfo::kDefaultActive;
    utf16(type == kAudio ? "Audio Output" : "MIDI Input",info.name);
    return kResultOk;
}
tresult Plugin::activateBus(MediaType type, BusDirection direction, int32 index, TBool enabled)
{
    if (index != 0 || !getBusCount(type,direction)) return kInvalidArgument;
    if (type == kAudio) audioEnabled = enabled != 0;
    if (type == kEvent) eventEnabled = enabled != 0;
    return kResultOk;
}
void Plugin::syncEngineNonRealtime()
{
    std::shared_ptr<const Patch> stale1, stale2;
    {
        std::lock_guard lock(patchMutex);
        stale1 = std::move(retired);
        if (current != published) {
            stale2 = std::move(current);
            current = published;
        }
        pendingReset = false;
        engine.reset(current.get());
    }
}
tresult Plugin::setActive(TBool value)
{
    if (!initialized) return kNotInitialized;
    active = value != 0;
    if (!active) syncEngineNonRealtime();
    return kResultOk;
}

std::shared_ptr<const Patch> Plugin::patch() const
{
    std::shared_ptr<const Patch> stale;
    std::shared_ptr<const Patch> result;
    {
        std::lock_guard lock(patchMutex);
        stale = std::move(retired);
        result = published;
    }
    return result;
}

void Plugin::load(std::shared_ptr<const Patch> p, const Parameters* settings)
{
    if (!p) return;
    std::shared_ptr<const Patch> stale;
    {
        std::lock_guard lock(patchMutex);
        stale = std::move(retired);
        published = std::move(p);
        pendingReset = true;
        for (unsigned i = 0; i < ParamCount; ++i) {
            const float v = settings && !isMidi(i) ? (*settings)[i] :
                i >= Macro1 && i <= Macro8 ? published->macros[i-Macro1] : paramSpec[i].initial;
            values[i].store(v,std::memory_order_relaxed);
        }
    }
    if (handler && !settings) handler->restartComponent(kParamValuesChanged);
}

void Plugin::updateLive(std::shared_ptr<const Patch> p)
{
    if (!p) return;
    std::shared_ptr<const Patch> stale;
    {
        std::lock_guard lock(patchMutex);
        stale = std::move(retired);
        published = std::move(p);
        // Preserve pendingReset if a prior load() has not yet been consumed by the audio thread
    }
    if (handler) {
        IComponentHandler2* h2{};
        if (handler->queryInterface(IComponentHandler2_iid, reinterpret_cast<void**>(&h2)) == kResultOk && h2) {
            h2->setDirty(true);
            h2->release();
        }
    }
}

void Plugin::receivePatch()
{
    std::unique_lock lock(patchMutex,std::try_to_lock);
    if (!lock || current == published || retired) return;
    retired = std::move(current);
    current = published;
    const bool doReset = pendingReset;
    pendingReset = false;
    if (doReset) engine.reset(current.get());
    else engine.updatePatch(current.get());
}

void Plugin::copyScope(float* out, std::size_t count) const
{
    if (!out || !count) return;
    const unsigned w = scopeWrite.load(std::memory_order_acquire);
    const std::size_t n = std::min(count, scopeSize);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t idx = (w + scopeSize - n + i) % scopeSize;
        out[i] = scopeRing[idx];
    }
}

tresult Plugin::getState(IBStream* stream)
{
    try {
        std::shared_ptr<const Patch> p, stale;
        Parameters params;
        {
            std::lock_guard lock(patchMutex);
            stale = std::move(retired);
            p = published;
            for (unsigned i = 0; i < ParamCount; ++i)
                params[i] = isMidi(i) ? paramSpec[i].initial : values[i].load(std::memory_order_relaxed);
        }
        std::array<char,8> header{'E','L','X','R','V','S','T','2'};
        if (!transfer(stream,header.data(),header.size(),false)) return kResultFalse;
        std::uint32_t stateVersion = 2, count = ParamCount;
        if (!stateNumber(stream,stateVersion,false) || !stateNumber(stream,count,false)) return kResultFalse;
        for (float value : params) {
            auto bits = std::bit_cast<std::uint32_t>(value);
            if (!stateNumber(stream,bits,false)) return kResultFalse;
        }
        auto origin = p->origin.string(), library = p->library.string();
        if (!stateString(stream,origin,false) || !stateString(stream,library,false)) return kResultFalse;
        auto size = static_cast<std::uint32_t>(p->original.size());
        if (!stateNumber(stream,size,false) ||
            !transfer(stream,const_cast<std::uint8_t*>(p->original.data()),size,false)) return kResultFalse;
        std::vector<std::uint8_t> overlay;
        if (p->modified) overlay = serializeElxp(*p);
        auto overlaySize = static_cast<std::uint32_t>(overlay.size());
        if (!stateNumber(stream,overlaySize,false) ||
            !transfer(stream,overlay.data(),overlaySize,false)) return kResultFalse;
        return kResultOk;
    } catch (...) { return kResultFalse; }
}

tresult Plugin::setState(IBStream* stream)
{
    try {
        std::array<char,8> header{};
        if (!transfer(stream,header.data(),header.size(),true)) return kResultFalse;
        const bool v2 = std::memcmp(header.data(),"ELXRVST2",8) == 0;
        const bool v1 = std::memcmp(header.data(),"ELXRVST1",8) == 0 ||
                        std::memcmp(header.data(),"CNTRVST1",8) == 0;
        if (!v1 && !v2) return kResultFalse;
        std::uint32_t stateVersion{}, count{};
        if (!stateNumber(stream,stateVersion,true) || stateVersion != (v2 ? 2u : 1u) ||
            !stateNumber(stream,count,true) || count != ParamCount) return kResultFalse;
        Parameters params;
        for (unsigned i = 0; i < count; ++i) {
            std::uint32_t bits{};
            if (!stateNumber(stream,bits,true)) return kResultFalse;
            const float value = std::bit_cast<float>(bits);
            params[i] = std::isfinite(value) ? unit(value) : paramSpec[i].initial;
        }
        std::string origin, library;
        if (!stateString(stream,origin,true) || !stateString(stream,library,true)) return kResultFalse;
        std::uint32_t size{};
        if (!stateNumber(stream,size,true) || size > maxPresetBytes) return kResultFalse;
        std::vector<std::uint8_t> bytes(size);
        if (!transfer(stream,bytes.data(),size,true)) return kResultFalse;
        std::vector<std::uint8_t> overlay;
        if (v2) {
            std::uint32_t overlaySize{};
            if (!stateNumber(stream,overlaySize,true) || overlaySize > 16 * 1024 * 1024) return kResultFalse;
            overlay.resize(overlaySize);
            if (!transfer(stream,overlay.data(),overlaySize,true)) return kResultFalse;
        }
        const auto before = patch();
        std::shared_ptr<const Patch> base;
        if (overlay.empty() && !before->modified && before->original == bytes &&
            before->origin == origin && before->library == library) {
            base = before;
        } else {
            auto loaded = size ? importPreset(std::move(bytes),origin,library) : initPatch();
            if (!size && !library.empty() && loaded->library != library) loaded->library = library;
            if (!overlay.empty()) {
                auto overlaid = parseElxp(overlay, origin, library, loaded.get());
                overlaid->original = loaded->original;
                overlaid->modified = true;
                loaded = std::move(overlaid);
            }
            base = std::move(loaded);
        }
        load(std::move(base),&params);
        return kResultOk;
    } catch (...) { return kResultFalse; }
}

tresult Plugin::setBusArrangements(SpeakerArrangement*, int32 ni, SpeakerArrangement* outputs, int32 no)
{
    if (ni != 0 || no != 1 || !outputs) return kResultFalse;
    if (outputs[0] != SpeakerArr::kStereo && outputs[0] != SpeakerArr::kMono) return kResultFalse;
    arrangement = outputs[0];
    return kResultOk;
}
tresult Plugin::getBusArrangement(BusDirection direction, int32 index, SpeakerArrangement& out)
{
    if (direction != kOutput || index != 0) return kInvalidArgument;
    out = arrangement;
    return kResultOk;
}
tresult Plugin::canProcessSampleSize(int32 size)
{
    return size == kSample32 || size == kSample64 ? kResultOk : kResultFalse;
}
tresult Plugin::setupProcessing(ProcessSetup& setup)
{
    if (!std::isfinite(setup.sampleRate) || setup.sampleRate < 8000. ||
        setup.sampleRate > 384000. || canProcessSampleSize(setup.symbolicSampleSize) != kResultOk)
        return kInvalidArgument;
    try { engine.prepare(setup.sampleRate); }
    catch (...) { return kOutOfMemory; }
    return kResultOk;
}
tresult Plugin::setProcessing(TBool state)
{
    if (!state) {
        syncEngineNonRealtime();
        peak.store(0,std::memory_order_relaxed);
        voicesCount.store(0,std::memory_order_relaxed);
    }
    return kResultOk;
}

void Plugin::ParamCursor::advance()
{
    if (!queue || point >= count || queue->getPoint(point++,offset,value) != kResultOk) queue = nullptr;
}

void Plugin::event(const Event& event)
{
    if (event.busIndex != 0) return;
    if (event.type == Event::kNoteOnEvent) {
        auto& n = event.noteOn;
        engine.noteOn(n.pitch,n.noteId,n.channel,n.velocity,n.tuning);
    } else if (event.type == Event::kNoteOffEvent) {
        auto& n = event.noteOff;
        engine.noteOff(n.pitch,n.noteId,n.channel,n.velocity);
    } else if (event.type == Event::kPolyPressureEvent) {
        auto& n = event.polyPressure;
        engine.polyPressure(n.pitch,n.noteId,n.channel,n.pressure);
    }
}

template<class Sample>
tresult Plugin::render(ProcessData& data, Sample** outs, int channels)
{
    Parameters params;
    std::array<ParamCursor,ParamCount> cursors;
    std::array<unsigned,ParamCount> changes{};
    unsigned changed = 0;
    for (unsigned i = 0; i < ParamCount; ++i) params[i] = values[i].load(std::memory_order_relaxed);
    if (data.inputParameterChanges) {
        auto* list = data.inputParameterChanges;
        for (int32 i = 0; i < list->getParameterCount(); ++i) {
            auto* queue = list->getParameterData(i);
            if (!queue || queue->getParameterId() >= ParamCount || queue->getPointCount() <= 0) continue;
            const auto id = queue->getParameterId();
            if (cursors[id].queue) continue;
            cursors[id] = {queue,0,queue->getPointCount(),0,0};
            cursors[id].advance();
            if (cursors[id].queue) changes[changed++] = id;
        }
    }

    auto applyChanges = [&](int32 sample) {
        for (unsigned k = 0; k < changed; ++k) {
            const auto id = changes[k];
            auto& c = cursors[id];
            bool dirty{};
            while (c.queue && (c.offset <= sample || !data.numSamples)) {
                if (std::isfinite(c.value)) { params[id] = unit(static_cast<float>(c.value)); dirty = true; }
                c.advance();
            }
            if (dirty) values[id].store(params[id],std::memory_order_relaxed);
        }
    };
    if (data.numSamples == 0 || !outs || channels <= 0) {
        applyChanges(data.numSamples);
        return kResultOk;
    }

    const auto* context = data.processContext;
    float tempo = 120.f;
    if (context && (context->state & ProcessContext::kTempoValid) && std::isfinite(context->tempo))
        tempo = static_cast<float>(std::clamp(context->tempo,20.,500.));

    Event next{};
    auto* events = eventEnabled ? data.inputEvents : nullptr;
    int32 eventIndex = 0;
    auto fetch = [&]() {
        return events && eventIndex < events->getEventCount() && events->getEvent(eventIndex++,next) == kResultOk;
    };
    bool hasEvent = fetch();

    auto read = previewRead.load(std::memory_order_relaxed);
    const auto write = previewWrite.load(std::memory_order_acquire);
    while (read != write) {
        const auto p = previews[read % previews.size()];
        if (p.on) engine.noteOn(p.note,100000+p.note,15,.8f);
        else engine.noteOff(p.note,100000+p.note,15,0);
        previewRead.store(++read,std::memory_order_release);
    }

    uint64 flags = channels >= 2 ? 3 : 1;
    unsigned sw = scopeWrite.load(std::memory_order_relaxed);
    for (int32 i = 0; i < data.numSamples; ++i) {
        if (changed) applyChanges(i);
        while (hasEvent && next.sampleOffset <= i) { event(next); hasEvent = fetch(); }
        const auto sample = audioEnabled ? engine.tick(params,tempo) : Stereo{};
        const auto l = channels == 1 ? .7071f*(sample.l+sample.r) : sample.l;
        if (outs[0]) outs[0][i] = static_cast<Sample>(l);
        if (l != 0.f) flags &= ~uint64(1);
        if (channels >= 2) {
            if (outs[1]) outs[1][i] = static_cast<Sample>(sample.r);
            if (sample.r != 0.f) flags &= ~uint64(2);
        }
        scopeRing[sw % scopeSize] = 0.5f * (sample.l + sample.r);
        ++sw;
    }
    scopeWrite.store(sw, std::memory_order_release);
    data.outputs[0].silenceFlags = flags;
    peak.store(engine.level(),std::memory_order_relaxed);
    voicesCount.store(engine.activeVoiceCount(), std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i)
        envLevel[i].store(engine.envTelemetry(i), std::memory_order_relaxed);
    for (int i = 0; i < 8; ++i)
        lfoPos[i].store(engine.lfoTelemetry(i), std::memory_order_relaxed);
    for (int i = 0; i < 10; ++i)
        lfoFade[i].store(engine.lfoFadeTelemetry(i), std::memory_order_relaxed);
    for (int i = 0; i < 39; ++i)
        modSrc[i].store(engine.sourceTelemetry(i), std::memory_order_relaxed);
    for (int s = 0; s < 24; ++s)
        for (int b = 0; b < 3; ++b)
            fxGr[s][b].store(engine.fxGrTelemetry(s, b), std::memory_order_relaxed);
    return kResultOk;
}

tresult Plugin::process(ProcessData& data)
{
    if (data.numSamples < 0 || canProcessSampleSize(data.symbolicSampleSize) != kResultOk) return kInvalidArgument;
    DenormalGuard denormals;
    receivePatch();
    const int channels = data.numOutputs > 0 && data.outputs ? data.outputs[0].numChannels : 0;
    if (data.symbolicSampleSize == kSample64)
        return render(data,channels ? data.outputs[0].channelBuffers64 : nullptr,channels);
    return render(data,channels ? data.outputs[0].channelBuffers32 : nullptr,channels);
}

tresult Plugin::getParameterInfo(int32 index, ParameterInfo& info)
{
    if (index < 0 || index >= static_cast<int32>(ParamCount)) return kInvalidArgument;
    info = {};
    info.id = index;
    utf16(paramSpec[index].name,info.title);
    utf16(paramSpec[index].name,info.shortTitle);
    utf16(index == Output ? "dB" : "%",info.units);
    info.stepCount = index == SustainPedal ? 1 : 0;
    info.defaultNormalizedValue = paramSpec[index].initial;
    info.flags = isMidi(index) ? 0 : ParameterInfo::kCanAutomate;
    return kResultOk;
}
tresult Plugin::getParamStringByValue(ParamID id, ParamValue value, String128 text)
{
    if (id >= ParamCount || !text || !std::isfinite(value)) return kInvalidArgument;
    char s[40]{};
    std::snprintf(s,sizeof(s),id == Output ? "%+.1f" : "%.1f",normalizedParamToPlain(id,value));
    utf16(s,text);
    return kResultOk;
}
tresult Plugin::getParamValueByString(ParamID id, TChar* text, ParamValue& value)
{
    if (id >= ParamCount || !text) return kInvalidArgument;
    char s[128]{};
    for (int i = 0; i < 127 && text[i]; ++i) {
        if (text[i] > 127) return kResultFalse;
        s[i] = static_cast<char>(text[i]);
    }
    char* stop{};
    const auto plain = std::strtod(s,&stop);
    if (stop == s || !std::isfinite(plain)) return kResultFalse;
    value = plainParamToNormalized(id,plain);
    return kResultOk;
}
ParamValue Plugin::normalizedParamToPlain(ParamID id, ParamValue value)
{
    if (id == Output) return 36. * (value-.5);
    return (id >= Cutoff && id <= PositionC) ? 200. * (value-.5) : 100. * value;
}
ParamValue Plugin::plainParamToNormalized(ParamID id, ParamValue value)
{
    if (id == Output) return std::clamp(value / 36. + .5,0.,1.);
    return std::clamp((id >= Cutoff && id <= PositionC) ? value / 200. + .5 : value / 100.,0.,1.);
}
ParamValue Plugin::getParamNormalized(ParamID id)
{
    return id < ParamCount ? values[id].load(std::memory_order_relaxed) : 0.;
}
tresult Plugin::setParamNormalized(ParamID id, ParamValue value)
{
    if (id >= ParamCount || !std::isfinite(value)) return kInvalidArgument;
    values[id].store(unit(static_cast<float>(value)),std::memory_order_relaxed);
    return kResultOk;
}
tresult Plugin::setComponentHandler(IComponentHandler* next)
{
    if (next) next->addRef();
    if (handler) handler->release();
    handler = next;
    return kResultOk;
}
IPlugView* Plugin::createView(FIDString name)
{
    return name && std::strcmp(name,ViewType::kEditor) == 0 ? makeEditor(*this) : nullptr;
}

tresult Plugin::getMidiControllerAssignment(int32 bus, int16 channel, CtrlNumber cc, ParamID& id)
{
    if (bus != 0 || channel < 0 || channel > 15) return kResultFalse;
    switch (cc) {
        case kPitchBend: id = PitchBend; break;
        case kCtrlModWheel: id = ModWheel; break;
        case kCtrlSustainOnOff: id = SustainPedal; break;
        case kAfterTouch: id = Pressure; break;
        default: return kResultFalse;
    }
    return kResultOk;
}
void Plugin::beginParam(ParamID id) { if (handler) handler->beginEdit(id); }
void Plugin::editParam(ParamID id,float v)
{
    setParamNormalized(id,v);
    if (handler) handler->performEdit(id,v);
}
void Plugin::endParam(ParamID id) { if (handler) handler->endEdit(id); }

void Plugin::preview(int note, bool on)
{
    const auto w = previewWrite.load(std::memory_order_relaxed);
    if (w - previewRead.load(std::memory_order_acquire) >= previews.size()) return;
    previews[w % previews.size()] = {note,on};
    previewWrite.store(w+1,std::memory_order_release);
}

class Factory final : public IPluginFactory2 {
    std::atomic<uint32> references{1};
public:
    tresult PLUGIN_API queryInterface(const TUID id, void** out) override {
        if (!out) return kInvalidArgument;
        *out = nullptr;
        if (!same(id,FUnknown_iid) && !same(id,IPluginFactory_iid) && !same(id,IPluginFactory2_iid))
            return kNoInterface;
        *out = static_cast<IPluginFactory2*>(this);
        addRef();
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return ++references; }
    uint32 PLUGIN_API release() override { const auto count = --references; if (!count) delete this; return count; }
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* info) override {
        if (!info) return kInvalidArgument;
        *info = PFactoryInfo("Elexerum Audio","https://github.com/glebshapa/elexerum","",PFactoryInfo::kUnicode);
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return 1; }
    tresult PLUGIN_API getClassInfo(int32 i, PClassInfo* info) override {
        if (i || !info) return kInvalidArgument;
        *info = PClassInfo(classId,PClassInfo::kManyInstances,kVstAudioEffectClass,product);
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2(int32 i, PClassInfo2* info) override {
        if (i || !info) return kInvalidArgument;
        *info = PClassInfo2(classId,PClassInfo::kManyInstances,kVstAudioEffectClass,product,
                           0,"Instrument|Synth","Elexerum Audio",version,kVstVersionString);
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString cid,FIDString iid,void** out) override {
        if (!out || !cid || !iid) return kInvalidArgument;
        *out = nullptr;
        if (!same(cid,classId)) return kNoInterface;
        try {
            auto* plugin = new Plugin;
            auto result = plugin->queryInterface(iid,out);
            plugin->release();
            return result;
        } catch (...) { return kOutOfMemory; }
    }
};

} // namespace elexerum

extern "C" __attribute__((visibility("default"))) Steinberg::IPluginFactory* PLUGIN_API GetPluginFactory()
{
    try { return new elexerum::Factory; }
    catch (...) { return nullptr; }
}
extern "C" __attribute__((visibility("default"))) bool bundleEntry(CFBundleRef) { return true; }
extern "C" __attribute__((visibility("default"))) bool bundleExit() { return true; }
