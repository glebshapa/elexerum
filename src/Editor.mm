#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Plugin.hpp"

using namespace elexerum;

namespace {
constexpr CGFloat width = 928, height = 646;
NSColor* rgb(unsigned value, CGFloat alpha = 1) {
    return [NSColor colorWithSRGBRed:((value >> 16) & 255) / 255.0
                               green:((value >> 8) & 255) / 255.0 blue:(value & 255) / 255.0 alpha:alpha];
}
NSColor* accent(int i = 0) {
    constexpr unsigned colors[]{0xC8F46B,0x86DADB,0xE6ABE9,0xB4A4F3,0xF3BE8E};
    return rgb(colors[i % 5]);
}
NSString* str(const std::string& text) {
    return [NSString stringWithUTF8String:text.c_str()] ?: @"";
}
void panel(NSRect r, unsigned fill, unsigned border = 0, CGFloat corner = 12) {
    auto* path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:corner yRadius:corner];
    [rgb(fill) setFill];
    [path fill];
    if (border) {
        [rgb(border) setStroke];
        [path setLineWidth:1];
        [path stroke];
    }
}
void stroke(NSPoint a, NSPoint b, NSColor* color, CGFloat size = 1) {
    auto* path = [NSBezierPath bezierPath];
    [path moveToPoint:a]; [path lineToPoint:b];
    [color setStroke]; [path setLineWidth:size]; [path stroke];
}
void label(NSString* text, NSRect r, CGFloat size, NSColor* color = nil, CGFloat weight = NSFontWeightRegular,
           NSTextAlignment align = NSTextAlignmentLeft, bool mono = false) {
    auto* paragraph = [NSMutableParagraphStyle new];
    paragraph.alignment = align;
    paragraph.lineBreakMode = NSLineBreakByTruncatingTail;
    NSFont* font = mono ? [NSFont monospacedSystemFontOfSize:size weight:weight] :
                         [NSFont systemFontOfSize:size weight:weight];
    [text drawInRect:r withAttributes:@{NSFontAttributeName:font,
        NSForegroundColorAttributeName:color ?: rgb(0xE5E8E1), NSParagraphStyleAttributeName:paragraph}];
}
NSRect box(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { return NSMakeRect(x,y,w,h); }
void button(NSString* text, NSRect rect, bool primary = false, bool hover = false) {
    panel(rect,primary ? (hover ? 0xDCFCA0 : 0xC8F46B) : (hover ? 0x303833 : 0x212823),
          primary ? 0 : 0x37413A,7);
    label(text,NSInsetRect(NSOffsetRect(rect,0,7),5,0),12,
          primary ? rgb(0x17200D) : rgb(0xE5EAE2),NSFontWeightSemibold,NSTextAlignmentCenter);
}
bool presetURL(NSURL* url) {
    if (!url) return false;
    NSString* ext = url.pathExtension.lowercaseString;
    return [ext isEqualToString:@"fxp"] || [ext isEqualToString:@"serumpreset"];
}
std::filesystem::path filePath(NSURL* url) {
    const char* raw = url.fileSystemRepresentation;
    return raw ? std::filesystem::path(raw) : std::filesystem::path{};
}
constexpr NSRect openButton{{764,36},{140,32}};
constexpr NSRect prevButton{{670,36},{34,32}};
constexpr NSRect nextButton{{710,36},{34,32}};
constexpr NSRect rootButton{{763,569},{141,30}};
constexpr NSRect reportButton{{672,569},{82,30}};
constexpr NSRect initButton{{600,569},{63,30}};
constexpr NSRect keysRect{{24,507},{880,50}};
constexpr NSRect envelopeRect{{24,304},{412,167}};
constexpr NSRect filterRect{{448,304},{183,167}};
constexpr NSRect sourcesRect{{643,304},{261,167}};
struct Control {
    Param id;
    NSRect rect;
    NSString* title;
    int tint;
};
std::array<Control,23> controls() {
    return {{
        {Output,box(580,73,84,18),@"OUTPUT",0},
        {OscA,box(38,236,118,30),@"LEVEL",0},{PositionA,box(174,236,118,30),@"POSITION",0},
        {OscB,box(335,236,118,30),@"LEVEL",1},{PositionB,box(471,236,118,30),@"POSITION",1},
        {OscC,box(632,236,118,30),@"LEVEL",2},{PositionC,box(768,236,118,30),@"POSITION",2},
        {Attack,box(38,420,83,30),@"ATTACK",0},{Decay,box(137,420,83,30),@"DECAY",0},
        {Sustain,box(236,420,83,30),@"SUSTAIN",0},{Release,box(335,420,83,30),@"RELEASE",0},
        {Cutoff,box(462,361,155,30),@"CUTOFF",1},{Resonance,box(462,413,155,30),@"RESONANCE",1},
        {Sub,box(658,362,105,30),@"SUB",3},{Noise,box(780,362,105,30),@"NOISE",4},
        {Macro1,box(24,480,96,23),@"",0},{Macro2,box(136,480,96,23),@"",0},
        {Macro3,box(248,480,96,23),@"",0},{Macro4,box(360,480,96,23),@"",0},
        {Macro5,box(472,480,96,23),@"",0},{Macro6,box(584,480,96,23),@"",0},
        {Macro7,box(696,480,96,23),@"",0},{Macro8,box(808,480,96,23),@"",0}
    }};
}
int hoverButtonAt(NSPoint p) {
    if (NSPointInRect(p, openButton)) return 1;
    if (NSPointInRect(p, prevButton)) return 2;
    if (NSPointInRect(p, nextButton)) return 3;
    if (NSPointInRect(p, initButton)) return 4;
    if (NSPointInRect(p, reportButton)) return 5;
    if (NSPointInRect(p, rootButton)) return 6;
    return 0;
}
constexpr int whites[]{0,2,4,5,7,9,11};
constexpr int blacks[]{1,3,-1,6,8,10,-1};
NSRect whiteKey(int i) {
    const CGFloat w = keysRect.size.width/28;
    return box(keysRect.origin.x+i*w,keysRect.origin.y,w-1,keysRect.size.height);
}
NSRect blackKey(int i) {
    const auto white = whiteKey(i);
    return box(NSMaxX(white)-9,white.origin.y,19,31);
}
} // namespace

