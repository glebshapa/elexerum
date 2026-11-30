#pragma once
#include "Engine.hpp"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"
#include <atomic>
#include <mutex>

namespace elexerum {

using namespace Steinberg;
using namespace Steinberg::Vst;

inline constexpr TUID classId = INLINE_UID(0x4E8C7A21,0x9B3F4D62,0xA7E51C84,0x3D62F910);
inline constexpr const char* product = "Elexerum";
inline constexpr const char* version = "0.4.0";

class Plugin final : public IComponent, public IAudioProcessor, public IEditController,
                     public IMidiMapping, public IProcessContextRequirements {
public:
    Plugin();
    ~Plugin();
    tresult PLUGIN_API queryInterface(const TUID, void**) override;
    uint32 PLUGIN_API addRef() override;
    uint32 PLUGIN_API release() override;
    tresult PLUGIN_API initialize(FUnknown*) override;
    tresult PLUGIN_API terminate() override;
    tresult PLUGIN_API getControllerClassId(TUID) override;
    tresult PLUGIN_API setIoMode(IoMode) override { return kResultOk; }
    int32 PLUGIN_API getBusCount(MediaType, BusDirection) override;
    tresult PLUGIN_API getBusInfo(MediaType, BusDirection, int32, BusInfo&) override;
    tresult PLUGIN_API getRoutingInfo(RoutingInfo&, RoutingInfo&) override { return kNotImplemented; }
    tresult PLUGIN_API activateBus(MediaType, BusDirection, int32, TBool) override;
    tresult PLUGIN_API setActive(TBool) override;
    tresult PLUGIN_API setState(IBStream*) override;
    tresult PLUGIN_API getState(IBStream*) override;

    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*, int32, SpeakerArrangement*, int32) override;
    tresult PLUGIN_API getBusArrangement(BusDirection, int32, SpeakerArrangement&) override;
    tresult PLUGIN_API canProcessSampleSize(int32) override;
    uint32 PLUGIN_API getLatencySamples() override { return 0; }
    tresult PLUGIN_API setupProcessing(ProcessSetup&) override;
    tresult PLUGIN_API setProcessing(TBool) override;
    tresult PLUGIN_API process(ProcessData&) override;
    uint32 PLUGIN_API getTailSamples() override { return kInfiniteTail; }
    uint32 PLUGIN_API getProcessContextRequirements() override { return kNeedTempo; }

    tresult PLUGIN_API setComponentState(IBStream*) override { return kResultOk; }
    int32 PLUGIN_API getParameterCount() override { return ParamCount; }
    tresult PLUGIN_API getParameterInfo(int32, ParameterInfo&) override;
    tresult PLUGIN_API getParamStringByValue(ParamID, ParamValue, String128) override;
    tresult PLUGIN_API getParamValueByString(ParamID, TChar*, ParamValue&) override;
    ParamValue PLUGIN_API normalizedParamToPlain(ParamID, ParamValue) override;
    ParamValue PLUGIN_API plainParamToNormalized(ParamID, ParamValue) override;
    ParamValue PLUGIN_API getParamNormalized(ParamID) override;
    tresult PLUGIN_API setParamNormalized(ParamID, ParamValue) override;
    tresult PLUGIN_API setComponentHandler(IComponentHandler*) override;
    IPlugView* PLUGIN_API createView(FIDString) override;
    tresult PLUGIN_API getMidiControllerAssignment(int32, int16, CtrlNumber, ParamID&) override;

    void load(std::shared_ptr<const Patch>, const Parameters* settings = nullptr);
    void updateLive(std::shared_ptr<const Patch>);
    std::shared_ptr<const Patch> patch() const;
    void beginParam(ParamID);
    void editParam(ParamID, float);
    void endParam(ParamID);
    void preview(int note, bool on);
    float meter() const { return peak.load(std::memory_order_relaxed); }
    int activeVoices() const { return voicesCount.load(std::memory_order_relaxed); }
    float envTelemetry(int i) const { return i >= 0 && i < 4 ? envLevel[i].load(std::memory_order_relaxed) : 0.f; }
    float lfoTelemetry(int i) const { return i >= 0 && i < 8 ? lfoPos[i].load(std::memory_order_relaxed) : 0.f; }
    float lfoFadeTelemetry(int i) const { return i >= 0 && i < 10 ? lfoFade[i].load(std::memory_order_relaxed) : 1.f; }
    float sourceTelemetry(int src) const { return src >= 0 && src < 39 ? modSrc[src].load(std::memory_order_relaxed) : 0.f; }
    float fxGrTelemetry(int slot, int band) const {
        return (slot >= 0 && slot < 24 && band >= 0 && band < 3)
            ? fxGr[slot][band].load(std::memory_order_relaxed) : 0.f;
    }
    void copyScope(float* out, std::size_t count) const;

private:
    struct Preview { int note; bool on; };
    struct ParamCursor {
        IParamValueQueue* queue{};
        int32 point{}, count{}, offset{};
        ParamValue value{};
        void advance();
    };
    void receivePatch();
    void syncEngineNonRealtime();
    void event(const Event&);
    template<class Sample> tresult render(ProcessData&, Sample**, int);

    std::atomic<uint32> references{1};
    std::array<std::atomic<float>, ParamCount> values;
    mutable std::mutex patchMutex;
    std::shared_ptr<const Patch> published, current;
    mutable std::shared_ptr<const Patch> retired;
    bool pendingReset{true};
    IComponentHandler* handler{};
    Engine engine;
    bool eventEnabled{true}, audioEnabled{true}, initialized{}, active{};
    SpeakerArrangement arrangement{SpeakerArr::kStereo};
    std::atomic<float> peak{};
    std::atomic<int> voicesCount{};
    std::array<std::atomic<float>, 4> envLevel{};
    std::array<std::atomic<float>, 8> lfoPos{};
    std::array<std::atomic<float>, 10> lfoFade{};
    std::array<std::atomic<float>, 39> modSrc{};
    std::array<std::array<std::atomic<float>, 3>, 24> fxGr{};
    static constexpr std::size_t scopeSize = 1024;
    std::array<float, scopeSize> scopeRing{};
    std::atomic<unsigned> scopeWrite{};
    std::array<Preview,64> previews{};
    std::atomic<unsigned> previewRead{}, previewWrite{};
};

IPlugView* makeEditor(Plugin& plugin);
} // namespace elexerum
