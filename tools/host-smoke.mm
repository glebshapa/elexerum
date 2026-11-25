#import <Cocoa/Cocoa.h>
#include "Plugin.hpp"
#include <dlfcn.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace elexerum;

@interface NSView (ElexerumSmokeImport)
- (void)loadURL:(NSURL*)url;
- (void)selectTab:(NSInteger)tab;
- (void)loadFactoryAt:(int)index;
- (void)refresh:(NSTimer*)timer;
@end

namespace {
class Stream final : public IBStream {
public:
    std::vector<char> bytes;
    std::size_t cursor{};
    tresult PLUGIN_API queryInterface(const TUID id, void** obj) override {
        *obj = nullptr;
        if (std::memcmp(id,IBStream_iid,16) && std::memcmp(id,FUnknown_iid,16)) return kNoInterface;
        *obj = this; return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API read(void* data,int32 len,int32* done) override {
        const auto n = std::min(static_cast<std::size_t>(len),bytes.size()-cursor);
        if (n) std::memcpy(data,bytes.data()+cursor,n);
        cursor += n;
        if (done) *done = static_cast<int32>(n);
        return kResultOk;
    }
    tresult PLUGIN_API write(void* data,int32 len,int32* done) override {
        if (cursor+len > bytes.size()) bytes.resize(cursor+len);
        if (len) std::memcpy(bytes.data()+cursor,data,len);
        cursor += len;
        if (done) *done = len;
        return kResultOk;
    }
    tresult PLUGIN_API seek(int64 pos,int32 mode,int64* result) override {
        if (mode == kIBSeekCur) pos += cursor;
        if (mode == kIBSeekEnd) pos += bytes.size();
        if (pos < 0 || static_cast<uint64>(pos) > bytes.size()) return kInvalidArgument;
        cursor = static_cast<std::size_t>(pos);
        if (result) *result = pos;
        return kResultOk;
    }
    tresult PLUGIN_API tell(int64* pos) override { *pos = cursor; return kResultOk; }
};

class Events final : public IEventList {
public:
    std::vector<Event> events;
    tresult PLUGIN_API queryInterface(const TUID id, void** obj) override {
        *obj = nullptr;
        if (std::memcmp(id,IEventList_iid,16) && std::memcmp(id,FUnknown_iid,16)) return kNoInterface;
        *obj = this; return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getEventCount() override { return static_cast<int32>(events.size()); }
    tresult PLUGIN_API getEvent(int32 i,Event& result) override {
        if (i < 0 || static_cast<std::size_t>(i) >= events.size()) return kInvalidArgument;
        result = events[i]; return kResultOk;
    }
    tresult PLUGIN_API addEvent(Event& value) override { events.push_back(value); return kResultOk; }
};

void check(bool result, const char* error) { if (!result) throw std::runtime_error(error); }

struct Instance {
    IComponent* component{};
    IAudioProcessor* processor{};
    IEditController* controller{};
    explicit Instance(IPluginFactory* factory) {
        PClassInfo info{};
        check(factory->getClassInfo(0,&info) == kResultOk,"getClassInfo");
        check(factory->createInstance(info.cid,IComponent_iid,reinterpret_cast<void**>(&component)) == kResultOk,
              "createInstance");
        check(component->initialize(nullptr) == kResultOk,"initialize");
        check(component->queryInterface(IAudioProcessor_iid,reinterpret_cast<void**>(&processor)) == kResultOk,"processor");
        check(component->queryInterface(IEditController_iid,reinterpret_cast<void**>(&controller)) == kResultOk,"controller");
        ProcessSetup setup{kRealtime,kSample32,256,48000};
        check(processor->setupProcessing(setup) == kResultOk,"setupProcessing");
        check(component->setActive(true) == kResultOk,"setActive");
        check(processor->setProcessing(true) == kResultOk,"setProcessing");
    }
    ~Instance() {
        processor->setProcessing(false);
        component->setActive(false);
        component->terminate();
        controller->release();
        processor->release();
        component->release();
    }
    std::vector<float> render() {
        std::vector<float> rendered;
        std::array<float,256> left{},right{};
        float* buffers[]{left.data(),right.data()};
        AudioBusBuffers bus{};
        bus.numChannels=2;
        bus.channelBuffers32=buffers;
        Events events;
        ProcessData data{};
        data.symbolicSampleSize=kSample32;
        data.numSamples=left.size();
        data.numOutputs=1;
        data.outputs=&bus;
        data.inputEvents=&events;
        for (int i=0;i<220;++i) {
            events.events.clear();
            for (int pitch : {45,57,64}) {
                Event e{};
                if (!i) {
                    e.type=Event::kNoteOnEvent;
                    e.noteOn.pitch=pitch; e.noteOn.noteId=pitch; e.noteOn.velocity=.75f;
                    e.sampleOffset=71;
                } else if (i==150) {
                    e.type=Event::kNoteOffEvent; e.noteOff.pitch=pitch; e.noteOff.noteId=pitch;
                } else break;
                events.events.push_back(e);
            }
            check(processor->process(data)==kResultOk,"process");
            rendered.insert(rendered.end(),left.begin(),left.end());
            rendered.insert(rendered.end(),right.begin(),right.end());
        }
        for (int i=0;i<71;++i) check(rendered[i]==0,"MIDI offset");
        return rendered;
    }
};
} // namespace

int main(int argc,char** argv)
{
    @autoreleasepool {
        try {
            check(argc>=3,"usage: host-smoke bundle preset [screenshot]");
            [NSApplication sharedApplication];
            auto plugin = std::filesystem::path(argv[1])/"Contents/MacOS/Elexerum";
            void* module=dlopen(plugin.c_str(),RTLD_NOW|RTLD_LOCAL);
            if (!module) throw std::runtime_error(dlerror());
            auto factoryFunction=reinterpret_cast<IPluginFactory*(*)()>(dlsym(module,"GetPluginFactory"));
            check(factoryFunction != nullptr,"GetPluginFactory");
            auto* factory=factoryFunction();
            check(factory != nullptr,"factory");
            {
                Instance one(factory);
                ViewRect size{};
                IPlugView* editor=one.controller->createView("editor");
                check(editor && editor->getSize(&size)==kResultOk,"view size");
                auto* parent=[[NSView alloc] initWithFrame:NSMakeRect(0,0,size.getWidth(),size.getHeight())];
                check(editor->attached((__bridge void*)parent,kPlatformTypeNSView)==kResultOk,"attach editor");
                NSView* content=parent.subviews.firstObject;
                NSString* path=[NSString stringWithUTF8String:argv[2]];
                [content loadURL:[NSURL fileURLWithPath:path]];
                Stream serialized;
                NSDate* deadline=[NSDate dateWithTimeIntervalSinceNow:18];
                do {
                    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.025]];
                    serialized.bytes.clear();
                    serialized.cursor=0;
                    check(one.component->getState(&serialized)==kResultOk,"serialize");
                } while (serialized.bytes.size()<256 && [deadline timeIntervalSinceNow]>0);
                check(serialized.bytes.size()>256,"editor import");
                check(one.controller->setParamNormalized(Output,.46)==kResultOk,"parameter set");
                serialized.bytes.clear(); serialized.cursor=0;
                check(one.component->getState(&serialized)==kResultOk,"save loaded patch");
                Instance reopened(factory);
                serialized.cursor=0;
                check(reopened.component->setState(&serialized)==kResultOk,"restore patch");
                check(std::abs(reopened.controller->getParamNormalized(Output)-.46)<.0001,"restore parameter");
                const auto a = one.render();
                const auto b = reopened.render();
                float peak{};
                for (size_t i=0;i<a.size();++i) {
                    check(std::isfinite(a[i]) && std::abs(a[i]-b[i])<1.e-6f,"state audio roundtrip");
                    peak=std::max(peak,std::abs(a[i]));
                }
                check(peak>.0001f,"silent output");
                if (argc>3) {
                    if (argc > 5 && std::strcmp(argv[5], "factory") == 0) {
                        [content loadFactoryAt:0];
                        one.render();
                    }
                    [content refresh:nil];
                    if (argc > 4) [content selectTab:std::atoi(argv[4])];
                    NSBitmapImageRep* bitmap=[content bitmapImageRepForCachingDisplayInRect:content.bounds];
                    [content cacheDisplayInRect:content.bounds toBitmapImageRep:bitmap];
                    NSData* png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                    check([png writeToFile:[NSString stringWithUTF8String:argv[3]] atomically:YES],"write GUI snapshot");
                }
                check(editor->removed()==kResultOk,"detach editor");
                editor->release();
                std::cout << "editor import, MIDI render and state round trip passed, peak " << peak << '\n';
            }
            factory->release();
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            return 1;
        }
    }
}