@interface ElexerumInstrumentView : NSView {
    Plugin* _plugin;
    std::shared_ptr<const Patch> _patch;
    std::filesystem::path _root;
    NSArray<NSURL*>* _bank;
    NSInteger _bankIndex;
    NSPoint _mouse;
    NSTimer* _timer;
    NSString* _status;
    bool _busy;
    bool _dragHighlight;
    int _playing;
    int _hoverButton;
    ParamID _drag;
    CGFloat _dragStartX;
    float _dragStartValue;
    float _meter;
    Parameters _lastParams;
}
- (instancetype)initWithPlugin:(Plugin*)plugin;
- (void)refresh:(NSTimer*)timer;
- (void)loadURL:(NSURL*)url reusing:(std::shared_ptr<const Patch>)previous;
- (void)deactivateEditor;
@end

@implementation ElexerumInstrumentView
- (instancetype)initWithPlugin:(Plugin*)plugin
{
    self = [super initWithFrame:box(0,0,width,height)];
    if (self) {
        _plugin = plugin;
        _plugin->addRef();
        _patch = _plugin->patch();
        _root = _patch->library;
        _mouse = NSMakePoint(-10,-10);
        _playing = -1;
        _hoverButton = 0;
        _drag = ParamCount;
        _bankIndex = -1;
        for (unsigned i = 0; i < ParamCount; ++i)
            _lastParams[i] = static_cast<float>(_plugin->getParamNormalized(i));
        [self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
        __weak ElexerumInstrumentView* weak = self;
        _timer = [NSTimer timerWithTimeInterval:1.0/24.0 repeats:YES block:^(NSTimer* t) {
            [weak refresh:t];
        }];
        [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
    }
    return self;
}
- (void)dealloc
{
    [self deactivateEditor];
    if (_plugin) _plugin->release();
}
- (void)deactivateEditor
{
    [_timer invalidate];
    _timer = nil;
    if (_playing >= 0) { _plugin->preview(_playing,false); _playing = -1; }
    if (_drag < ParamCount) { _plugin->endParam(_drag); _drag = ParamCount; }
}
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (void)updateTrackingAreas
{
    [super updateTrackingAreas];
    for (NSTrackingArea* area in self.trackingAreas) [self removeTrackingArea:area];
    NSTrackingArea* area = [[NSTrackingArea alloc] initWithRect:self.bounds
        options:NSTrackingMouseMoved|NSTrackingMouseEnteredAndExited|NSTrackingActiveInActiveApp|NSTrackingInVisibleRect
        owner:self userInfo:nil];
    [self addTrackingArea:area];
}
- (void)refresh:(NSTimer*)timer
{
    bool dirty = false;
    auto next = _plugin->patch();
    if (next != _patch) {
        _patch = std::move(next);
        if (!_patch->library.empty()) _root = _patch->library;
        dirty = true;
    }
    const float peak = _plugin->meter();
    const float nextMeter = std::max(peak, _meter * .84f);
    if (std::abs(nextMeter - _meter) > 1.e-4f || (nextMeter > 1.e-4f)) {
        _meter = nextMeter < 1.e-5f ? 0.f : nextMeter;
        dirty = true;
    }
    for (unsigned i = 0; i < ParamCount; ++i) {
        const float v = static_cast<float>(_plugin->getParamNormalized(i));
        if (std::abs(v - _lastParams[i]) > 1.e-5f) {
            _lastParams[i] = v;
            dirty = true;
        }
    }
    if (dirty) [self setNeedsDisplay:YES];
}
- (void)mouseMoved:(NSEvent*)event
{
    _mouse = [self convertPoint:event.locationInWindow fromView:nil];
    const int nextHover = hoverButtonAt(_mouse);
    if (nextHover != _hoverButton) {
        _hoverButton = nextHover;
        [self setNeedsDisplay:YES];
    }
}
- (void)mouseExited:(NSEvent*)event
{
    _mouse = NSMakePoint(-10,-10);
    if (_hoverButton != 0) {
        _hoverButton = 0;
        [self setNeedsDisplay:YES];
    }
}
- (void)drawWave:(const Osc&)o rect:(NSRect)r index:(int)i
{
    panel(r,0x141A17,0x344038,7);
    for (int j = 1; j < 8; ++j) {
        const CGFloat x = NSMinX(r)+j*NSWidth(r)/8;
        stroke({x,NSMinY(r)+9},{x,NSMaxY(r)-9},rgb(0x252E28));
    }
    const CGFloat middle = NSMidY(r);
    stroke({NSMinX(r)+8,middle},{NSMaxX(r)-8,middle},rgb(0x3C4941));
    if (!o.enabled) {
        label(@"Disabled",NSOffsetRect(r,0,36),12,rgb(0x78847C),NSFontWeightMedium,NSTextAlignmentCenter);
        return;
    }
    if (!o.table && !o.sample && o.regions.empty()) {
        label(@"Sample unavailable",NSOffsetRect(r,0,36),12,rgb(0xAEB8AD),NSFontWeightMedium,NSTextAlignmentCenter);
        return;
    }
    auto* outline = [NSBezierPath bezierPath];
    constexpr int points = 186;
    auto* a = o.sample.get();
    if (!a && !o.regions.empty()) a = o.regions[o.regions.size()/2].audio.get();
    const float frame = o.table ? unit(o.position+2*(_plugin->getParamNormalized(PositionA+i)-.5f))*(o.table->frames-1) : 0;
    for (int j = 0; j < points; ++j) {
        const auto x = static_cast<float>(j)/(points-1);
        float value{};
        if (o.table) value = o.table->at(x,frame);
        else if (a && !a->left.empty()) {
            const auto j0 = static_cast<size_t>(x * (a->left.size()-1));
            const auto stride = std::max<size_t>(1,(a->left.size()/points) / 12);
            for (size_t k = 0; k < 12 && j0+k*stride < a->left.size(); ++k)
                if (std::abs(a->left[j0+k*stride]) > std::abs(value)) value = a->left[j0+k*stride];
            value *= j%2 ? -1.f : 1.f;
        }
        const NSPoint p{NSMinX(r)+9+x*(NSWidth(r)-18),middle-unit(std::abs(value))*(value >= 0 ? 1 : -1)*(NSHeight(r)*.36)};
        if (j == 0) [outline moveToPoint:p]; else [outline lineToPoint:p];
    }
    [[accent(i) colorWithAlphaComponent:.15] setStroke]; [outline setLineWidth:5]; [outline stroke];
    [accent(i) setStroke]; [outline setLineWidth:1.45]; [outline stroke];
}
- (void)drawControl:(const Control&)c
{
    if (c.id >= ParamCount) return;
    const float v = static_cast<float>(_plugin->getParamNormalized(c.id));
    const NSRect r = c.rect;
    const bool macro = c.id >= Macro1 && c.id <= Macro8;
    NSString* title = macro ? str(_patch->macroNames[c.id-Macro1]) : c.title;
    const auto x = NSMinX(r), y = NSMinY(r), w = NSWidth(r);
    if (c.id != Output) label(title,box(x,y,w-21,14),10,rgb(0xA6B3A9),NSFontWeightSemibold,NSTextAlignmentLeft,true);
    NSString* value;
    const auto percent = [](float a) { return [NSString stringWithFormat:@"%d%%",static_cast<int>(std::lround(a*100))]; };
    const auto time = [v](float t) {
        const auto seconds = t*std::exp2(6.f*(v-.5f));
        return seconds >= 1 ? [NSString stringWithFormat:@"%.2fs",seconds] :
            [NSString stringWithFormat:@"%.0fms",seconds*1000];
    };
    const auto& env = _patch->env[0];
    const auto& filter = _patch->filters[0];
    switch (c.id) {
        case Output: value = [NSString stringWithFormat:@"%+.1f",36*(v-.5f)]; break;
        case OscA: case OscB: case OscC: case Noise: case Sub: {
            constexpr std::array<int,5> oscIndex{0,1,2,4,3};
            const auto& osc = _patch->osc[oscIndex[c.id-OscA]];
            value = osc.enabled ? percent(osc.level*std::sqrt(2.f*v)) : @"—";
            break;
        }
        case PositionA: case PositionB: case PositionC: {
            const auto& osc = _patch->osc[c.id-PositionA];
            value = osc.enabled && osc.table ? percent(unit(osc.position+2.f*(v-.5f))) : @"—";
            break;
        }
        case Attack: value = time(env.attack); break;
        case Decay: value = time(env.decay); break;
        case Release: value = time(env.release); break;
        case Sustain: value = percent(unit(env.sustain+2.f*(v-.5f))); break;
        case Resonance: value = percent(unit(filter.resonance+2.f*(v-.5f))); break;
        case Cutoff: {
            const float hz = cutoffHz((filter.enabled ? filter.cut : 1.f) + 1.5f*(v-.5f));
            value = hz >= 1000 ? [NSString stringWithFormat:@"%.1fkHz",hz/1000.f] :
                [NSString stringWithFormat:@"%.0fHz",hz];
            break;
        }
        default: value = percent(v); break;
    }
    label(value,box(x+w-46,y,46,14),10,accent(c.tint),NSFontWeightMedium,NSTextAlignmentRight,true);
    const CGFloat railY = y+NSHeight(r)-6, railW = c.id == Output ? w-37 : w;
    panel(box(x,railY,railW,3),0x405047,0,1.5);
    const CGFloat center = x + railW*(macro ? 0.f : .5f);
    const CGFloat end = x+v*railW;
    stroke({center,railY+1.5},{end,railY+1.5},accent(c.tint),2);
    NSBezierPath* knob = [NSBezierPath bezierPathWithOvalInRect:box(end-3,railY-1.5,6,6)];
    [accent(c.tint) setFill]; [knob fill];
}
- (void)drawRect:(NSRect)dirtyRect
{
    [rgb(0x111613) setFill]; NSRectFill(self.bounds);
    label(@"Elexerum",box(24,19,207,48),36,rgb(0xEAF1E6),NSFontWeightBold);
    label(@"WAVETABLE INSTRUMENT",box(26,68,207,18),10,rgb(0x839388),NSFontWeightSemibold,NSTextAlignmentLeft,true);
    stroke({232,22},{232,89},rgb(0x344239));

    label(_patch->format ? (_patch->format == 1 ? @"SERUM 1  /  FXP" : @"SERUM 2  /  SERUMPRESET") : @"INIT",
        box(254,23,300,15),10,accent(),NSFontWeightSemibold,NSTextAlignmentLeft,true);
    label(str(_patch->name),box(253,38,404,35),24,rgb(0xF1F5ED),NSFontWeightSemibold);
    if (!_patch->author.empty())
        label(str(_patch->author),box(254,71,260,14),11,rgb(0x9CAA9F),NSFontWeightMedium);

    button(@"‹",prevButton,false,NSPointInRect(_mouse,prevButton));
    button(@"›",nextButton,false,NSPointInRect(_mouse,nextButton));
    button(@"Open preset…",openButton,true,NSPointInRect(_mouse,openButton));
    label(@"OUT",box(545,73,34,14),9,rgb(0xAFBDB2),NSFontWeightSemibold,NSTextAlignmentLeft,true);
    for (int i = 0; i < 32; ++i) {
        const float db = _meter > 1e-8f ? 20.f*std::log10(_meter) : -80.f;
        const auto lit = (db + 54.f) / 54.f * 32.f;
        panel(box(673+i*7.2,78,5,5),lit > i ? i > 28 ? 0xF5B87B : 0xC8F46B : 0x2D3831,0,1);
    }

    for (int i = 0; i < 3; ++i) {
        const CGFloat x = 24 + i*297;
        const auto& o = _patch->osc[i];
        panel(box(x,106,286,177),0x202822,0x3A493E);
        NSString* name = [NSString stringWithFormat:@"OSC %c",'A'+i];
        label(name,box(x+14,120,69,19),13,accent(i),NSFontWeightBold,NSTextAlignmentLeft,true);
        NSString* source = o.enabled ? str(o.label) : @"—";
        label(source,box(x+83,120,189,19),12,rgb(0xD2DBCE),NSFontWeightMedium,NSTextAlignmentRight);
        [self drawWave:o rect:box(x+13,143,260,81) index:i];
    }

    label(@"VOICE",box(24,287,140,17),10,rgb(0x8F9D92),NSFontWeightSemibold,NSTextAlignmentLeft,true);
    panel(envelopeRect,0x202822,0x3A493E);
    panel(filterRect,0x202822,0x3A493E);
    panel(sourcesRect,0x202822,0x3A493E);
    label(@"Amplitude envelope",box(38,315,210,21),15,rgb(0xE8F0E6),NSFontWeightSemibold);
    label(@"Filter",box(462,315,130,21),15,rgb(0xE8F0E6),NSFontWeightSemibold);
    label(@"Additional sources",box(658,315,225,21),15,rgb(0xE8F0E6),NSFontWeightSemibold);
    const auto& env = _patch->env[0];
    auto scale = [&](Param id) { return std::exp2(6.f*(_plugin->getParamNormalized(id)-.5f)); };
    const CGFloat a = std::clamp(12.0+48.0*std::sqrt(env.attack*scale(Attack)),12.,95.);
    const CGFloat d = std::clamp(20.0+45.0*std::sqrt(env.decay*scale(Decay)),20.,105.);
    const CGFloat s = unit(env.sustain+2.f*(_plugin->getParamNormalized(Sustain)-.5f));
    const CGFloat r = std::clamp(14.0+56.0*std::sqrt(env.release*scale(Release)),14.,115.);
    const CGFloat start = 48, base = 400, top = 349, end = 409;
    for (int l = 0; l < 4; ++l)
        stroke({start,top+17*l},{end,top+17*l},rgb(0x38463D));
    auto* curve = [NSBezierPath bezierPath];
    [curve moveToPoint:{start,base}];
    [curve curveToPoint:{start+a,top} controlPoint1:{start+a*.3,base} controlPoint2:{start+a*.8,top}];
    const CGFloat y = mix(base,top,s);
    [curve curveToPoint:{start+a+d,y} controlPoint1:{start+a+d*.2,y} controlPoint2:{start+a+d*.6,y}];
    [curve lineToPoint:{end-r,y}];
    [curve curveToPoint:{end,base} controlPoint1:{end-r*.75,base} controlPoint2:{end-r*.35,base}];
    [accent() setStroke]; [curve setLineWidth:2]; [curve stroke];

    constexpr const char* names[]{"Low-pass","High-pass","Band-pass","Notch","Peak","Comb"};
    auto mode = std::clamp(static_cast<int>(_patch->filters[0].mode), 0, 5);
    const bool filterOverride = !_patch->filters[0].enabled && (_plugin->getParamNormalized(Cutoff) - .5) < -.0005;
    NSString* filterStatus = _patch->filters[0].enabled
        ? [NSString stringWithUTF8String:names[mode]]
        : (filterOverride ? [NSString stringWithFormat:@"%s (active)", names[mode]] : @"Bypassed");
    label(filterStatus, box(462,337,156,19),10,rgb(0x94A59A),NSFontWeightMedium);
    label(_patch->osc[4].enabled ? str(_patch->osc[4].label) : @"Disabled",
        box(658,340,111,18),11,rgb(0xACB9AD));
    label(_patch->osc[3].enabled ? str(_patch->osc[3].label) : @"Disabled",
        box(780,340,111,18),11,rgb(0xACB9AD));
    stroke({658,405},{888,405},rgb(0x3D4C41));
    label([NSString stringWithFormat:@"%d %@    %zu effects",_patch->polyphony,
        _patch->polyphony == 1 ? @"voice" : @"voices",_patch->effects.size()],
        box(658,420,226,25),12,rgb(0xB9C8BB),NSFontWeightMedium,NSTextAlignmentLeft,true);

    for (const auto& c : controls()) [self drawControl:c];
    for (int i = 0; i < 28; ++i) {
        const int key = 36 + (i/7)*12 + whites[i%7];
        panel(whiteKey(i),key == _playing ? 0xC8F46B : 0xD6DDD2,0,2);
        if (i%7 == 0) label([NSString stringWithFormat:@"C%d",2+i/7],NSOffsetRect(whiteKey(i),0,35),9,
            rgb(0x48574A),NSFontWeightSemibold,NSTextAlignmentCenter,true);
    }
    for (int i = 0; i < 28; ++i) {
        if (blacks[i%7] < 0) continue;
        const int key = 36 + (i/7)*12 + blacks[i%7];
        panel(blackKey(i),key == _playing ? 0xAED653 : 0x1C2820,0x121A14,2);
    }
    button(@"Init",initButton,false,NSPointInRect(_mouse,initButton));
    button(@"Import log",reportButton,false,NSPointInRect(_mouse,reportButton));
    button(@"Sample library…",rootButton,false,NSPointInRect(_mouse,rootButton));
    NSString* info = _status;
    if (!info) info = _patch->format ?
        [NSString stringWithFormat:@"Imported  ·  %zu modulation routes  ·  %zu notices",_patch->mods.size(),_patch->issues.size()] :
        @"Drop a .fxp or .SerumPreset file to load it";
    label(info,box(25,575,560,27),11,rgb(0xAFBCAF),NSFontWeightMedium);
    stroke({24,613},{904,613},rgb(0x2E3B32));
    label(str(version),box(830,622,74,15),9,rgb(0x76867A),NSFontWeightSemibold,NSTextAlignmentRight,true);

    if (_dragHighlight) {
        auto* overlay = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(self.bounds, 6, 6) xRadius:14 yRadius:14];
        [rgb(0x111613, 0.55) setFill];
        [overlay fill];
        [accent() setStroke];
        [overlay setLineWidth:2.5];
        [overlay stroke];
        NSRect badge = box(width / 2 - 140, height / 2 - 24, 280, 48);
        panel(badge, 0x1C251F, 0xC8F46B, 10);
        label(@"Drop Serum preset to import", NSOffsetRect(badge, 0, 14), 14,
              rgb(0xEAF1E6), NSFontWeightSemibold, NSTextAlignmentCenter);
    }
}

- (void)updateBank:(NSURL*)url
{
    if (!url || url.path.length == 0) return;
    NSError* error;
    NSArray<NSURL*>* all = [[NSFileManager defaultManager] contentsOfDirectoryAtURL:[url URLByDeletingLastPathComponent]
        includingPropertiesForKeys:@[NSURLIsRegularFileKey] options:NSDirectoryEnumerationSkipsHiddenFiles error:&error];
    NSMutableArray<NSURL*>* matching = [NSMutableArray array];
    for (NSURL* entry in all) {
        NSNumber* regular;
        if (presetURL(entry) && [entry getResourceValue:&regular forKey:NSURLIsRegularFileKey error:nil] && regular.boolValue)
            [matching addObject:entry];
    }
    _bank = [matching sortedArrayUsingComparator:^NSComparisonResult(NSURL* a,NSURL* b) {
        return [a.lastPathComponent localizedStandardCompare:b.lastPathComponent];
    }];
    _bankIndex = -1;
    for (NSUInteger i = 0; i < _bank.count; ++i)
        if ([_bank[i].lastPathComponent isEqualToString:url.lastPathComponent]) {
            _bankIndex = static_cast<NSInteger>(i);
            break;
        }
}
- (void)loadURL:(NSURL*)url
{
    [self loadURL:url reusing:{}];
}
- (void)loadURL:(NSURL*)url reusing:(std::shared_ptr<const Patch>)previous
{
    if (_busy || (!previous && (!url || !presetURL(url)))) return;
    _busy = true;
    _status = @"Reading preset and sample assets…";
    [self setNeedsDisplay:YES];
    const auto file = url ? filePath(url) : std::filesystem::path{};
    const auto root = _root;
    Parameters settings{};
    if (previous)
        for (unsigned i = 0; i < ParamCount; ++i) settings[i] = static_cast<float>(_plugin->getParamNormalized(i));
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        std::shared_ptr<const Patch> result;
        std::string error;
        try { result = previous ? importPreset(previous->original,previous->origin,root) : importFile(file,root); }
        catch (const std::exception& e) { error = e.what(); }
        catch (...) { error = "Unknown import error"; }
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_busy = false;
            if (result) {
                self->_plugin->load(result,previous ? &settings : nullptr);
                self->_patch = result;
                self->_status = nil;
                if (!previous) [self updateBank:url];
            } else {
                self->_status = [NSString stringWithFormat:@"Import failed · %@",str(error)];
            }
            [self setNeedsDisplay:YES];
        });
    });
}
- (void)openPreset
{
    NSOpenPanel* dialog = [NSOpenPanel openPanel];
    dialog.canChooseFiles = YES;
    dialog.canChooseDirectories = NO;
    dialog.allowsMultipleSelection = NO;
    NSMutableArray<UTType*>* types = [NSMutableArray array];
    if (UTType* fxp = [UTType typeWithFilenameExtension:@"fxp"]) [types addObject:fxp];
    if (UTType* sp = [UTType typeWithFilenameExtension:@"SerumPreset"]) [types addObject:sp];
    if (types.count > 0) dialog.allowedContentTypes = types;
    dialog.prompt = @"Import";
    if (!_patch->origin.empty())
        dialog.directoryURL = [NSURL fileURLWithPath:str(_patch->origin.parent_path().string()) isDirectory:YES];
    [dialog beginWithCompletionHandler:^(NSModalResponse result) {
        if (result == NSModalResponseOK) [self loadURL:dialog.URL];
    }];
}
- (void)chooseRoot
{
    NSOpenPanel* dialog = [NSOpenPanel openPanel];
    dialog.canChooseFiles = NO;
    dialog.canChooseDirectories = YES;
    dialog.allowsMultipleSelection = NO;
    dialog.message = @"Choose a Serum Presets folder or the folder containing Tables, Samples and Multisamples.";
    dialog.prompt = @"Use folder";
    if (!_root.empty()) dialog.directoryURL = [NSURL fileURLWithPath:str(_root.string()) isDirectory:YES];
    [dialog beginWithCompletionHandler:^(NSModalResponse result) {
        if (result != NSModalResponseOK) return;
        self->_root = filePath(dialog.URL);
        if (!self->_patch->original.empty()) {
            NSURL* url = self->_patch->origin.empty() ? nil :
                [NSURL fileURLWithPath:str(self->_patch->origin.string())];
            [self loadURL:url reusing:self->_patch];
        } else {
            Parameters settings{};
            for (unsigned i = 0; i < ParamCount; ++i)
                settings[i] = static_cast<float>(self->_plugin->getParamNormalized(i));
            auto init = initPatch();
            init->library = self->_root;
            self->_plugin->load(init,&settings);
            self->_patch = std::move(init);
            self->_status = [NSString stringWithFormat:@"Sample library · %@",dialog.URL.lastPathComponent];
            [self setNeedsDisplay:YES];
        }
    }];
}
- (void)showReport
{
    NSAlert* dialog = [NSAlert new];
    dialog.messageText = @"Preset import";
    dialog.informativeText = _patch->format ? str(_patch->name) : @"Load a Serum preset to see its import log.";
    [dialog addButtonWithTitle:@"Done"];
    if (_patch->format) {
        NSMutableString* text = [NSMutableString stringWithFormat:@"Serum %d · %zu modulation routes · %zu effects\n\n",
            _patch->format,_patch->mods.size(),_patch->effects.size()];
        for (const auto& issue : _patch->issues) [text appendFormat:@"• %@\n",str(issue)];
        if (_patch->issues.empty()) [text appendString:@"No missing assets or unmapped routes reported.\n"];
        [text appendString:@"\nElexerum uses its own DSP. Filter, warp and effect response can differ from Serum."];
        NSScrollView* scroll = [[NSScrollView alloc] initWithFrame:box(0,0,430,185)];
        scroll.borderType = NSBezelBorder;
        scroll.hasVerticalScroller = YES;
        NSTextView* content = [[NSTextView alloc] initWithFrame:scroll.bounds];
        content.editable = NO;
        content.selectable = YES;
        content.verticallyResizable = YES;
        content.autoresizingMask = NSViewWidthSizable;
        content.textContainer.widthTracksTextView = YES;
        content.textContainerInset = NSMakeSize(9,9);
        content.font = [NSFont systemFontOfSize:12];
        content.string = text;
        scroll.documentView = content;
        dialog.accessoryView = scroll;
    }
    if (self.window) [dialog beginSheetModalForWindow:self.window completionHandler:nil];
    else [dialog runModal];
}
- (void)moveBank:(NSInteger)step
{
    if (_bankIndex < 0 && !_patch->origin.empty())
        [self updateBank:[NSURL fileURLWithPath:str(_patch->origin.string())]];
    if (_bankIndex < 0 || _bank.count < 2) return;
    const NSInteger count = static_cast<NSInteger>(_bank.count);
    [self loadURL:_bank[(_bankIndex+step+count)%count]];
}
- (int)keyAt:(NSPoint)p
{
    if (!NSPointInRect(p,keysRect)) return -1;
    for (int i = 0; i < 28; ++i)
        if (blacks[i%7] >= 0 && NSPointInRect(p,blackKey(i)))
            return 36+(i/7)*12+blacks[i%7];
    const auto i = std::clamp(static_cast<int>((p.x-keysRect.origin.x)/(keysRect.size.width/28)),0,27);
    return 36+(i/7)*12+whites[i%7];
}
- (void)playKey:(int)note
{
    if (note == _playing) return;
    if (_playing >= 0) _plugin->preview(_playing,false);
    _playing = note;
    if (note >= 0) _plugin->preview(note,true);
    [self setNeedsDisplay:YES];
}
- (void)setControl:(const Control&)c at:(NSPoint)p fine:(bool)fine
{
    const double track = c.id == Output ? NSWidth(c.rect)-37 : NSWidth(c.rect);
    const float value = fine
        ? unit(_dragStartValue + static_cast<float>((p.x - _dragStartX) / (track * 4.0)))
        : unit(static_cast<float>((p.x-NSMinX(c.rect))/track));
    _plugin->editParam(c.id,value);
    [self setNeedsDisplay:YES];
}
- (void)mouseDown:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    if (NSPointInRect(p,reportButton)) { [self showReport]; return; }
    if (!_busy) {
        if (NSPointInRect(p,openButton)) { [self openPreset]; return; }
        if (NSPointInRect(p,prevButton)) { [self moveBank:-1]; return; }
        if (NSPointInRect(p,nextButton)) { [self moveBank:1]; return; }
        if (NSPointInRect(p,rootButton)) { [self chooseRoot]; return; }
        if (NSPointInRect(p,initButton)) {
            auto init = initPatch();
            init->library = _root;
            _plugin->load(init);
            _patch = std::move(init);
            _bank = nil;
            _bankIndex = -1;
            _status = nil;
            [self setNeedsDisplay:YES];
            return;
        }
    }
    if (auto key = [self keyAt:p]; key >= 0) { [self playKey:key]; return; }
    for (const auto& c : controls()) {
        if (c.id >= ParamCount || !NSPointInRect(p,c.rect)) continue;
        _plugin->beginParam(c.id);
        if (event.clickCount > 1) {
            _plugin->editParam(c.id,c.id >= Macro1 && c.id <= Macro8 ?
                _patch->macros[c.id-Macro1] : paramSpec[c.id].initial);
            _plugin->endParam(c.id);
            [self setNeedsDisplay:YES];
        } else {
            _drag = c.id;
            _dragStartX = p.x;
            _dragStartValue = static_cast<float>(_plugin->getParamNormalized(c.id));
            const bool fine = (event.modifierFlags & NSEventModifierFlagShift) != 0;
            if (!fine) [self setControl:c at:p fine:false];
        }
        break;
    }
}
- (void)mouseDragged:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    if (_playing >= 0) {
        auto key = [self keyAt:p];
        if (key >= 0) [self playKey:key];
    }
    if (_drag < ParamCount) {
        const bool fine = (event.modifierFlags & NSEventModifierFlagShift) != 0;
        for (const auto& c : controls())
            if (c.id == _drag) { [self setControl:c at:p fine:fine]; break; }
    }
}
- (void)mouseUp:(NSEvent*)event
{
    if (_playing >= 0) [self playKey:-1];
    if (_drag < ParamCount) { _plugin->endParam(_drag); _drag = ParamCount; }
}
- (void)scrollWheel:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    const CGFloat delta = std::abs(event.scrollingDeltaY) >= std::abs(event.scrollingDeltaX)
        ? event.scrollingDeltaY : event.scrollingDeltaX;
    if (std::abs(delta) < 0.001) return;
    const float step = (event.modifierFlags & NSEventModifierFlagShift) ? 0.002f : 0.01f;
    for (const auto& c : controls()) {
        if (c.id >= ParamCount || !NSPointInRect(p, c.rect)) continue;
        const float cur = static_cast<float>(_plugin->getParamNormalized(c.id));
        const float next = unit(cur + static_cast<float>(delta) * step);
        _plugin->beginParam(c.id);
        _plugin->editParam(c.id, next);
        _plugin->endParam(c.id);
        [self setNeedsDisplay:YES];
        return;
    }
}
- (NSURL*)pasteURL:(id<NSDraggingInfo>)data
{
    return [[data draggingPasteboard] readObjectsForClasses:@[[NSURL class]]
        options:@{NSPasteboardURLReadingFileURLsOnlyKey:@YES}].firstObject;
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender
{
    const bool ok = !_busy && presetURL([self pasteURL:sender]);
    if (ok && !_dragHighlight) {
        _dragHighlight = true;
        [self setNeedsDisplay:YES];
    }
    return ok ? NSDragOperationCopy : NSDragOperationNone;
}
- (void)draggingExited:(id<NSDraggingInfo>)sender
{
    if (_dragHighlight) {
        _dragHighlight = false;
        [self setNeedsDisplay:YES];
    }
}
- (void)draggingEnded:(id<NSDraggingInfo>)sender
{
    if (_dragHighlight) {
        _dragHighlight = false;
        [self setNeedsDisplay:YES];
    }
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender
{
    if (_dragHighlight) {
        _dragHighlight = false;
        [self setNeedsDisplay:YES];
    }
    NSURL* url = [self pasteURL:sender];
    if (_busy || !presetURL(url)) return NO;
    [self loadURL:url];
    return YES;
}
@end

namespace elexerum {
namespace {
class Editor final : public IPlugView {
    Plugin& plugin;
    std::atomic<uint32> refs{1};
    ElexerumInstrumentView* __strong view{};
public:
    explicit Editor(Plugin& model) : plugin(model) { plugin.addRef(); }
    ~Editor() { removed(); plugin.release(); }
    tresult PLUGIN_API queryInterface(const TUID iid, void** out) override {
        if (!out) return kInvalidArgument;
        *out = nullptr;
        if (std::memcmp(iid,IPlugView_iid,16) != 0 && std::memcmp(iid,FUnknown_iid,16) != 0)
            return kNoInterface;
        *out = static_cast<IPlugView*>(this);
        addRef();
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { auto left = --refs; if (!left) delete this; return left; }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString name) override {
        return name && std::strcmp(name,kPlatformTypeNSView) == 0 ? kResultOk : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override {
        if (!parent || view || isPlatformTypeSupported(type) != kResultOk) return kResultFalse;
        view = [[ElexerumInstrumentView alloc] initWithPlugin:&plugin];
        [(__bridge NSView*)parent addSubview:view];
        return kResultOk;
    }
    tresult PLUGIN_API removed() override {
        [view deactivateEditor];
        [view removeFromSuperview];
        view = nil;
        return kResultOk;
    }
    tresult PLUGIN_API onWheel(float) override { return kResultFalse; }
    tresult PLUGIN_API onKeyDown(char16,int16,int16) override { return kResultFalse; }
    tresult PLUGIN_API onKeyUp(char16,int16,int16) override { return kResultFalse; }
    tresult PLUGIN_API getSize(ViewRect* rect) override {
        if (!rect) return kInvalidArgument;
        *rect = ViewRect(0,0,width,height);
        return kResultOk;
    }
    tresult PLUGIN_API onSize(ViewRect* rect) override {
        return rect && rect->getWidth() == width && rect->getHeight() == height ? kResultOk : kResultFalse;
    }
    tresult PLUGIN_API onFocus(TBool) override { return kResultOk; }
    tresult PLUGIN_API setFrame(IPlugFrame*) override { return kResultOk; }
    tresult PLUGIN_API canResize() override { return kResultFalse; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* rect) override {
        if (!rect) return kInvalidArgument;
        rect->right = rect->left + width;
        rect->bottom = rect->top + height;
        return kResultOk;
    }
};
} // namespace
IPlugView* makeEditor(Plugin& p) { return new Editor(p); }
} // namespace elexerum
