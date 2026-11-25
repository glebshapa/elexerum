#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Plugin.hpp"
#include <functional>

using namespace elexerum;

namespace {
constexpr CGFloat W = 1060, H = 704;

NSColor* rgb(unsigned value, CGFloat alpha = 1.0) {
    return [NSColor colorWithSRGBRed:((value >> 16) & 255) / 255.0
                               green:((value >> 8) & 255) / 255.0
                                blue:(value & 255) / 255.0
                               alpha:alpha];
}
NSColor* accent(int i = 0, CGFloat alpha = 1.0) {
    constexpr unsigned colors[]{0xC8F46B, 0x6BE7E8, 0xE39BFF, 0x9FA8FF, 0xFFB86C, 0xFF7B89};
    return rgb(colors[(i % 6 + 6) % 6], alpha);
}
NSString* str(const std::string& text) {
    return [NSString stringWithUTF8String:text.c_str()] ?: @"";
}
NSRect box(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { return NSMakeRect(x, y, w, h); }

void fillRound(NSRect r, NSColor* fill, NSColor* border = nil, CGFloat corner = 8, CGFloat lineW = 1) {
    auto* path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:corner yRadius:corner];
    if (fill) { [fill setFill]; [path fill]; }
    if (border) { [border setStroke]; [path setLineWidth:lineW]; [path stroke]; }
}
void panel(NSRect r, unsigned fill, unsigned border = 0, CGFloat corner = 10) {
    fillRound(r, rgb(fill), border ? rgb(border) : nil, corner, 1.0);
}
void stroke(NSPoint a, NSPoint b, NSColor* color, CGFloat size = 1) {
    auto* path = [NSBezierPath bezierPath];
    [path moveToPoint:a]; [path lineToPoint:b];
    [color setStroke]; [path setLineWidth:size]; [path stroke];
}
void label(NSString* text, NSRect r, CGFloat size, NSColor* color = nil, CGFloat weight = NSFontWeightRegular,
           NSTextAlignment align = NSTextAlignmentLeft, bool mono = false) {
    if (!text) return;
    auto* paragraph = [NSMutableParagraphStyle new];
    paragraph.alignment = align;
    paragraph.lineBreakMode = NSLineBreakByTruncatingTail;
    NSFont* font = mono ? [NSFont monospacedSystemFontOfSize:size weight:weight]
                        : [NSFont systemFontOfSize:size weight:weight];
    [text drawInRect:r withAttributes:@{
        NSFontAttributeName: font,
        NSForegroundColorAttributeName: color ?: rgb(0xE6ECE4),
        NSParagraphStyleAttributeName: paragraph
    }];
}
void drawPill(NSString* text, NSRect r, bool active, bool hover, NSColor* activeCol = nil, CGFloat fontSize = 10.5) {
    NSColor* ac = activeCol ?: accent(0);
    NSColor* bg = active ? [ac colorWithAlphaComponent:hover ? 0.28 : 0.20]
                         : rgb(hover ? 0x2A342E : 0x1B221E);
    NSColor* bd = active ? [ac colorWithAlphaComponent:0.85] : rgb(hover ? 0x45564C : 0x303B34);
    fillRound(r, bg, bd, 5.5, 1.0);
    NSColor* fg = active ? ac : rgb(hover ? 0xE8EFE6 : 0xA8B6AC);
    const CGFloat ty = NSMinY(r) + std::floor((NSHeight(r) - (fontSize + 4)) * 0.5);
    label(text, box(NSMinX(r) + 3, ty, NSWidth(r) - 6, fontSize + 5), fontSize, fg,
          NSFontWeightSemibold, NSTextAlignmentCenter, true);
}
void drawSolidButton(NSString* text, NSRect r, bool primary, bool hover, CGFloat fontSize = 11) {
    NSColor* bg = primary ? rgb(hover ? 0xDCFCA0 : 0xC8F46B) : rgb(hover ? 0x2F3A33 : 0x202823);
    NSColor* bd = primary ? nil : rgb(hover ? 0x4B5C51 : 0x35423A);
    fillRound(r, bg, bd, 6.5, 1.0);
    const CGFloat ty = NSMinY(r) + std::floor((NSHeight(r) - (fontSize + 4)) * 0.5);
    label(text, box(NSMinX(r) + 4, ty, NSWidth(r) - 8, fontSize + 5), fontSize,
          primary ? rgb(0x12190B) : rgb(0xE5ECE4), NSFontWeightSemibold, NSTextAlignmentCenter, false);
}

// Precision rotary knob (flipped coordinate space: +Y is down, 0 rad is +X, +angle is clockwise)
void drawRotaryKnob(NSRect r, float norm, NSColor* col, NSString* title, NSString* readout,
                    bool bipolar = false, bool hover = false, bool dimmed = false) {
    norm = unit(norm);
    const CGFloat cx = NSMidX(r);
    const CGFloat maxRad = NSHeight(r) < 58 ? 13.0 : 17.0;
    const CGFloat radius = std::min(NSWidth(r) * 0.40, maxRad);
    const CGFloat cy = NSMinY(r) + radius + 3.0;
    const CGFloat startDeg = 135.0; // bottom-left in flipped coords
    const CGFloat sweepDeg = 270.0;
    const CGFloat valDeg = startDeg + norm * sweepDeg;

    auto arcPath = [&](CGFloat rad, CGFloat a0, CGFloat a1) {
        NSBezierPath* p = [NSBezierPath bezierPath];
        [p appendBezierPathWithArcWithCenter:NSMakePoint(cx, cy) radius:rad
                                  startAngle:a0 endAngle:a1 clockwise:NO];
        [p setLineCapStyle:NSLineCapStyleRound];
        return p;
    };

    // Background track
    NSBezierPath* track = arcPath(radius, startDeg, startDeg + sweepDeg);
    [rgb(0x2A352F) setStroke];
    [track setLineWidth:3.0];
    [track stroke];

    // Active value arc
    NSColor* drawCol = dimmed ? rgb(0x526058) : col;
    if (!dimmed) {
        CGFloat a0 = bipolar ? (startDeg + 135.0) : startDeg;
        CGFloat a1 = valDeg;
        if (a1 < a0) std::swap(a0, a1);
        if (a1 - a0 > 0.5) {
            NSBezierPath* glow = arcPath(radius, a0, a1);
            [[drawCol colorWithAlphaComponent:0.22] setStroke];
            [glow setLineWidth:6.0];
            [glow stroke];

            NSBezierPath* valArc = arcPath(radius, a0, a1);
            [drawCol setStroke];
            [valArc setLineWidth:2.8];
            [valArc stroke];
        }
    }

    // Knob cap body
    const CGFloat capR = radius - 4.2;
    NSRect capRect = box(cx - capR, cy - capR, capR * 2, capR * 2);
    NSBezierPath* cap = [NSBezierPath bezierPathWithOvalInRect:capRect];
    [rgb(hover ? 0x2B342F : 0x1D2420) setFill];
    [cap fill];
    [rgb(hover ? 0x4E6055 : 0x35423A) setStroke];
    [cap setLineWidth:1.0];
    [cap stroke];

    // Indicator pointer line
    const CGFloat rad = valDeg * M_PI / 180.0;
    const NSPoint p0 = NSMakePoint(cx + std::cos(rad) * (capR * 0.25), cy + std::sin(rad) * (capR * 0.25));
    const NSPoint p1 = NSMakePoint(cx + std::cos(rad) * (capR - 1.2), cy + std::sin(rad) * (capR - 1.2));
    stroke(p0, p1, dimmed ? rgb(0x637269) : drawCol, 2.0);

    // Title + Readout below
    const CGFloat textY = cy + radius + 2.0;
    if (title.length > 0) {
        label(title, box(NSMinX(r) - 4, textY, NSWidth(r) + 8, 12), 8.5,
              rgb(dimmed ? 0x5D6B62 : 0x8F9E94), NSFontWeightSemibold, NSTextAlignmentCenter, true);
    }
    if (readout.length > 0) {
        label(readout, box(NSMinX(r) - 6, textY + 11, NSWidth(r) + 12, 12), 9.0,
              dimmed ? rgb(0x5E6C64) : rgb(0xDDE6DC), NSFontWeightMedium, NSTextAlignmentCenter, true);
    }
}

bool presetURL(NSURL* url) {
    if (!url) return false;
    NSString* ext = url.pathExtension.lowercaseString;
    return [ext isEqualToString:@"fxp"] || [ext isEqualToString:@"serumpreset"] || [ext isEqualToString:@"elxp"];
}
std::filesystem::path filePath(NSURL* url) {
    const char* raw = url.fileSystemRepresentation;
    return raw ? std::filesystem::path(raw) : std::filesystem::path{};
}

// Formatting & naming helpers
const char* warpName(Warp w) {
    switch (w) {
        case Warp::Off: return "Off";
        case Warp::Sync: return "Sync";
        case Warp::BendUp: return "Bend+";
        case Warp::BendDown: return "Bend-";
        case Warp::BendBoth: return "Bend±";
        case Warp::Pulse: return "PWM";
        case Warp::Asym: return "Asym";
        case Warp::Mirror: return "Mirror";
        case Warp::Quantize: return "Quant";
        case Warp::FM: return "FM";
        case Warp::PD: return "PD";
        case Warp::AM: return "AM";
        case Warp::Ring: return "Ring";
        case Warp::EvenOdd: return "EvOdd";
        case Warp::Lowpass: return "LPF";
        case Warp::Tube: return "Tube";
        case Warp::Fold: return "Fold";
    }
    return "Off";
}
const char* filterModeLabel(const Filter& f) {
    switch (f.mode) {
        case FilterMode::Low: return f.stages >= 2 ? "LP 24" : "LP 12";
        case FilterMode::High: return f.stages >= 2 ? "HP 24" : "HP 12";
        case FilterMode::Band: return f.stages >= 2 ? "BP 24" : "BP 12";
        case FilterMode::Notch: return "Notch";
        case FilterMode::Peak: return "Peak";
        case FilterMode::Comb: return "Comb";
    }
    return "LP 12";
}
void cycleFilterMode(Filter& f, int dir) {
    struct ModePair { FilterMode mode; int stages; };
    constexpr std::array<ModePair, 9> modes{{
        {FilterMode::Low, 1}, {FilterMode::Low, 2},
        {FilterMode::High, 1}, {FilterMode::High, 2},
        {FilterMode::Band, 1}, {FilterMode::Band, 2},
        {FilterMode::Notch, 1}, {FilterMode::Peak, 1}, {FilterMode::Comb, 1}
    }};
    int cur = 0;
    for (int i = 0; i < 9; ++i)
        if (modes[i].mode == f.mode && (i >= 6 || modes[i].stages == f.stages)) { cur = i; break; }
    cur = (cur + dir + 9) % 9;
    f.mode = modes[cur].mode;
    f.stages = modes[cur].stages;
}
const char* fxTitle(const Effect& e) {
    switch (e.kind) {
        case FxKind::Distortion: return "DISTORTION";
        case FxKind::Delay: return "DELAY";
        case FxKind::Reverb: return "REVERB";
        case FxKind::Chorus: return e.variant == 1 ? "HYPER / DIM" : "CHORUS";
        case FxKind::Flanger: return "FLANGER";
        case FxKind::Phaser: return "PHASER";
        case FxKind::Compressor: return e.variant == 1 ? "OTT COMP" : "COMPRESSOR";
        case FxKind::EQ: return "EQUALIZER";
        case FxKind::Filter: return "FX FILTER";
        case FxKind::Width: return "STEREO WIDTH";
        case FxKind::Shift: return "FREQ SHIFT";
    }
    return "EFFECT";
}
const char* fxShort(const Effect& e) {
    switch (e.kind) {
        case FxKind::Distortion: return "DIST";
        case FxKind::Delay: return "DLY";
        case FxKind::Reverb: return "VERB";
        case FxKind::Chorus: return e.variant == 1 ? "HYP" : "CHR";
        case FxKind::Flanger: return "FLG";
        case FxKind::Phaser: return "PHS";
        case FxKind::Compressor: return e.variant == 1 ? "OTT" : "CMP";
        case FxKind::EQ: return "EQ";
        case FxKind::Filter: return "FLT";
        case FxKind::Width: return "WID";
        case FxKind::Shift: return "SHF";
    }
    return "FX";
}
int fxTint(FxKind k) {
    switch (k) {
        case FxKind::Distortion: return 4;
        case FxKind::Delay: return 1;
        case FxKind::Reverb: return 3;
        case FxKind::Chorus: return 2;
        case FxKind::Flanger: return 1;
        case FxKind::Phaser: return 2;
        case FxKind::Compressor: return 0;
        case FxKind::EQ: return 4;
        case FxKind::Filter: return 1;
        case FxKind::Width: return 3;
        case FxKind::Shift: return 5;
    }
    return 0;
}
const char* distVariantName(int v) {
    constexpr std::array<const char*, 5> names{"Tube", "Crush", "Diode", "Hard", "Fold"};
    return names[std::clamp(v, 0, 4)];
}
std::string modSourceName(int src) {
    if (src == 1) return "ModWhl";
    if (src >= 2 && src <= 5) return "Env " + std::to_string(src - 1);
    if (src >= 6 && src <= 15) return "LFO " + std::to_string(src - 5);
    if (src == 16) return "Velocity";
    if (src == 17) return "Note";
    if (src == 18) return "Pressure";
    if (src == 19) return "Aftertch";
    if (src == 20) return "Noise";
    if (src == 21) return "Rand 1";
    if (src == 22) return "Rand 2";
    if (src >= 25 && src <= 32) return "Macro " + std::to_string(src - 24);
    if (src == 33) return "PitchBnd";
    if (src == 37) return "Rel Vel";
    if (src == 38) return "Fixed";
    return "None";
}
std::string modDestName(const Mod& m) {
    auto oscLbl = [&](int i) -> std::string {
        constexpr const char* n[5]{"Osc A", "Osc B", "Osc C", "Noise", "Sub"};
        return n[std::clamp(i, 0, 4)];
    };
    switch (m.target) {
        case ModTarget::Level: return oscLbl(m.index) + " Level";
        case ModTarget::Pan: return oscLbl(m.index) + " Pan";
        case ModTarget::Pitch: return oscLbl(m.index) + " Pitch";
        case ModTarget::Position: return oscLbl(m.index) + " WT Pos";
        case ModTarget::Warp1: return oscLbl(m.index) + " Warp 1";
        case ModTarget::Warp2: return oscLbl(m.index) + " Warp 2";
        case ModTarget::Detune: return oscLbl(m.index) + " Detune";
        case ModTarget::Width: return oscLbl(m.index) + " Width";
        case ModTarget::Cutoff: return "Flt " + std::to_string(m.index + 1) + " Cut";
        case ModTarget::Resonance: return "Flt " + std::to_string(m.index + 1) + " Reso";
        case ModTarget::Drive: return "Flt " + std::to_string(m.index + 1) + " Drive";
        case ModTarget::FilterMix: return "Flt " + std::to_string(m.index + 1) + " Mix";
        case ModTarget::Amp: return "Voice Amp";
        case ModTarget::Tuning: return "Master Tune";
        case ModTarget::Master: return "Master Vol";
        case ModTarget::Attack: return "Env " + std::to_string(m.index + 1) + " Atk";
        case ModTarget::Decay: return "Env " + std::to_string(m.index + 1) + " Dec";
        case ModTarget::Sustain: return "Env " + std::to_string(m.index + 1) + " Sus";
        case ModTarget::Release: return "Env " + std::to_string(m.index + 1) + " Rel";
        case ModTarget::LfoRate: return "LFO " + std::to_string(m.index + 1) + " Rate";
        case ModTarget::FxWet: return "FX " + std::to_string(m.index + 1) + " Mix";
        case ModTarget::FxDrive: return "FX " + std::to_string(m.index + 1) + " Drive";
        case ModTarget::FxRate: return "FX " + std::to_string(m.index + 1) + " Rate";
        case ModTarget::FxFrequency: return "FX " + std::to_string(m.index + 1) + " Freq";
        case ModTarget::FxResonance: return "FX " + std::to_string(m.index + 1) + " Reso";
        case ModTarget::FxTime: return "FX " + std::to_string(m.index + 1) + " Time";
        case ModTarget::FxFeedback: return "FX " + std::to_string(m.index + 1) + " Fdbk";
        case ModTarget::FxGain: return "FX " + std::to_string(m.index + 1) + " Gain";
        case ModTarget::FxWidth: return "FX " + std::to_string(m.index + 1) + " Width";
    }
    return "Target";
}

constexpr std::array<float, 11> syncRates{0.0625f, 0.125f, 0.25f, 0.5f, 1.f, 2.f, 3.f, 4.f, 6.f, 8.f, 16.f};
constexpr std::array<const char*, 11> syncRateLabels{"4 Bar", "2 Bar", "1 Bar", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64"};
int nearestSyncRate(float r) {
    int best = 4; float d = 1e9f;
    for (int i = 0; i < 11; ++i) {
        const float err = std::abs(std::log2(std::max(r, 1e-4f)) - std::log2(syncRates[i]));
        if (err < d) { d = err; best = i; }
    }
    return best;
}

float timeToNorm(float sec, float maxSec = 10.f) {
    return unit(std::pow(std::clamp(sec, 0.f, maxSec) / maxSec, 0.30f));
}
float normToTime(float n, float maxSec = 10.f) {
    return maxSec * std::pow(unit(n), 1.f / 0.30f);
}
NSString* fmtTime(float sec) {
    return sec >= 1.f ? [NSString stringWithFormat:@"%.2fs", sec]
                      : [NSString stringWithFormat:@"%.0fms", sec * 1000.f];
}
NSString* fmtHz(float hz) {
    return hz >= 1000.f ? [NSString stringWithFormat:@"%.1fk", hz / 1000.f]
                        : [NSString stringWithFormat:@"%.0fHz", hz];
}
NSString* fmtPct(float v) {
    return [NSString stringWithFormat:@"%d%%", static_cast<int>(std::lround(v * 100.f))];
}

// Keyboard geometry
constexpr NSRect keysRect{{86, 616}, {958, 54}};
constexpr int whites[]{0, 2, 4, 5, 7, 9, 11};
constexpr int blacks[]{1, 3, -1, 6, 8, 10, -1};
NSRect whiteKey(int i) {
    const CGFloat w = keysRect.size.width / 28.0;
    return box(keysRect.origin.x + i * w, keysRect.origin.y, w - 1.0, keysRect.size.height);
}
NSRect blackKey(int i) {
    const auto white = whiteKey(i);
    return box(NSMaxX(white) - 9.5, white.origin.y, 19.0, 33.0);
}

// Preset browser entry
struct BrowserItem {
    bool factory{};
    int factoryIndex{-1};
    std::string name, category, author, formatTag, desc;
    std::filesystem::path path;
};

// Interactive declarative hit targets
struct ButtonHit {
    NSRect rect;
    std::function<void()> onClick;
};
struct DragHit {
    NSRect rect;
    float initialValue{};
    float resetValue{};
    bool horizontal{};
    ParamID vstParam{ParamCount}; // if < ParamCount, drives VST3 host automation
    std::function<void(float)> onChange;
};

} // namespace

@interface ElexerumInstrumentView : NSView {
    Plugin* _plugin;
    std::shared_ptr<const Patch> _patch;
    std::filesystem::path _root;
    NSArray<NSURL*>* _bank;
    NSInteger _bankIndex;
    int _activeFactoryIndex;
    NSPoint _mouse;
    NSTimer* _timer;
    NSString* _status;
    bool _busy;
    bool _dragHighlight;
    int _playing;
    int _tab;            // 0=OSC, 1=FX, 2=MATRIX, 3=PRESETS
    int _selFilter;      // 0 or 1
    int _selEnv;         // 0..3
    int _selLfo;         // 0..3
    int _presetCat;      // 0=All, 1=Factory, 2=Bass, 3=Lead, 4=Pad, 5=Pluck, 6=Keys, 7=FX, 8=Folder
    int _presetScroll;
    int _matrixScroll;
    int _fxScroll;
    float _meter;
    int _voices;
    Parameters _lastParams;
    std::array<float, 256> _scope;
    std::vector<ButtonHit> _buttons;
    std::vector<DragHit> _drags;
    int _activeDrag;
    NSPoint _dragOrigin;
    float _dragStartVal;
    bool _drawingLfo;
    NSRect _lfoCanvasRect;
    int _lastLfoIdx;
}
- (instancetype)initWithPlugin:(Plugin*)plugin;
- (void)refresh:(NSTimer*)timer;
- (void)loadURL:(NSURL*)url reusing:(std::shared_ptr<const Patch>)previous;
- (void)selectTab:(NSInteger)tab;
- (void)deactivateEditor;
@end

@implementation ElexerumInstrumentView

- (instancetype)initWithPlugin:(Plugin*)plugin
{
    self = [super initWithFrame:box(0, 0, W, H)];
    if (self) {
        _plugin = plugin;
        _plugin->addRef();
        _patch = _plugin->patch();
        _root = _patch->library;
        _mouse = NSMakePoint(-100, -100);
        _playing = -1;
        _bankIndex = -1;
        _activeFactoryIndex = -1;
        _activeDrag = -1;
        _lastLfoIdx = -1;
        _scope.fill(0.f);
        for (unsigned i = 0; i < ParamCount; ++i)
            _lastParams[i] = static_cast<float>(_plugin->getParamNormalized(i));
        [self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
        __weak ElexerumInstrumentView* weak = self;
        _timer = [NSTimer timerWithTimeInterval:1.0 / 30.0 repeats:YES block:^(NSTimer* t) {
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
    if (_playing >= 0) { _plugin->preview(_playing, false); _playing = -1; }
    if (_activeDrag >= 0 && _activeDrag < static_cast<int>(_drags.size()) &&
        _drags[_activeDrag].vstParam < ParamCount) {
        _plugin->endParam(_drags[_activeDrag].vstParam);
    }
    _activeDrag = -1;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }

- (void)selectTab:(NSInteger)tab
{
    _tab = std::clamp(static_cast<int>(tab), 0, 3);
    [self setNeedsDisplay:YES];
}

- (void)updateTrackingAreas
{
    [super updateTrackingAreas];
    for (NSTrackingArea* area in self.trackingAreas) [self removeTrackingArea:area];
    NSTrackingArea* area = [[NSTrackingArea alloc] initWithRect:self.bounds
        options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                NSTrackingActiveInActiveApp | NSTrackingInVisibleRect
        owner:self userInfo:nil];
    [self addTrackingArea:area];
}

- (void)mutatePatch:(void (^)(Patch&))fn
{
    auto next = std::make_shared<Patch>(*_patch);
    fn(*next);
    next->modified = true;
    _patch = next;
    _plugin->updateLive(next);
    [self setNeedsDisplay:YES];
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
    const float nextMeter = std::max(peak, _meter * 0.85f);
    if (std::abs(nextMeter - _meter) > 1.e-4f || nextMeter > 1.e-4f) {
        _meter = nextMeter < 1.e-5f ? 0.f : nextMeter;
        dirty = true;
    }
    const int vc = _plugin->activeVoices();
    if (vc != _voices || vc > 0) {
        _voices = vc;
        dirty = true;
    }
    for (unsigned i = 0; i < ParamCount; ++i) {
        const float v = static_cast<float>(_plugin->getParamNormalized(i));
        if (std::abs(v - _lastParams[i]) > 1.e-5f) {
            _lastParams[i] = v;
            dirty = true;
        }
    }
    if (dirty) {
        _plugin->copyScope(_scope.data(), _scope.size());
        [self setNeedsDisplay:YES];
    }
}

- (void)mouseMoved:(NSEvent*)event
{
    _mouse = [self convertPoint:event.locationInWindow fromView:nil];
    [self setNeedsDisplay:YES];
}
- (void)mouseExited:(NSEvent*)event
{
    _mouse = NSMakePoint(-100, -100);
    [self setNeedsDisplay:YES];
}

// Build combined filtered preset browser list
- (std::vector<BrowserItem>)browserItems
{
    std::vector<BrowserItem> list;
    constexpr const char* catNames[]{"All", "Factory", "Bass", "Lead", "Pad", "Pluck", "Keys", "FX", "Folder"};
    const std::string wantCat = catNames[std::clamp(_presetCat, 0, 8)];

    if (_presetCat != 8) {
        const int n = factoryPresetCount();
        for (int i = 0; i < n; ++i) {
            const auto& m = factoryPresetMeta(i);
            if (_presetCat >= 2 && _presetCat <= 7 && m.category != wantCat) continue;
            list.push_back({true, i, m.name, m.category, m.author, "FACTORY", m.description, {}});
        }
    }
    if (_presetCat == 0 || _presetCat == 8) {
        for (NSURL* u in _bank) {
            auto path = filePath(u);
            NSString* ext = u.pathExtension.lowercaseString;
            std::string tag = [ext isEqualToString:@"fxp"] ? "SERUM 1" :
                              [ext isEqualToString:@"elxp"] ? "ELXP" : "SERUM 2";
            list.push_back({false, -1, path.stem().string(), "Folder", "External", tag, path.parent_path().filename().string(), path});
        }
    }
    return list;
}

- (void)loadFactoryAt:(int)index
{
    if (index < 0 || index >= factoryPresetCount()) return;
    auto p = loadFactoryPreset(index);
    p->library = _root;
    _activeFactoryIndex = index;
    _bankIndex = -1;
    _plugin->load(p);
    _patch = std::move(p);
    _status = nil;
    [self setNeedsDisplay:YES];
}

- (void)stepPreset:(int)dir
{
    if (_bank.count >= 2 && _bankIndex >= 0) {
        const NSInteger count = static_cast<NSInteger>(_bank.count);
        [self loadURL:_bank[(_bankIndex + dir + count) % count]];
        return;
    }
    const int n = factoryPresetCount();
    if (n <= 0) return;
    int nextIdx = _activeFactoryIndex < 0 ? (dir > 0 ? 0 : n - 1) : (_activeFactoryIndex + dir + n) % n;
    [self loadFactoryAt:nextIdx];
}

// =========================================================================
// DRAWING HELPERS (registering hit areas simultaneously -> pixel-exact!)
// =========================================================================

- (void)addButton:(NSRect)r action:(std::function<void()>)fn
{
    _buttons.push_back({r, std::move(fn)});
}

- (void)knob:(NSRect)r val:(float)v def:(float)def col:(NSColor*)col title:(NSString*)title
     readout:(NSString*)readout bipolar:(bool)bipolar dimmed:(bool)dimmed
    vstParam:(ParamID)vst onChange:(std::function<void(float)>)fn
{
    const bool hover = NSPointInRect(_mouse, r);
    drawRotaryKnob(r, v, col, title, readout, bipolar, hover, dimmed);
    _drags.push_back({r, v, def, false, vst, std::move(fn)});
}

// 3D Stacked Wavetable Visualizer (Serum-style!)
- (void)drawWavetable3D:(const Osc&)o rect:(NSRect)r index:(int)i
{
    panel(r, 0x0E1311, 0x2B3831, 7);
    const CGFloat padX = 8, padY = 8;
    const CGFloat iw = NSWidth(r) - padX * 2;
    const CGFloat ih = NSHeight(r) - padY * 2;
    const CGFloat midY = NSMidY(r);

    // Subtle oscilloscope grid
    for (int g = 1; g < 6; ++g) {
        const CGFloat gx = NSMinX(r) + padX + g * iw / 6.0;
        stroke({gx, NSMinY(r) + 6}, {gx, NSMaxY(r) - 6}, rgb(0x1B241F));
    }
    stroke({NSMinX(r) + 6, midY}, {NSMaxX(r) - 6, midY}, rgb(0x28352E));

    if (!o.enabled) {
        label(@"OFF — click OSC to enable", NSOffsetRect(r, 0, ih * 0.42), 10,
              rgb(0x69786F), NSFontWeightMedium, NSTextAlignmentCenter, true);
        return;
    }
    if (!o.table && !o.sample && o.regions.empty()) {
        label(@"Sample unavailable", NSOffsetRect(r, 0, ih * 0.42), 10,
              rgb(0x9EAE9F), NSFontWeightMedium, NSTextAlignmentCenter, true);
        return;
    }

    const float trimPos = static_cast<float>(_plugin->getParamNormalized(PositionA + i) - 0.5) * 2.f;
    const float posNorm = unit(o.position + trimPos);

    if (o.table) {
        const int frames = o.table->frames;
        const int slices = frames > 1 ? 7 : 1;
        // Draw back-to-front 3D stacked slices
        for (int s = slices - 1; s >= 1; --s) {
            const float depth = static_cast<float>(s) / static_cast<float>(slices);
            const float slicePos = wrap(posNorm + depth * 0.65f);
            const float frameF = slicePos * static_cast<float>(frames - 1);
            const CGFloat shiftY = -depth * 17.0;
            const CGFloat shiftX = depth * 12.0;
            const CGFloat scaleX = 1.0 - depth * 0.14;
            auto* path = [NSBezierPath bezierPath];
            constexpr int pts = 72;
            for (int k = 0; k < pts; ++k) {
                const float ph = static_cast<float>(k) / (pts - 1);
                const float yVal = o.table->at(ph, frameF);
                const CGFloat px = NSMinX(r) + padX + shiftX + ph * iw * scaleX;
                const CGFloat py = midY + 7.0 + shiftY - std::clamp(yVal, -1.2f, 1.2f) * (ih * 0.25);
                if (k == 0) [path moveToPoint:{px, py}]; else [path lineToPoint:{px, py}];
            }
            [[accent(i) colorWithAlphaComponent:0.06 + 0.16 * (1.0 - depth)] setStroke];
            [path setLineWidth:1.0];
            [path stroke];
        }

        // Foreground active frame (with live warp preview!)
        const float activeFrame = posNorm * static_cast<float>(frames - 1);
        auto* fg = [NSBezierPath bezierPath];
        auto* fillP = [NSBezierPath bezierPath];
        constexpr int pts = 140;
        const CGFloat fgBaseY = midY + (slices > 1 ? 8.0 : 0.0);
        const CGFloat fgAmp = ih * (slices > 1 ? 0.30 : 0.37);
        for (int k = 0; k < pts; ++k) {
            float ph = static_cast<float>(k) / (pts - 1);
            // Preview Warp 0 visually
            const auto& w0 = o.warps[0];
            const float wa = std::clamp(w0.amount, -1.f, 1.f);
            if (std::abs(wa) > 0.001f) {
                switch (w0.mode) {
                    case Warp::Sync: ph = wrap(ph * (1.f + 5.f * std::abs(wa))); break;
                    case Warp::BendUp: ph = mix(ph, ph * ph, std::abs(wa)); break;
                    case Warp::BendDown: ph = mix(ph, 1.f - (1.f - ph) * (1.f - ph), std::abs(wa)); break;
                    case Warp::BendBoth: ph = wrap(ph + wa * 0.15f * std::sin(2.f * elexerum::pi * ph)); break;
                    case Warp::Pulse: {
                        const float m = std::clamp(0.5f + 0.45f * wa, 0.04f, 0.96f);
                        ph = ph < m ? ph * 0.5f / m : 0.5f + (ph - m) * 0.5f / (1.f - m);
                        break;
                    }
                    case Warp::Mirror: ph = mix(ph, 1.f - std::abs(2.f * ph - 1.f), std::abs(wa)); break;
                    case Warp::Quantize: {
                        const float q = 2.f + 48.f * (1.f - std::abs(wa));
                        ph = std::floor(ph * q) / q;
                        break;
                    }
                    default: break;
                }
            }
            float yVal = o.table->at(ph, activeFrame);
            if (std::abs(wa) > 0.001f) {
                if (w0.mode == Warp::Tube) yVal = mix(yVal, std::tanh(yVal * (1.f + 9.f * std::abs(wa))), std::abs(wa));
                else if (w0.mode == Warp::Fold) yVal = mix(yVal, std::sin(yVal * (1.f + 7.f * std::abs(wa))), std::abs(wa));
            }
            const CGFloat px = NSMinX(r) + padX + (static_cast<float>(k) / (pts - 1)) * iw;
            const CGFloat py = fgBaseY - std::clamp(yVal, -1.15f, 1.15f) * fgAmp;
            if (k == 0) {
                [fg moveToPoint:{px, py}];
                [fillP moveToPoint:{px, fgBaseY}];
                [fillP lineToPoint:{px, py}];
            } else {
                [fg lineToPoint:{px, py}];
                [fillP lineToPoint:{px, py}];
            }
        }
        [fillP lineToPoint:{NSMinX(r) + padX + iw, fgBaseY}];
        [fillP closePath];
        [[accent(i) colorWithAlphaComponent:0.11] setFill];
        [fillP fill];
        [[accent(i) colorWithAlphaComponent:0.22] setStroke];
        [fg setLineWidth:4.5];
        [fg stroke];
        [accent(i) setStroke];
        [fg setLineWidth:1.6];
        [fg stroke];

        // Frame badge
        if (frames > 1) {
            const int fIdx = static_cast<int>(std::lround(activeFrame)) + 1;
            label([NSString stringWithFormat:@"%d/%d", fIdx, frames],
                  box(NSMaxX(r) - 48, NSMinY(r) + 4, 42, 12), 8.5,
                  rgb(0x7F9085), NSFontWeightMedium, NSTextAlignmentRight, true);
        }
        // Vertical drag directly on 3D canvas morphs WT Position!
        _drags.push_back({r, posNorm, 0.f, false, ParamCount, [self, i](float v) {
            self->_plugin->setParamNormalized(PositionA + i, 0.5f);
            [self mutatePatch:^(Patch& p) { p.osc[i].position = unit(v); }];
        }});
    } else {
        // Sample / Granular / Multisample waveform preview
        auto* a = o.sample.get();
        if (!a && !o.regions.empty()) a = o.regions[o.regions.size() / 2].audio.get();
        if (a && !a->left.empty()) {
            auto* fg = [NSBezierPath bezierPath];
            constexpr int pts = 140;
            for (int k = 0; k < pts; ++k) {
                const float x = static_cast<float>(k) / (pts - 1);
                const auto j0 = static_cast<size_t>(x * (a->left.size() - 1));
                const auto stride = std::max<size_t>(1, (a->left.size() / pts) / 10);
                float val = 0.f;
                for (size_t s = 0; s < 10 && j0 + s * stride < a->left.size(); ++s)
                    if (std::abs(a->left[j0 + s * stride]) > std::abs(val)) val = a->left[j0 + s * stride];
                val *= (k % 2) ? -1.f : 1.f;
                const CGFloat px = NSMinX(r) + padX + x * iw;
                const CGFloat py = midY - std::clamp(val, -1.f, 1.f) * (ih * 0.38);
                if (k == 0) [fg moveToPoint:{px, py}]; else [fg lineToPoint:{px, py}];
            }
            [accent(i) setStroke];
            [fg setLineWidth:1.3];
            [fg stroke];
        }
        NSString* badge = o.kind == OscKind::Granular ? @"GRANULAR" :
                          o.kind == OscKind::Multisample ? @"SFZ" : @"SAMPLE";
        label(badge, box(NSMinX(r) + 6, NSMinY(r) + 4, 68, 12), 8.5,
              accent(i), NSFontWeightBold, NSTextAlignmentLeft, true);
    }
}

// Live Filter Magnitude Frequency Response Plot
- (void)drawFilterResponse:(const Filter&)f cutEff:(float)cutEff resoEff:(float)resoEff rect:(NSRect)r
{
    panel(r, 0x0E1311, 0x2B3831, 6);
    const CGFloat pad = 6;
    const CGFloat iw = NSWidth(r) - pad * 2;
    const CGFloat ih = NSHeight(r) - pad * 2;
    const CGFloat baseY = NSMinY(r) + pad + ih * 0.56;

    // Grid
    for (int g = 1; g < 4; ++g) {
        const CGFloat gx = NSMinX(r) + pad + g * iw / 4.0;
        stroke({gx, NSMinY(r) + 4}, {gx, NSMaxY(r) - 4}, rgb(0x1C2520));
    }
    stroke({NSMinX(r) + 4, baseY}, {NSMaxX(r) - 4, baseY}, rgb(0x28352E));

    const float fc = cutoffHz(cutEff);
    const float q = 0.6f + 6.5f * resoEff * resoEff;
    const int stages = std::clamp(f.stages, 1, 2);

    auto* curve = [NSBezierPath bezierPath];
    auto* fillP = [NSBezierPath bezierPath];
    constexpr int pts = 76;
    for (int i = 0; i < pts; ++i) {
        const float xn = static_cast<float>(i) / (pts - 1);
        const float hz = 20.f * std::pow(1000.f, xn); // 20Hz..20kHz log scale
        const float w = hz / std::max(fc, 10.f);
        const float w2 = w * w;
        const float denom = std::sqrt((1.f - w2) * (1.f - w2) + (w / q) * (w / q));
        float mag = 1.f;
        switch (f.mode) {
            case FilterMode::Low: mag = 1.f / std::max(denom, 0.05f); break;
            case FilterMode::High: mag = w2 / std::max(denom, 0.05f); break;
            case FilterMode::Band: mag = (w / q) / std::max(denom, 0.05f); break;
            case FilterMode::Notch: mag = std::abs(1.f - w2) / std::max(denom, 0.05f); break;
            case FilterMode::Peak: mag = 1.f + 0.85f * (w / q) / std::max(denom, 0.05f); break;
            case FilterMode::Comb: {
                const float c = std::cos(2.f * elexerum::pi * hz / std::max(fc, 20.f));
                mag = 0.7f / std::max(0.18f, 1.f - 0.82f * resoEff * c);
                break;
            }
        }
        if (stages == 2 && f.mode != FilterMode::Comb) mag = std::pow(mag, 1.55f);
        const float dbVal = std::clamp(20.f * std::log10(std::max(mag, 1e-3f)), -30.f, 18.f);
        const CGFloat px = NSMinX(r) + pad + xn * iw;
        const CGFloat py = std::clamp<CGFloat>(baseY - (dbVal / 36.f) * ih, NSMinY(r) + 5, NSMaxY(r) - 5);
        if (i == 0) {
            [curve moveToPoint:{px, py}];
            [fillP moveToPoint:{px, NSMaxY(r) - 4}];
            [fillP lineToPoint:{px, py}];
        } else {
            [curve lineToPoint:{px, py}];
            [fillP lineToPoint:{px, py}];
        }
    }
    [fillP lineToPoint:{NSMinX(r) + pad + iw, NSMaxY(r) - 4}];
    [fillP closePath];

    NSColor* col = f.enabled ? accent(1) : rgb(0x5B6B62);
    [[col colorWithAlphaComponent:0.15] setFill];
    [fillP fill];
    [col setStroke];
    [curve setLineWidth:1.75];
    [curve stroke];
}

// =========================================================================
// HEADER + TABS + BOTTOM DOCK
// =========================================================================

- (void)drawHeader
{
    [rgb(0x131916) setFill];
    NSRectFill(box(0, 0, W, 64));
    stroke({0, 64}, {W, 64}, rgb(0x2A362F), 1.0);

    // Brand mark + glowing sine icon
    NSRect iconR = box(14, 18, 26, 26);
    fillRound(iconR, rgb(0x1C261F), accent(0, 0.7), 6.5, 1.1);
    auto* wave = [NSBezierPath bezierPath];
    for (int k = 0; k <= 16; ++k) {
        const float x = static_cast<float>(k) / 16.f;
        const CGFloat px = NSMinX(iconR) + 4 + x * 18;
        const CGFloat py = NSMidY(iconR) - std::sin(2.f * elexerum::pi * x) * 6.5;
        if (k == 0) [wave moveToPoint:{px, py}]; else [wave lineToPoint:{px, py}];
    }
    [accent(0) setStroke]; [wave setLineWidth:1.8]; [wave stroke];

    label(@"ELEXERUM", box(47, 15, 140, 24), 19, rgb(0xEFF6ED), NSFontWeightBold, NSTextAlignmentLeft, false);
    label(@"WAVETABLE SYNTH", box(48, 39, 130, 12), 8.5, rgb(0x7E9084), NSFontWeightSemibold, NSTextAlignmentLeft, true);

    // 4 Main Tabs
    constexpr std::array<const char*, 4> tabNames{"OSC", "FX", "MATRIX", "PRESETS"};
    constexpr CGFloat tabX[4]{190, 246, 294, 360};
    constexpr CGFloat tabW[4]{52, 44, 62, 68};
    for (int t = 0; t < 4; ++t) {
        NSRect tr = box(tabX[t], 16, tabW[t], 32);
        const bool active = (_tab == t);
        const bool hover = NSPointInRect(_mouse, tr);
        drawPill([NSString stringWithUTF8String:tabNames[t]], tr, active, hover, accent(0), 10.5);
        [self addButton:tr action:[self, t] { [self selectTab:t]; }];
    }

    // Preset selector bar
    NSRect prevR = box(440, 16, 26, 32);
    NSRect dispR = box(470, 12, 232, 40);
    NSRect nextR = box(706, 16, 26, 32);
    NSRect openR = box(738, 16, 48, 32);
    NSRect saveR = box(790, 16, 48, 32);

    drawSolidButton(@"‹", prevR, false, NSPointInRect(_mouse, prevR), 15);
    [self addButton:prevR action:[self] { [self stepPreset:-1]; }];

    const bool dispHover = NSPointInRect(_mouse, dispR);
    panel(dispR, dispHover ? 0x161E1A : 0x0E1310, dispHover ? 0x4E6356 : 0x2F3C34, 7);
    NSString* badge = _patch->format == 1 ? @"SERUM 1 · FXP" :
                      _patch->format == 2 ? @"SERUM 2 · PRESET" :
                      _patch->format == 3 ? [NSString stringWithFormat:@"ELEXERUM · %@", str(_patch->category).uppercaseString]
                                          : @"INIT PATCH";
    label(badge, box(NSMinX(dispR) + 10, NSMinY(dispR) + 4, NSWidth(dispR) - 20, 12), 8.5,
          accent(_patch->format == 2 ? 1 : 0), NSFontWeightBold, NSTextAlignmentLeft, true);
    NSString* pname = _patch->modified ? [str(_patch->name) stringByAppendingString:@" *"] : str(_patch->name);
    label(pname, box(NSMinX(dispR) + 10, NSMinY(dispR) + 16, NSWidth(dispR) - 20, 20), 14.0,
          rgb(0xF2F7F0), NSFontWeightSemibold, NSTextAlignmentLeft, false);
    [self addButton:dispR action:[self] { [self selectTab:_tab == 3 ? 0 : 3]; }];

    drawSolidButton(@"›", nextR, false, NSPointInRect(_mouse, nextR), 15);
    [self addButton:nextR action:[self] { [self stepPreset:1]; }];

    drawSolidButton(@"Open", openR, true, NSPointInRect(_mouse, openR), 10.5);
    [self addButton:openR action:[self] { [self openPreset]; }];

    drawSolidButton(@"Save", saveR, false, NSPointInRect(_mouse, saveR), 10.5);
    [self addButton:saveR action:[self] { [self savePreset]; }];

    // Live Oscilloscope
    NSRect scopeR = box(848, 13, 108, 38);
    panel(scopeR, 0x0B0F0D, 0x2B3830, 6);
    stroke({NSMinX(scopeR) + 4, NSMidY(scopeR)}, {NSMaxX(scopeR) - 4, NSMidY(scopeR)}, rgb(0x212C26));
    auto* scopePath = [NSBezierPath bezierPath];
    for (size_t k = 0; k < _scope.size(); k += 2) {
        const CGFloat px = NSMinX(scopeR) + 4 + (static_cast<CGFloat>(k) / (_scope.size() - 1)) * (NSWidth(scopeR) - 8);
        const CGFloat py = NSMidY(scopeR) - std::clamp(_scope[k], -1.f, 1.f) * (NSHeight(scopeR) * 0.42);
        if (k == 0) [scopePath moveToPoint:{px, py}]; else [scopePath lineToPoint:{px, py}];
    }
    [accent(0, 0.25) setStroke]; [scopePath setLineWidth:3.5]; [scopePath stroke];
    [accent(0) setStroke]; [scopePath setLineWidth:1.25]; [scopePath stroke];

    // Master Output Knob + vertical stereo meter
    const float outVal = static_cast<float>(_plugin->getParamNormalized(Output));
    NSRect outR = box(964, 6, 48, 52);
    [self knob:outR val:outVal def:0.5f col:accent(0) title:@"OUT"
       readout:[NSString stringWithFormat:@"%+.1f", 36.f * (outVal - 0.5f)]
       bipolar:true dimmed:false vstParam:Output onChange:[self](float v) {
           self->_plugin->editParam(Output, v);
       }];

    // Vertical 12-segment peak meter
    const float db = _meter > 1e-8f ? 20.f * std::log10(_meter) : -80.f;
    const float lit = (db + 54.f) / 54.f * 12.f;
    for (int seg = 0; seg < 12; ++seg) {
        const CGFloat sy = 52 - seg * 3.5;
        const bool on = lit > seg;
        const unsigned c = on ? (seg >= 10 ? 0xFF6B6B : seg >= 8 ? 0xFFB86C : 0xC8F46B) : 0x232D27;
        panel(box(1020, sy, 10, 2.5), c, 0, 1);
        panel(box(1033, sy, 10, 2.5), c, 0, 1);
    }
}

// =========================================================================
// TAB 0: OSC WORKSPACE
// =========================================================================

- (void)drawOscTab
{
    // Top 3 Oscillator Cards (y: 72..282)
    for (int i = 0; i < 3; ++i) {
        const CGFloat x = 16 + i * 346;
        const CGFloat y = 72;
        NSRect card = box(x, y, 336, 210);
        const auto& o = _patch->osc[i];
        panel(card, 0x181F1C, o.enabled ? 0x35443B : 0x252E29, 10);

        // Power toggle pill
        NSRect pwrR = box(x + 10, y + 8, 60, 22);
        NSString* oscLbl = [NSString stringWithFormat:@"%@OSC %c", o.enabled ? @"● " : @"○ ", 'A' + i];
        drawPill(oscLbl, pwrR, o.enabled, NSPointInRect(_mouse, pwrR), accent(i), 9.5);
        [self addButton:pwrR action:[self, i] {
            [self mutatePatch:^(Patch& p) {
                p.osc[i].enabled = !p.osc[i].enabled;
                if (p.osc[i].enabled && !p.osc[i].table && !p.osc[i].sample && p.osc[i].regions.empty()) {
                    const int idx = p.osc[i].builtinTableIndex >= 0 ? p.osc[i].builtinTableIndex : i;
                    p.osc[i].builtinTableIndex = idx;
                    p.osc[i].table = builtinTable(idx);
                    p.osc[i].label = builtinTableInfo(idx).name;
                }
            }];
        }];

        // Wavetable selector (< Name >)
        NSRect wtPrev = box(x + 74, y + 8, 20, 22);
        NSRect wtDisp = box(x + 95, y + 8, 128, 22);
        NSRect wtNext = box(x + 224, y + 8, 20, 22);
        auto cycleWT = [self, i](int step) {
            [self mutatePatch:^(Patch& p) {
                auto& osc = p.osc[i];
                int cur = osc.builtinTableIndex >= 0 ? osc.builtinTableIndex : 0;
                cur = (cur + step + builtinTableCount) % builtinTableCount;
                osc.kind = OscKind::Table;
                osc.builtinTableIndex = cur;
                osc.table = builtinTable(cur);
                osc.sample.reset();
                osc.regions.clear();
                osc.label = builtinTableInfo(cur).name;
                osc.enabled = true;
            }];
        };
        drawPill(@"‹", wtPrev, false, NSPointInRect(_mouse, wtPrev), accent(i), 12);
        [self addButton:wtPrev action:[cycleWT] { cycleWT(-1); }];
        panel(wtDisp, 0x111714, 0x2D3A33, 5);
        label(str(o.label.empty() ? "Wavetable" : o.label), box(NSMinX(wtDisp) + 5, NSMinY(wtDisp) + 4, NSWidth(wtDisp) - 10, 14),
              10, o.enabled ? rgb(0xDDE6DC) : rgb(0x6C7A71), NSFontWeightMedium, NSTextAlignmentCenter, false);
        [self addButton:wtDisp action:[cycleWT] { cycleWT(1); }];
        drawPill(@"›", wtNext, false, NSPointInRect(_mouse, wtNext), accent(i), 12);
        [self addButton:wtNext action:[cycleWT] { cycleWT(1); }];

        // Routing pills (F1, F2, Direct)
        NSRect rF1 = box(x + 250, y + 8, 24, 22);
        NSRect rF2 = box(x + 276, y + 8, 24, 22);
        NSRect rDir = box(x + 302, y + 8, 24, 22);
        drawPill(@"F1", rF1, o.filter1 > 0.5f && o.direct < 0.5f, NSPointInRect(_mouse, rF1), accent(1), 9);
        drawPill(@"F2", rF2, o.filter2 > 0.5f && o.direct < 0.5f, NSPointInRect(_mouse, rF2), accent(2), 9);
        drawPill(@"D", rDir, o.direct > 0.5f, NSPointInRect(_mouse, rDir), accent(4), 9);
        [self addButton:rF1 action:[self, i] {
            [self mutatePatch:^(Patch& p) { p.osc[i].direct = 0.f; p.osc[i].filter1 = p.osc[i].filter1 > 0.5f ? 0.f : 1.f; }];
        }];
        [self addButton:rF2 action:[self, i] {
            [self mutatePatch:^(Patch& p) { p.osc[i].direct = 0.f; p.osc[i].filter2 = p.osc[i].filter2 > 0.5f ? 0.f : 1.f; }];
        }];
        [self addButton:rDir action:[self, i] {
            [self mutatePatch:^(Patch& p) { p.osc[i].direct = p.osc[i].direct > 0.5f ? 0.f : 1.f; }];
        }];

        // 3D Wavetable Display
        [self drawWavetable3D:o rect:box(x + 10, y + 36, 198, 92) index:i];

        // Right Tuning / Unison / Warp controls (x+214..326, y+36..128)
        const int oct = static_cast<int>(std::floor(o.pitch / 12.f + 0.001f));
        const int semi = static_cast<int>(std::lround(o.pitch - oct * 12.f));

        // OCT & SEMI draggable numeric boxes
        NSRect octR = box(x + 214, y + 36, 53, 27);
        NSRect semiR = box(x + 272, y + 36, 54, 27);
        panel(octR, NSPointInRect(_mouse, octR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"OCT", box(NSMinX(octR), NSMinY(octR) + 2, NSWidth(octR), 10), 8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%+d", oct], box(NSMinX(octR), NSMinY(octR) + 12, NSWidth(octR), 13), 10.5, accent(i), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({octR, (oct + 4.f) / 8.f, 0.5f, false, ParamCount, [self, i](float v) {
            const int newOct = std::clamp(static_cast<int>(std::lround(v * 8.f)) - 4, -4, 4);
            [self mutatePatch:^(Patch& p) {
                const float rem = p.osc[i].pitch - std::floor(p.osc[i].pitch / 12.f + 0.001f) * 12.f;
                p.osc[i].pitch = newOct * 12.f + rem;
            }];
        }});

        panel(semiR, NSPointInRect(_mouse, semiR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"SEMI", box(NSMinX(semiR), NSMinY(semiR) + 2, NSWidth(semiR), 10), 8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%+d", semi], box(NSMinX(semiR), NSMinY(semiR) + 12, NSWidth(semiR), 13), 10.5, accent(i), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({semiR, (semi + 12.f) / 24.f, 0.5f, false, ParamCount, [self, i](float v) {
            const int newSemi = std::clamp(static_cast<int>(std::lround(v * 24.f)) - 12, -12, 12);
            [self mutatePatch:^(Patch& p) {
                const int curOct = static_cast<int>(std::floor(p.osc[i].pitch / 12.f + 0.001f));
                p.osc[i].pitch = curOct * 12.f + newSemi;
            }];
        }});

        // UNISON & STACK
        NSRect uniR = box(x + 214, y + 68, 53, 27);
        NSRect stkR = box(x + 272, y + 68, 54, 27);
        panel(uniR, NSPointInRect(_mouse, uniR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"UNIS", box(NSMinX(uniR), NSMinY(uniR) + 2, NSWidth(uniR), 10), 8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%d", o.unison], box(NSMinX(uniR), NSMinY(uniR) + 12, NSWidth(uniR), 13), 10.5, rgb(0xE8EFE6), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({uniR, (o.unison - 1.f) / 15.f, 0.f, false, ParamCount, [self, i](float v) {
            const int u = std::clamp(1 + static_cast<int>(std::lround(v * 15.f)), 1, 16);
            [self mutatePatch:^(Patch& p) { p.osc[i].unison = u; }];
        }});

        NSString* stkTxt = o.stack == 12 ? @"+OCT" : o.stack == 7 ? @"+5TH" : @"STK -";
        drawPill(stkTxt, stkR, o.stack != 0, NSPointInRect(_mouse, stkR), accent(i), 9.5);
        [self addButton:stkR action:[self, i] {
            [self mutatePatch:^(Patch& p) {
                p.osc[i].stack = p.osc[i].stack == 0 ? 12 : p.osc[i].stack == 12 ? 7 : 0;
            }];
        }];

        // WARP MODE selector pill
        NSRect warpSelR = box(x + 214, y + 100, 112, 26);
        NSString* wLbl = [NSString stringWithFormat:@"WARP: %@", [NSString stringWithUTF8String:warpName(o.warps[0].mode)]];
        drawPill(wLbl, warpSelR, o.warps[0].mode != Warp::Off, NSPointInRect(_mouse, warpSelR), accent(i), 9.5);
        [self addButton:warpSelR action:[self, i] {
            constexpr std::array<Warp, 14> cycle{
                Warp::Off, Warp::Sync, Warp::BendUp, Warp::BendDown, Warp::BendBoth,
                Warp::Pulse, Warp::Asym, Warp::Mirror, Warp::Quantize,
                Warp::FM, Warp::AM, Warp::Ring, Warp::Tube, Warp::Fold
            };
            [self mutatePatch:^(Patch& p) {
                auto& slot = p.osc[i].warps[0];
                int idx = 0;
                for (int k = 0; k < static_cast<int>(cycle.size()); ++k)
                    if (cycle[k] == slot.mode) { idx = k; break; }
                slot.mode = cycle[(idx + 1) % cycle.size()];
                slot.source = (i + 1) % 3;
                if (slot.mode != Warp::Off && std::abs(slot.amount) < 0.01f) slot.amount = 0.35f;
            }];
        }];

        // 5 Bottom Rotary Knobs: WT POS, WARP, DETUNE, PAN, LEVEL
        const bool dim = !o.enabled;
        const float posTrim = static_cast<float>(_plugin->getParamNormalized(PositionA + i) - 0.5) * 2.f;
        const float effPos = unit(o.position + posTrim);
        const float lvlTrim = static_cast<float>(_plugin->getParamNormalized(OscA + i));
        const float effLvl = unit(o.level * std::sqrt(2.f * lvlTrim));

        const CGFloat ky = y + 138;
        const CGFloat kw = 62;
        [self knob:box(x + 12 + kw * 0, ky, kw, 62) val:effPos def:0.f col:accent(i) title:@"WT POS"
           readout:o.table ? fmtPct(effPos) : @"—" bipolar:false dimmed:dim || !o.table vstParam:ParamCount
          onChange:[self, i](float v) {
              self->_plugin->setParamNormalized(PositionA + i, 0.5f);
              [self mutatePatch:^(Patch& p) { p.osc[i].position = unit(v); }];
          }];

        const float warpNorm = 0.5f + 0.5f * std::clamp(o.warps[0].amount, -1.f, 1.f);
        [self knob:box(x + 12 + kw * 1, ky, kw, 62) val:warpNorm def:0.5f col:accent(i) title:@"WARP"
           readout:o.warps[0].mode != Warp::Off ? [NSString stringWithFormat:@"%+.0f%%", o.warps[0].amount * 100.f] : @"—"
           bipolar:true dimmed:dim || o.warps[0].mode == Warp::Off vstParam:ParamCount
          onChange:[self, i](float v) {
              [self mutatePatch:^(Patch& p) { p.osc[i].warps[0].amount = std::clamp(v * 2.f - 1.f, -1.f, 1.f); }];
          }];

        [self knob:box(x + 12 + kw * 2, ky, kw, 62) val:o.detune def:0.2f col:accent(i) title:@"DETUNE"
           readout:o.unison > 1 ? fmtPct(o.detune) : @"—" bipolar:false dimmed:dim || o.unison <= 1 vstParam:ParamCount
          onChange:[self, i](float v) {
              [self mutatePatch:^(Patch& p) { p.osc[i].detune = unit(v); }];
          }];

        [self knob:box(x + 12 + kw * 3, ky, kw, 62) val:0.5f + 0.5f * o.pan def:0.5f col:accent(i) title:@"PAN"
           readout:std::abs(o.pan) < 0.02f ? @"C" : [NSString stringWithFormat:@"%c%d", o.pan < 0 ? 'L' : 'R', static_cast<int>(std::abs(o.pan) * 100.f)]
           bipolar:true dimmed:dim vstParam:ParamCount
          onChange:[self, i](float v) {
              [self mutatePatch:^(Patch& p) { p.osc[i].pan = std::clamp(v * 2.f - 1.f, -1.f, 1.f); }];
          }];

        [self knob:box(x + 12 + kw * 4, ky, kw, 62) val:effLvl def:0.75f col:accent(i) title:@"LEVEL"
           readout:fmtPct(effLvl) bipolar:false dimmed:dim vstParam:ParamCount
          onChange:[self, i](float v) {
              self->_plugin->setParamNormalized(OscA + i, 0.5f);
              [self mutatePatch:^(Patch& p) { p.osc[i].level = unit(v); }];
          }];
    }

    // ==================== MIDDLE ROW (y: 292..406) ====================
    const CGFloat my = 292;

    // SUB mini-card (x: 16, w: 164, h: 114)
    {
        const auto& sub = _patch->osc[4];
        panel(box(16, my, 164, 114), 0x181F1C, sub.enabled ? 0x35443B : 0x252E29, 10);
        NSRect pwrR = box(24, my + 8, 56, 20);
        drawPill(sub.enabled ? @"● SUB" : @"○ SUB", pwrR, sub.enabled, NSPointInRect(_mouse, pwrR), accent(3), 9.5);
        [self addButton:pwrR action:[self] {
            [self mutatePatch:^(Patch& p) { p.osc[4].enabled = !p.osc[4].enabled; }];
        }];

        NSRect dirR = box(86, my + 8, 38, 20);
        drawPill(@"DIR", dirR, sub.direct > 0.5f, NSPointInRect(_mouse, dirR), accent(4), 9);
        [self addButton:dirR action:[self] {
            [self mutatePatch:^(Patch& p) {
                p.osc[4].direct = p.osc[4].direct > 0.5f ? 0.f : 1.f;
                p.osc[4].filter1 = p.osc[4].direct > 0.5f ? 0.f : 1.f;
            }];
        }];

        const int subOct = static_cast<int>(std::lround(sub.pitch / 12.f));
        NSRect octR = box(128, my + 8, 44, 20);
        drawPill([NSString stringWithFormat:@"%+dO", subOct], octR, false, NSPointInRect(_mouse, octR), accent(3), 9);
        [self addButton:octR action:[self] {
            [self mutatePatch:^(Patch& p) {
                int o = static_cast<int>(std::lround(p.osc[4].pitch / 12.f)) + 1;
                if (o > 2) o = -2;
                p.osc[4].pitch = o * 12.f;
            }];
        }];

        NSRect shpR = box(24, my + 34, 82, 24);
        drawPill(str(sub.label.empty() ? "Sine" : sub.label), shpR, sub.enabled, NSPointInRect(_mouse, shpR), accent(3), 10);
        [self addButton:shpR action:[self] {
            constexpr std::array<const char*, 6> sn{"Sine", "Rounded", "Triangle", "Square", "Saw", "Pulse"};
            [self mutatePatch:^(Patch& p) {
                int idx = 0;
                for (int k = 0; k < 6; ++k) if (p.osc[4].label == sn[k]) { idx = k; break; }
                idx = (idx + 1) % 6;
                p.osc[4].table = basicTable(idx);
                p.osc[4].label = sn[idx];
                p.osc[4].enabled = true;
            }];
        }];

        const float subEff = unit(sub.level * std::sqrt(2.f * static_cast<float>(_plugin->getParamNormalized(Sub))));
        [self knob:box(114, my + 36, 56, 62) val:subEff def:0.75f col:accent(3) title:@"LEVEL"
           readout:fmtPct(subEff) bipolar:false dimmed:!sub.enabled vstParam:ParamCount
          onChange:[self](float v) {
              self->_plugin->setParamNormalized(Sub, 0.5f);
              [self mutatePatch:^(Patch& p) { p.osc[4].level = unit(v); }];
          }];

        label(@"Direct = dry out", box(24, my + 70, 86, 20), 8.5, rgb(0x6D7D73), NSFontWeightRegular, NSTextAlignmentLeft, false);
    }

    // NOISE mini-card (x: 188, w: 164, h: 114)
    {
        const auto& nz = _patch->osc[3];
        panel(box(188, my, 164, 114), 0x181F1C, nz.enabled ? 0x35443B : 0x252E29, 10);
        NSRect pwrR = box(196, my + 8, 66, 20);
        drawPill(nz.enabled ? @"● NOISE" : @"○ NOISE", pwrR, nz.enabled, NSPointInRect(_mouse, pwrR), accent(4), 9.5);
        [self addButton:pwrR action:[self] {
            [self mutatePatch:^(Patch& p) { p.osc[3].enabled = !p.osc[3].enabled; }];
        }];

        NSRect trkR = box(268, my + 8, 36, 20);
        drawPill(@"KEY", trkR, nz.tracking, NSPointInRect(_mouse, trkR), accent(4), 9);
        [self addButton:trkR action:[self] {
            [self mutatePatch:^(Patch& p) { p.osc[3].tracking = !p.osc[3].tracking; }];
        }];

        NSRect typR = box(308, my + 8, 36, 20);
        drawPill(nz.pink ? @"PNK" : @"WHT", typR, nz.pink, NSPointInRect(_mouse, typR), accent(4), 9);
        [self addButton:typR action:[self] {
            [self mutatePatch:^(Patch& p) {
                p.osc[3].pink = !p.osc[3].pink;
                if (!p.osc[3].sample) p.osc[3].label = p.osc[3].pink ? "Pink" : "White";
            }];
        }];

        label(str(nz.label.empty() ? "White" : nz.label), box(196, my + 34, 146, 14), 9.5,
              nz.enabled ? rgb(0xD4DDD3) : rgb(0x69786F), NSFontWeightMedium, NSTextAlignmentLeft, false);

        const float nzEff = unit(nz.level * std::sqrt(2.f * static_cast<float>(_plugin->getParamNormalized(Noise))));
        [self knob:box(200, my + 48, 62, 60) val:unit((nz.pitch + 48.f) / 96.f) def:0.5f col:accent(4) title:@"PITCH"
           readout:[NSString stringWithFormat:@"%+.0f", nz.pitch] bipolar:true dimmed:!nz.enabled vstParam:ParamCount
          onChange:[self](float v) {
              [self mutatePatch:^(Patch& p) { p.osc[3].pitch = std::clamp(v * 96.f - 48.f, -48.f, 48.f); }];
          }];
        [self knob:box(274, my + 48, 62, 60) val:nzEff def:0.25f col:accent(4) title:@"LEVEL"
           readout:fmtPct(nzEff) bipolar:false dimmed:!nz.enabled vstParam:ParamCount
          onChange:[self](float v) {
              self->_plugin->setParamNormalized(Noise, 0.5f);
              [self mutatePatch:^(Patch& p) { p.osc[3].level = unit(v); }];
          }];
    }

    // DUAL FILTER Module (x: 362, w: 336, h: 114)
    {
        const int fi = std::clamp(_selFilter, 0, 1);
        const auto& flt = _patch->filters[fi];
        panel(box(362, my, 336, 114), 0x181F1C, flt.enabled ? 0x35443B : 0x252E29, 10);

        NSRect pwrR = box(370, my + 8, 68, 22);
        drawPill(flt.enabled ? @"● FILTER" : @"○ FILTER", pwrR, flt.enabled, NSPointInRect(_mouse, pwrR), accent(1), 9.5);
        [self addButton:pwrR action:[self, fi] {
            [self mutatePatch:^(Patch& p) { p.filters[fi].enabled = !p.filters[fi].enabled; }];
        }];

        NSRect f1R = box(442, my + 8, 28, 22);
        NSRect f2R = box(472, my + 8, 28, 22);
        drawPill(@"1", f1R, fi == 0, NSPointInRect(_mouse, f1R), accent(1), 10);
        drawPill(@"2", f2R, fi == 1, NSPointInRect(_mouse, f2R), accent(2), 10);
        [self addButton:f1R action:[self] { self->_selFilter = 0; [self setNeedsDisplay:YES]; }];
        [self addButton:f2R action:[self] { self->_selFilter = 1; [self setNeedsDisplay:YES]; }];

        NSRect modeR = box(506, my + 8, 84, 22);
        drawPill([NSString stringWithUTF8String:filterModeLabel(flt)], modeR, flt.enabled,
                 NSPointInRect(_mouse, modeR), accent(1), 9.5);
        [self addButton:modeR action:[self, fi] {
            [self mutatePatch:^(Patch& p) { cycleFilterMode(p.filters[fi], 1); p.filters[fi].enabled = true; }];
        }];

        NSRect keyR = box(596, my + 8, 44, 22);
        drawPill(@"KEY", keyR, flt.keytrack > 0.05f, NSPointInRect(_mouse, keyR), accent(1), 9);
        [self addButton:keyR action:[self, fi] {
            [self mutatePatch:^(Patch& p) { p.filters[fi].keytrack = p.filters[fi].keytrack > 0.05f ? 0.f : 0.5f; }];
        }];

        const float cutTrim = fi == 0 ? static_cast<float>(_plugin->getParamNormalized(Cutoff) - 0.5) * 1.5f : 0.f;
        const float resoTrim = fi == 0 ? static_cast<float>(_plugin->getParamNormalized(Resonance) - 0.5) * 2.f : 0.f;
        const float effCut = unit((flt.enabled ? flt.cut : 1.f) + cutTrim);
        const float effReso = unit(flt.resonance + resoTrim);

        // Live frequency response curve
        [self drawFilterResponse:flt cutEff:effCut resoEff:effReso rect:box(370, my + 36, 118, 68)];

        // 4 Filter Knobs: CUTOFF, RESO, DRIVE, MIX
        const bool dim = !flt.enabled;
        const CGFloat fkX = 492;
        const CGFloat fkW = 50;
        [self knob:box(fkX + fkW * 0, my + 40, fkW, 62) val:effCut def:0.65f col:accent(1) title:@"CUTOFF"
           readout:fmtHz(cutoffHz(effCut)) bipolar:false dimmed:dim vstParam:ParamCount
          onChange:[self, fi](float v) {
              if (fi == 0) self->_plugin->setParamNormalized(Cutoff, 0.5f);
              [self mutatePatch:^(Patch& p) { p.filters[fi].cut = unit(v); p.filters[fi].enabled = true; }];
          }];
        [self knob:box(fkX + fkW * 1, my + 40, fkW, 62) val:effReso def:0.1f col:accent(1) title:@"RESO"
           readout:fmtPct(effReso) bipolar:false dimmed:dim vstParam:ParamCount
          onChange:[self, fi](float v) {
              if (fi == 0) self->_plugin->setParamNormalized(Resonance, 0.5f);
              [self mutatePatch:^(Patch& p) { p.filters[fi].resonance = unit(v); }];
          }];
        [self knob:box(fkX + fkW * 2, my + 40, fkW, 62) val:flt.drive def:0.f col:accent(4) title:@"DRIVE"
           readout:fmtPct(flt.drive) bipolar:false dimmed:dim vstParam:ParamCount
          onChange:[self, fi](float v) {
              [self mutatePatch:^(Patch& p) { p.filters[fi].drive = unit(v); }];
          }];
        [self knob:box(fkX + fkW * 3, my + 40, fkW, 62) val:flt.wet def:1.f col:accent(1) title:@"MIX"
           readout:fmtPct(flt.wet) bipolar:false dimmed:dim vstParam:ParamCount
          onChange:[self, fi](float v) {
              [self mutatePatch:^(Patch& p) { p.filters[fi].wet = unit(v); }];
          }];
    }

    // VOICING + FX QUICK STRIP (x: 708, w: 336, h: 114)
    {
        panel(box(708, my, 336, 114), 0x181F1C, 0x2F3B34, 10);
        label(@"VOICING & FX CHAIN", box(718, my + 7, 150, 14), 9.5, rgb(0x8EA094), NSFontWeightBold, NSTextAlignmentLeft, true);

        NSRect fxJump = box(978, my + 6, 58, 20);
        drawPill(@"FX RACK›", fxJump, false, NSPointInRect(_mouse, fxJump), accent(0), 8.5);
        [self addButton:fxJump action:[self] { [self selectTab:1]; }];

        // Row 1: POLY, MONO, LEGATO, GLIDE, BEND
        NSRect polyR = box(718, my + 28, 56, 30);
        panel(polyR, NSPointInRect(_mouse, polyR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"POLY", box(NSMinX(polyR), NSMinY(polyR) + 2, NSWidth(polyR), 10), 8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%d", _patch->polyphony], box(NSMinX(polyR), NSMinY(polyR) + 13, NSWidth(polyR), 14), 11, accent(0), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({polyR, (_patch->polyphony - 1.f) / 31.f, 15.f / 31.f, false, ParamCount, [self](float v) {
            const int n = std::clamp(1 + static_cast<int>(std::lround(v * 31.f)), 1, 32);
            [self mutatePatch:^(Patch& p) { p.polyphony = n; }];
        }});

        NSRect monoR = box(780, my + 28, 46, 30);
        drawPill(@"MONO", monoR, _patch->polyphony == 1, NSPointInRect(_mouse, monoR), accent(0), 9.5);
        [self addButton:monoR action:[self] {
            [self mutatePatch:^(Patch& p) { p.polyphony = p.polyphony == 1 ? 16 : 1; }];
        }];

        NSRect legR = box(832, my + 28, 48, 30);
        drawPill(@"LEG", legR, _patch->legato, NSPointInRect(_mouse, legR), accent(0), 9.5);
        [self addButton:legR action:[self] {
            [self mutatePatch:^(Patch& p) { p.legato = !p.legato; if (p.legato) p.polyphony = 1; }];
        }];

        NSRect glR = box(886, my + 28, 76, 30);
        panel(glR, NSPointInRect(_mouse, glR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"PORTA", box(NSMinX(glR), NSMinY(glR) + 2, NSWidth(glR), 10), 8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label(_patch->glide > 0.001f ? fmtTime(_patch->glide) : @"Off", box(NSMinX(glR), NSMinY(glR) + 13, NSWidth(glR), 14), 10,
              _patch->glide > 0.001f ? accent(1) : rgb(0x88978E), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({glR, timeToNorm(_patch->glide, 2.f), 0.f, false, ParamCount, [self](float v) {
            [self mutatePatch:^(Patch& p) { p.glide = v < 0.02f ? 0.f : normToTime(v, 2.f); }];
        }});

        NSRect bendR = box(968, my + 28, 68, 30);
        panel(bendR, NSPointInRect(_mouse, bendR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"BEND ±", box(NSMinX(bendR), NSMinY(bendR) + 2, NSWidth(bendR), 10), 8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%.0f st", _patch->bendUp], box(NSMinX(bendR), NSMinY(bendR) + 13, NSWidth(bendR), 14), 10, rgb(0xE0EAE0), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({bendR, _patch->bendUp / 24.f, 2.f / 24.f, false, ParamCount, [self](float v) {
            const float st = std::round(std::clamp(v * 24.f, 0.f, 24.f));
            [self mutatePatch:^(Patch& p) { p.bendUp = p.bendDown = st; }];
        }});

        // Row 2: Active FX Chain quick-bypass pills
        stroke({718, my + 67}, {1034, my + 67}, rgb(0x28332C));
        if (_patch->effects.empty()) {
            label(@"No effects active — click FX RACK› to add", box(718, my + 78, 310, 18), 9.5, rgb(0x6D7D73), NSFontWeightMedium, NSTextAlignmentLeft, true);
        } else {
            const size_t maxPills = std::min<size_t>(_patch->effects.size(), 7);
            for (size_t k = 0; k < maxPills; ++k) {
                const auto& fx = _patch->effects[k];
                NSRect pr = box(718 + k * 45, my + 76, 42, 26);
                drawPill([NSString stringWithUTF8String:fxShort(fx)], pr, fx.enabled,
                         NSPointInRect(_mouse, pr), accent(fxTint(fx.kind)), 9);
                [self addButton:pr action:[self, k] {
                    [self mutatePatch:^(Patch& p) {
                        if (k < p.effects.size()) p.effects[k].enabled = !p.effects[k].enabled;
                    }];
                }];
            }
        }
    }

    // ==================== BOTTOM MODULATOR DOCK (y: 416..548) ====================
    const CGFloat dy = 416;

    // LEFT: ENVELOPES 1-4 (x: 16, w: 508, h: 132)
    {
        const int ei = std::clamp(_selEnv, 0, 3);
        const auto& env = _patch->env[ei];
        panel(box(16, dy, 508, 132), 0x181F1C, 0x2F3B34, 10);
        for (int k = 0; k < 4; ++k) {
            NSRect tr = box(24 + k * 66, dy + 8, 62, 20);
            NSString* t = k == 0 ? @"ENV 1*" : [NSString stringWithFormat:@"ENV %d", k + 1];
            drawPill(t, tr, ei == k, NSPointInRect(_mouse, tr), accent(0), 9.5);
            [self addButton:tr action:[self, k] { self->_selEnv = k; [self setNeedsDisplay:YES]; }];
        }

        // ADSR curve canvas
        NSRect er = box(24, dy + 35, 210, 86);
        panel(er, 0x0E1311, 0x2B3831, 6);
        const CGFloat pad = 8;
        const CGFloat x0 = NSMinX(er) + pad, xEnd = NSMaxX(er) - pad;
        const CGFloat yTop = NSMinY(er) + 10, yBot = NSMaxY(er) - 10;
        for (int g = 0; g < 3; ++g)
            stroke({x0, yTop + g * (yBot - yTop) / 2.0}, {xEnd, yTop + g * (yBot - yTop) / 2.0}, rgb(0x1E2822));

        const float atkScale = ei == 0 ? std::exp2(6.f * (static_cast<float>(_plugin->getParamNormalized(Attack)) - 0.5f)) : 1.f;
        const float decScale = ei == 0 ? std::exp2(6.f * (static_cast<float>(_plugin->getParamNormalized(Decay)) - 0.5f)) : 1.f;
        const float relScale = ei == 0 ? std::exp2(6.f * (static_cast<float>(_plugin->getParamNormalized(Release)) - 0.5f)) : 1.f;
        const float susOff = ei == 0 ? 2.f * (static_cast<float>(_plugin->getParamNormalized(Sustain)) - 0.5f) : 0.f;

        const float effAtk = std::clamp(env.attack * atkScale, 0.f, 20.f);
        const float effDec = std::clamp(env.decay * decScale, 0.f, 20.f);
        const float effSus = unit(env.sustain + susOff);
        const float effRel = std::clamp(env.release * relScale, 0.f, 20.f);

        const CGFloat totalW = xEnd - x0;
        const CGFloat wA = std::clamp<CGFloat>(10.0 + totalW * 0.24 * timeToNorm(effAtk), 8, totalW * 0.28);
        const CGFloat wH = std::clamp<CGFloat>(totalW * 0.14 * timeToNorm(env.hold), 0, totalW * 0.15);
        const CGFloat wD = std::clamp<CGFloat>(14.0 + totalW * 0.26 * timeToNorm(effDec), 12, totalW * 0.30);
        const CGFloat wR = std::clamp<CGFloat>(12.0 + totalW * 0.24 * timeToNorm(effRel), 12, totalW * 0.28);
        const CGFloat ySus = mix(yBot, yTop, effSus);

        auto* path = [NSBezierPath bezierPath];
        auto* fillP = [NSBezierPath bezierPath];
        [path moveToPoint:{x0, yBot}];
        [fillP moveToPoint:{x0, yBot}];
        [path curveToPoint:{x0 + wA, yTop} controlPoint1:{x0 + wA * 0.3, yBot} controlPoint2:{x0 + wA * 0.75, yTop}];
        [fillP curveToPoint:{x0 + wA, yTop} controlPoint1:{x0 + wA * 0.3, yBot} controlPoint2:{x0 + wA * 0.75, yTop}];
        if (wH > 0.5) {
            [path lineToPoint:{x0 + wA + wH, yTop}];
            [fillP lineToPoint:{x0 + wA + wH, yTop}];
        }
        [path curveToPoint:{x0 + wA + wH + wD, ySus}
             controlPoint1:{x0 + wA + wH + wD * 0.22, ySus}
             controlPoint2:{x0 + wA + wH + wD * 0.65, ySus}];
        [fillP curveToPoint:{x0 + wA + wH + wD, ySus}
              controlPoint1:{x0 + wA + wH + wD * 0.22, ySus}
              controlPoint2:{x0 + wA + wH + wD * 0.65, ySus}];
        const CGFloat susEnd = std::max(x0 + wA + wH + wD + 6.0, xEnd - wR);
        [path lineToPoint:{susEnd, ySus}];
        [fillP lineToPoint:{susEnd, ySus}];
        [path curveToPoint:{xEnd, yBot} controlPoint1:{susEnd + (xEnd - susEnd) * 0.25, yBot} controlPoint2:{susEnd + (xEnd - susEnd) * 0.7, yBot}];
        [fillP curveToPoint:{xEnd, yBot} controlPoint1:{susEnd + (xEnd - susEnd) * 0.25, yBot} controlPoint2:{susEnd + (xEnd - susEnd) * 0.7, yBot}];
        [fillP closePath];
        [accent(0, 0.12) setFill]; [fillP fill];
        [accent(0) setStroke]; [path setLineWidth:1.8]; [path stroke];

        // Live envelope level indicator bar on left edge
        const float liveE = _plugin->envTelemetry(ei);
        if (liveE > 0.005f) {
            const CGFloat py = mix(yBot, yTop, unit(liveE));
            NSBezierPath* dot = [NSBezierPath bezierPathWithOvalInRect:box(x0 - 3, py - 3, 6, 6)];
            [accent(0) setFill]; [dot fill];
        }

        // 5 ADSR Knobs
        const CGFloat kx = 242, kw = 54, ky = dy + 44;
        [self knob:box(kx + kw * 0, ky, kw, 64) val:timeToNorm(effAtk) def:timeToNorm(0.005f) col:accent(0) title:@"ATK"
           readout:fmtTime(effAtk) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) self->_plugin->setParamNormalized(Attack, 0.5f);
               [self mutatePatch:^(Patch& p) { p.env[ei].attack = normToTime(v); }];
           }];
        [self knob:box(kx + kw * 1, ky, kw, 64) val:timeToNorm(env.hold) def:0.f col:accent(0) title:@"HOLD"
           readout:fmtTime(env.hold) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               [self mutatePatch:^(Patch& p) { p.env[ei].hold = normToTime(v); }];
           }];
        [self knob:box(kx + kw * 2, ky, kw, 64) val:timeToNorm(effDec) def:timeToNorm(2.f) col:accent(0) title:@"DEC"
           readout:fmtTime(effDec) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) self->_plugin->setParamNormalized(Decay, 0.5f);
               [self mutatePatch:^(Patch& p) { p.env[ei].decay = normToTime(v); }];
           }];
        [self knob:box(kx + kw * 3, ky, kw, 64) val:effSus def:1.f col:accent(0) title:@"SUS"
           readout:fmtPct(effSus) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) self->_plugin->setParamNormalized(Sustain, 0.5f);
               [self mutatePatch:^(Patch& p) { p.env[ei].sustain = unit(v); }];
           }];
        [self knob:box(kx + kw * 4, ky, kw, 64) val:timeToNorm(effRel) def:timeToNorm(0.075f) col:accent(0) title:@"REL"
           readout:fmtTime(effRel) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) self->_plugin->setParamNormalized(Release, 0.5f);
               [self mutatePatch:^(Patch& p) { p.env[ei].release = normToTime(v); }];
           }];
    }

    // RIGHT: INTERACTIVE LFOs 1-4 (x: 536, w: 508, h: 132)
    {
        const int li = std::clamp(_selLfo, 0, 3);
        const auto& lfo = _patch->lfos[li];
        panel(box(536, dy, 508, 132), 0x181F1C, 0x2F3B34, 10);

        for (int k = 0; k < 4; ++k) {
            NSRect tr = box(544 + k * 54, dy + 8, 50, 20);
            drawPill([NSString stringWithFormat:@"LFO %d", k + 1], tr, li == k, NSPointInRect(_mouse, tr), accent(1), 9.5);
            [self addButton:tr action:[self, k] { self->_selLfo = k; [self setNeedsDisplay:YES]; }];
        }

        // Mode pill (TRIG / ENV / FREE) & SYNC toggle
        NSRect modeR = box(764, dy + 8, 46, 20);
        NSString* mStr = lfo.oneShot ? @"ENV" : lfo.free ? @"FREE" : @"TRIG";
        drawPill(mStr, modeR, true, NSPointInRect(_mouse, modeR), accent(1), 9);
        [self addButton:modeR action:[self, li] {
            [self mutatePatch:^(Patch& p) {
                auto& l = p.lfos[li];
                if (!l.oneShot && !l.free) { l.oneShot = true; l.free = false; }
                else if (l.oneShot) { l.oneShot = false; l.free = true; }
                else { l.oneShot = false; l.free = false; }
            }];
        }];

        NSRect syncR = box(814, dy + 8, 44, 20);
        drawPill(@"BPM", syncR, lfo.synced, NSPointInRect(_mouse, syncR), accent(0), 9);
        [self addButton:syncR action:[self, li] {
            [self mutatePatch:^(Patch& p) { p.lfos[li].synced = !p.lfos[li].synced; }];
        }];

        // Quick LFO preset shape buttons
        constexpr const char* shapes[6]{"△", "∿", "◺", "◿", "⊓", "▥"};
        for (int s = 0; s < 6; ++s) {
            NSRect sr = box(866 + s * 28, dy + 8, 25, 20);
            drawPill([NSString stringWithUTF8String:shapes[s]], sr, false, NSPointInRect(_mouse, sr), accent(1), 10);
            [self addButton:sr action:[self, li, s] {
                [self mutatePatch:^(Patch& p) {
                    auto& c = p.lfos[li].curve;
                    for (size_t k = 0; k < c.size(); ++k) {
                        const float x = static_cast<float>(k) / (c.size() - 1);
                        switch (s) {
                            case 0: c[k] = 1.f - std::abs(2.f * x - 1.f); break;
                            case 1: c[k] = 0.5f - 0.5f * std::cos(2.f * elexerum::pi * x); break;
                            case 2: c[k] = std::pow(1.f - x, 1.7f); break;
                            case 3: c[k] = std::pow(x, 1.5f); break;
                            case 4: c[k] = x < 0.5f ? 1.f : 0.f; break;
                            case 5: {
                                constexpr float st[8]{1.f, 0.2f, 0.8f, 0.1f, 0.95f, 0.4f, 0.7f, 0.25f};
                                c[k] = st[std::min<size_t>(7, static_cast<size_t>(x * 8.f))];
                                break;
                            }
                        }
                    }
                }];
            }];
        }

        // Interactive Drawable LFO Canvas
        _lfoCanvasRect = box(544, dy + 35, 314, 86);
        panel(_lfoCanvasRect, 0x0E1311, 0x2B3831, 6);
        const CGFloat pad = 6;
        const CGFloat iw = NSWidth(_lfoCanvasRect) - pad * 2;
        const CGFloat ih = NSHeight(_lfoCanvasRect) - pad * 2;
        for (int g = 1; g < 8; ++g) {
            const CGFloat gx = NSMinX(_lfoCanvasRect) + pad + g * iw / 8.0;
            stroke({gx, NSMinY(_lfoCanvasRect) + 4}, {gx, NSMaxY(_lfoCanvasRect) - 4}, rgb(0x1C2520));
        }
        stroke({NSMinX(_lfoCanvasRect) + 4, NSMidY(_lfoCanvasRect)},
               {NSMaxX(_lfoCanvasRect) - 4, NSMidY(_lfoCanvasRect)}, rgb(0x25322B));

        auto* lPath = [NSBezierPath bezierPath];
        auto* lFill = [NSBezierPath bezierPath];
        for (size_t k = 0; k < lfo.curve.size(); k += 2) {
            const float x = static_cast<float>(k) / (lfo.curve.size() - 1);
            const CGFloat px = NSMinX(_lfoCanvasRect) + pad + x * iw;
            const CGFloat py = NSMaxY(_lfoCanvasRect) - pad - unit(lfo.curve[k]) * ih;
            if (k == 0) {
                [lPath moveToPoint:{px, py}];
                [lFill moveToPoint:{px, NSMaxY(_lfoCanvasRect) - pad}];
                [lFill lineToPoint:{px, py}];
            } else {
                [lPath lineToPoint:{px, py}];
                [lFill lineToPoint:{px, py}];
            }
        }
        [lFill lineToPoint:{NSMinX(_lfoCanvasRect) + pad + iw, NSMaxY(_lfoCanvasRect) - pad}];
        [lFill closePath];
        [accent(1, 0.13) setFill]; [lFill fill];
        [accent(1) setStroke]; [lPath setLineWidth:1.8]; [lPath stroke];

        // Live LFO playhead cursor
        if (_voices > 0) {
            const float ph = wrap(_plugin->lfoTelemetry(li));
            const CGFloat cx = NSMinX(_lfoCanvasRect) + pad + ph * iw;
            stroke({cx, NSMinY(_lfoCanvasRect) + 4}, {cx, NSMaxY(_lfoCanvasRect) - 4}, accent(0, 0.75), 1.4);
        }
        label(@"Draw to sculpt", box(NSMaxX(_lfoCanvasRect) - 90, NSMinY(_lfoCanvasRect) + 3, 84, 11),
              8.0, rgb(0x55665C), NSFontWeightMedium, NSTextAlignmentRight, true);

        // 3 LFO Knobs: RATE, PHASE, RISE
        const CGFloat lkx = 868, lkw = 56, lky = dy + 44;
        if (lfo.synced) {
            const int ri = nearestSyncRate(lfo.rate);
            [self knob:box(lkx + lkw * 0, lky, lkw, 64) val:ri / 10.f def:0.4f col:accent(1) title:@"RATE"
               readout:[NSString stringWithUTF8String:syncRateLabels[ri]] bipolar:false dimmed:false vstParam:ParamCount
              onChange:[self, li](float v) {
                  const int idx = std::clamp(static_cast<int>(std::lround(v * 10.f)), 0, 10);
                  [self mutatePatch:^(Patch& p) { p.lfos[li].rate = syncRates[idx]; }];
              }];
        } else {
            const float rNorm = unit(std::pow(std::clamp(lfo.rate, 0.02f, 40.f) / 40.f, 0.35f));
            [self knob:box(lkx + lkw * 0, lky, lkw, 64) val:rNorm def:0.35f col:accent(1) title:@"RATE"
               readout:[NSString stringWithFormat:@"%.2fHz", lfo.rate] bipolar:false dimmed:false vstParam:ParamCount
              onChange:[self, li](float v) {
                  [self mutatePatch:^(Patch& p) { p.lfos[li].rate = std::max(0.02f, 40.f * std::pow(unit(v), 1.f / 0.35f)); }];
              }];
        }
        [self knob:box(lkx + lkw * 1, lky, lkw, 64) val:lfo.phase def:0.f col:accent(1) title:@"PHASE"
           readout:[NSString stringWithFormat:@"%.0f°", lfo.phase * 360.f] bipolar:false dimmed:false vstParam:ParamCount
          onChange:[self, li](float v) {
              [self mutatePatch:^(Patch& p) { p.lfos[li].phase = unit(v); }];
          }];
        [self knob:box(lkx + lkw * 2, lky, lkw, 64) val:timeToNorm(lfo.rise, 4.f) def:0.f col:accent(1) title:@"RISE"
           readout:fmtTime(lfo.rise) bipolar:false dimmed:false vstParam:ParamCount
          onChange:[self, li](float v) {
              [self mutatePatch:^(Patch& p) { p.lfos[li].rise = normToTime(v, 4.f); }];
          }];
    }
}

// =========================================================================
// TAB 1: FX RACK
// =========================================================================

- (void)drawFxTab
{
    // Top Add-Effect Bar
    panel(box(16, 72, 1028, 38), 0x161D1A, 0x2B362F, 8);
    label(@"ADD EFFECT:", box(26, 84, 86, 15), 9.5, rgb(0x88998E), NSFontWeightBold, NSTextAlignmentLeft, true);

    struct AddSpec { const char* lbl; FxKind kind; int variant; };
    constexpr std::array<AddSpec, 10> addList{{
        {"+ DIST", FxKind::Distortion, 0},
        {"+ HYPER", FxKind::Chorus, 1},
        {"+ CHORUS", FxKind::Chorus, 0},
        {"+ FLANG", FxKind::Flanger, 0},
        {"+ PHASER", FxKind::Phaser, 0},
        {"+ OTT", FxKind::Compressor, 1},
        {"+ EQ", FxKind::EQ, 0},
        {"+ FILTER", FxKind::Filter, 0},
        {"+ DELAY", FxKind::Delay, 1},
        {"+ REVERB", FxKind::Reverb, 0},
    }};
    for (size_t i = 0; i < addList.size(); ++i) {
        NSRect br = box(116 + i * 91, 80, 86, 22);
        const auto spec = addList[i];
        drawPill([NSString stringWithUTF8String:spec.lbl], br, false, NSPointInRect(_mouse, br), accent(fxTint(spec.kind)), 9.5);
        [self addButton:br action:[self, spec] {
            [self mutatePatch:^(Patch& p) {
                if (p.effects.size() >= 24) return;
                Effect e;
                e.kind = spec.kind;
                e.variant = spec.variant;
                e.enabled = true;
                if (e.kind == FxKind::Distortion) { e.drive = 0.4f; e.wet = 0.65f; }
                else if (e.kind == FxKind::Chorus) { e.rate = 0.5f; e.depth = 0.45f; e.time = spec.variant ? 0.014f : 0.018f; e.wet = 0.38f; }
                else if (e.kind == FxKind::Flanger) { e.rate = 0.35f; e.depth = 0.5f; e.time = 0.003f; e.feedback = 0.4f; e.wet = 0.35f; }
                else if (e.kind == FxKind::Phaser) { e.rate = 0.4f; e.depth = 0.5f; e.frequency = 0.5f; e.wet = 0.45f; }
                else if (e.kind == FxKind::Compressor) { e.frequency = -20.f; e.depth = 6.f; e.time = 0.1f; e.gain = 3.5f; e.wet = 0.55f; }
                else if (e.kind == FxKind::EQ) { e.frequency = 140.f; e.gain = 2.f; e.frequency2 = 5500.f; e.gain2 = 2.5f; e.wet = 1.f; }
                else if (e.kind == FxKind::Filter) { e.filter = {true, FilterMode::Low, 2, 0.65f, 0.25f, 0.15f, 1.f, 0.f}; e.frequency = 0.65f; e.resonance = 0.25f; e.wet = 1.f; }
                else if (e.kind == FxKind::Delay) { e.time = 0.375f; e.timeR = 0.5f; e.feedback = 0.38f; e.sync = true; e.wet = 0.30f; }
                else if (e.kind == FxKind::Reverb) { e.time = 3.2f; e.width = 0.9f; e.wet = 0.32f; }
                p.effects.push_back(e);
            }];
        }];
    }

    if (_patch->effects.empty()) {
        panel(box(16, 118, 1028, 430), 0x151B18, 0x27322B, 10);
        label(@"Effects rack is empty — click any effect above to build your chain",
              box(16, 315, 1028, 28), 14, rgb(0x7F8F85), NSFontWeightMedium, NSTextAlignmentCenter, false);
        return;
    }

    // 2-column grid of FX modules (up to 10 visible slots)
    const int total = static_cast<int>(_patch->effects.size());
    _fxScroll = std::clamp(_fxScroll, 0, std::max(0, total - 10));
    const int visible = std::min(10, total - _fxScroll);
    for (int slot = 0; slot < visible; ++slot) {
        const size_t idx = static_cast<size_t>(_fxScroll + slot);
        const auto& fx = _patch->effects[idx];
        const int col = slot / 5;
        const int row = slot % 5;
        const CGFloat x = 16 + col * 518;
        const CGFloat y = 118 + row * 87;
        NSRect card = box(x, y, 510, 81);
        NSColor* c = accent(fxTint(fx.kind));

        panel(card, 0x181F1C, fx.enabled ? 0x344339 : 0x242D28, 9);
        // Left color stripe
        fillRound(box(x + 2, y + 6, 4, 69), fx.enabled ? c : rgb(0x3D4942), nil, 2, 0);

        // Order badge + Power toggle + Title
        NSRect pwrR = box(x + 14, y + 8, 126, 22);
        NSString* hdr = [NSString stringWithFormat:@"%zu. %@%s", idx + 1, fx.enabled ? @"● " : @"○ ", fxTitle(fx)];
        drawPill(hdr, pwrR, fx.enabled, NSPointInRect(_mouse, pwrR), c, 9.0);
        [self addButton:pwrR action:[self, idx] {
            [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].enabled = !p.effects[idx].enabled; }];
        }];

        // Variant / mode toggle pill (context-sensitive)
        NSRect varR = box(x + 14, y + 36, 122, 22);
        if (fx.kind == FxKind::Distortion) {
            drawPill([NSString stringWithFormat:@"Mode: %s", distVariantName(fx.variant)], varR, fx.enabled, NSPointInRect(_mouse, varR), c, 9);
            [self addButton:varR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].variant = (p.effects[idx].variant + 1) % 5; }];
            }];
        } else if (fx.kind == FxKind::Compressor) {
            drawPill(fx.variant == 1 ? @"OTT Multiband" : @"Single Band", varR, fx.variant == 1, NSPointInRect(_mouse, varR), c, 9);
            [self addButton:varR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].variant = p.effects[idx].variant ? 0 : 1; }];
            }];
        } else if (fx.kind == FxKind::Delay) {
            NSRect ppR = box(x + 14, y + 36, 62, 22);
            NSRect syR = box(x + 80, y + 36, 56, 22);
            drawPill(fx.variant ? @"PING" : @"STR", ppR, fx.variant != 0, NSPointInRect(_mouse, ppR), c, 9);
            drawPill(@"BPM", syR, fx.sync, NSPointInRect(_mouse, syR), accent(0), 9);
            [self addButton:ppR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].variant = p.effects[idx].variant ? 0 : 1; }];
            }];
            [self addButton:syR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].sync = !p.effects[idx].sync; }];
            }];
        } else if (fx.kind == FxKind::Chorus) {
            drawPill(fx.variant == 1 ? @"Hyper 4V" : @"Classic", varR, fx.variant == 1, NSPointInRect(_mouse, varR), c, 9);
            [self addButton:varR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].variant = p.effects[idx].variant ? 0 : 1; }];
            }];
        } else if (fx.kind == FxKind::Filter) {
            drawPill([NSString stringWithUTF8String:filterModeLabel(fx.filter)], varR, fx.enabled, NSPointInRect(_mouse, varR), c, 9);
            [self addButton:varR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) cycleFilterMode(p.effects[idx].filter, 1); }];
            }];
        }

        // Reorder ↑ ↓ and Remove × buttons at bottom-left
        NSRect upR = box(x + 14, y + 61, 36, 15);
        NSRect dnR = box(x + 54, y + 61, 36, 15);
        NSRect rmR = box(x + 94, y + 61, 42, 15);
        drawPill(@"↑", upR, false, NSPointInRect(_mouse, upR), c, 9);
        drawPill(@"↓", dnR, false, NSPointInRect(_mouse, dnR), c, 9);
        drawPill(@"DEL", rmR, false, NSPointInRect(_mouse, rmR), accent(5), 8.5);
        [self addButton:upR action:[self, idx] {
            [self mutatePatch:^(Patch& p) {
                if (idx > 0 && idx < p.effects.size()) std::swap(p.effects[idx], p.effects[idx - 1]);
            }];
        }];
        [self addButton:dnR action:[self, idx] {
            [self mutatePatch:^(Patch& p) {
                if (idx + 1 < p.effects.size()) std::swap(p.effects[idx], p.effects[idx + 1]);
            }];
        }];
        [self addButton:rmR action:[self, idx] {
            [self mutatePatch:^(Patch& p) {
                if (idx < p.effects.size()) p.effects.erase(p.effects.begin() + static_cast<std::ptrdiff_t>(idx));
            }];
        }];

        // Effect-specific rotary knobs (x+148..500)
        const bool dim = !fx.enabled;
        const CGFloat kx = x + 150, ky = y + 10, kw = 68;
        int kSlot = 0;
        auto putKnob = [&](float v, float def, NSString* title, NSString* read, bool bip, std::function<void(float)> fn) {
            [self knob:box(kx + kw * kSlot++, ky, 62, 64) val:v def:def col:c title:title readout:read
               bipolar:bip dimmed:dim vstParam:ParamCount onChange:std::move(fn)];
        };

        switch (fx.kind) {
            case FxKind::Distortion:
                putKnob(fx.drive, 0.25f, @"DRIVE", fmtPct(fx.drive), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].drive = unit(v); }];
                });
                putKnob(fx.wet, 0.5f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Delay:
                putKnob(unit(fx.time / 2.f), 0.18f, @"TIME L", fmtTime(fx.time), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].time = std::max(0.01f, v * 2.f); }];
                });
                putKnob(unit(fx.timeR / 2.f), 0.25f, @"TIME R", fmtTime(fx.timeR), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].timeR = std::max(0.01f, v * 2.f); }];
                });
                putKnob(unit(fx.feedback), 0.35f, @"FDBK", fmtPct(fx.feedback), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].feedback = std::clamp(v * 0.89f, 0.f, 0.89f); }];
                });
                putKnob(fx.wet, 0.3f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Reverb:
                putKnob(unit(fx.time / 10.f), 0.32f, @"DECAY", fmtTime(fx.time), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].time = 0.2f + 9.8f * unit(v); }];
                });
                putKnob(fx.width, 0.85f, @"WIDTH", fmtPct(fx.width), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].width = unit(v); }];
                });
                putKnob(fx.wet, 0.3f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Chorus:
            case FxKind::Flanger:
                putKnob(unit(fx.rate / 8.f), 0.1f, @"RATE", [NSString stringWithFormat:@"%.2fHz", fx.rate], false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].rate = 0.05f + 7.95f * unit(v); }];
                });
                putKnob(unit(fx.depth), 0.45f, @"DEPTH", fmtPct(fx.depth), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].depth = unit(v); }];
                });
                putKnob(unit(fx.feedback), 0.25f, @"FDBK", fmtPct(fx.feedback), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].feedback = 0.8f * unit(v); }];
                });
                putKnob(fx.wet, 0.4f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Phaser:
                putKnob(unit(fx.rate / 8.f), 0.1f, @"RATE", [NSString stringWithFormat:@"%.2fHz", fx.rate], false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].rate = 0.05f + 7.95f * unit(v); }];
                });
                putKnob(unit(fx.depth), 0.45f, @"DEPTH", fmtPct(fx.depth), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].depth = unit(v); }];
                });
                putKnob(unit(fx.frequency), 0.5f, @"FREQ", fmtHz(cutoffHz(fx.frequency)), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = unit(v); }];
                });
                putKnob(unit(fx.feedback), 0.3f, @"FDBK", fmtPct(fx.feedback), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].feedback = 0.75f * unit(v); }];
                });
                putKnob(fx.wet, 0.45f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Compressor:
                putKnob(unit((fx.frequency + 60.f) / 60.f), 0.65f, @"THRESH", [NSString stringWithFormat:@"%.0fdB", fx.frequency], false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = -60.f + 60.f * unit(v); }];
                });
                putKnob(unit((fx.depth - 1.f) / 19.f), 0.25f, @"RATIO", [NSString stringWithFormat:@"%.1f:1", fx.depth], false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].depth = 1.f + 19.f * unit(v); }];
                });
                putKnob(unit((fx.gain + 12.f) / 36.f), 0.33f, @"GAIN", [NSString stringWithFormat:@"%+.1fdB", fx.gain], true, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain = -12.f + 36.f * unit(v); }];
                });
                putKnob(fx.wet, 0.55f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::EQ:
                putKnob(unit(std::log2(std::max(fx.frequency, 20.f) / 20.f) / 7.f), 0.4f, @"LO FRQ", fmtHz(fx.frequency), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = 20.f * std::exp2(7.f * unit(v)); }];
                });
                putKnob(unit((fx.gain + 18.f) / 36.f), 0.5f, @"LO GAIN", [NSString stringWithFormat:@"%+.1f", fx.gain], true, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain = -18.f + 36.f * unit(v); }];
                });
                putKnob(unit(std::log2(std::max(fx.frequency2, 500.f) / 500.f) / 5.f), 0.6f, @"HI FRQ", fmtHz(fx.frequency2), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency2 = 500.f * std::exp2(5.f * unit(v)); }];
                });
                putKnob(unit((fx.gain2 + 18.f) / 36.f), 0.5f, @"HI GAIN", [NSString stringWithFormat:@"%+.1f", fx.gain2], true, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain2 = -18.f + 36.f * unit(v); }];
                });
                putKnob(fx.wet, 1.f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Filter:
                putKnob(unit(fx.frequency), 0.65f, @"CUTOFF", fmtHz(cutoffHz(fx.frequency)), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = unit(v); }];
                });
                putKnob(unit(fx.resonance), 0.2f, @"RESO", fmtPct(fx.resonance), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].resonance = unit(v); }];
                });
                putKnob(unit(fx.drive), 0.f, @"DRIVE", fmtPct(fx.drive), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].drive = unit(v); }];
                });
                putKnob(fx.wet, 1.f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Width:
                putKnob(unit(fx.width / 2.f), 0.5f, @"WIDTH", fmtPct(fx.width), true, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].width = 2.f * unit(v); }];
                });
                putKnob(unit((fx.gain + 18.f) / 36.f), 0.5f, @"GAIN", [NSString stringWithFormat:@"%+.1f", fx.gain], true, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain = -18.f + 36.f * unit(v); }];
                });
                putKnob(fx.wet, 1.f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Shift:
                putKnob(unit((fx.rate + 500.f) / 1000.f), 0.5f, @"SHIFT", [NSString stringWithFormat:@"%+.0fHz", fx.rate], true, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].rate = -500.f + 1000.f * unit(v); }];
                });
                putKnob(fx.wet, 0.5f, @"MIX", fmtPct(fx.wet), false, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
        }
    }
}

// =========================================================================
// TAB 2: MODULATION MATRIX
// =========================================================================

- (void)drawMatrixTab
{
    panel(box(16, 72, 1028, 476), 0x181F1C, 0x2E3A33, 10);

    label([NSString stringWithFormat:@"MODULATION MATRIX  ·  %zu ROUTES", _patch->mods.size()],
          box(28, 84, 340, 18), 11, rgb(0xDCE6DC), NSFontWeightBold, NSTextAlignmentLeft, true);

    NSRect addR = box(926, 79, 106, 26);
    drawSolidButton(@"+ Add Route", addR, true, NSPointInRect(_mouse, addR), 10.5);
    [self addButton:addR action:[self] {
        [self mutatePatch:^(Patch& p) {
            if (p.mods.size() < 64)
                p.mods.push_back({6, 0, 0, ModTarget::Cutoff, 0.35f, false});
        }];
    }];

    // Column headers
    const CGFloat hy = 114;
    label(@"#", box(28, hy, 28, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"SOURCE", box(62, hy, 130, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"TYPE", box(206, hy, 48, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentCenter, true);
    label(@"AMOUNT", box(268, hy, 280, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentCenter, true);
    label(@"DESTINATION", box(566, hy, 180, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"AUX SRC", box(762, hy, 120, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    stroke({24, hy + 16}, {1036, hy + 16}, rgb(0x2B3730));

    if (_patch->mods.empty()) {
        label(@"No modulation routes — click + Add Route to connect LFOs, Envelopes or Macros",
              box(24, 310, 1012, 24), 13, rgb(0x76877D), NSFontWeightMedium, NSTextAlignmentCenter, false);
        return;
    }

    constexpr std::array<int, 16> srcCycle{6, 7, 8, 9, 2, 3, 4, 5, 25, 26, 27, 28, 16, 17, 1, 21};
    struct DestChoice { ModTarget target; int index; float scale; };
    constexpr std::array<DestChoice, 14> dstCycle{{
        {ModTarget::Cutoff, 0, 1.f}, {ModTarget::Resonance, 0, 1.f}, {ModTarget::Drive, 0, 1.f},
        {ModTarget::Position, 0, 1.f}, {ModTarget::Warp1, 0, 1.f}, {ModTarget::Pitch, 0, 24.f},
        {ModTarget::Level, 0, 1.f}, {ModTarget::Detune, 0, 1.f}, {ModTarget::Pan, 0, 1.f},
        {ModTarget::Position, 1, 1.f}, {ModTarget::Cutoff, 1, 1.f},
        {ModTarget::Amp, 0, 1.f}, {ModTarget::Tuning, 0, 12.f}, {ModTarget::LfoRate, 0, 1.f}
    }};

    const int total = static_cast<int>(_patch->mods.size());
    const int maxVis = 12;
    _matrixScroll = std::clamp(_matrixScroll, 0, std::max(0, total - maxVis));
    const int visible = std::min(maxVis, total - _matrixScroll);

    for (int row = 0; row < visible; ++row) {
        const size_t idx = static_cast<size_t>(_matrixScroll + row);
        const auto& m = _patch->mods[idx];
        const CGFloat ry = 136 + row * 33;
        if (row % 2 == 1) panel(box(24, ry, 1012, 30), 0x151B18, 0, 5);

        label([NSString stringWithFormat:@"%02zu", idx + 1], box(28, ry + 8, 28, 14), 10,
              rgb(0x6E7F74), NSFontWeightMedium, NSTextAlignmentLeft, true);

        NSRect srcR = box(62, ry + 4, 132, 22);
        drawPill(str(modSourceName(m.source)), srcR, true, NSPointInRect(_mouse, srcR), accent(1), 10);
        [self addButton:srcR action:[self, idx, srcCycle] {
            [self mutatePatch:^(Patch& p) {
                if (idx >= p.mods.size()) return;
                int k = 0;
                for (int i = 0; i < static_cast<int>(srcCycle.size()); ++i)
                    if (srcCycle[i] == p.mods[idx].source) { k = i; break; }
                p.mods[idx].source = srcCycle[(k + 1) % srcCycle.size()];
            }];
        }];

        NSRect dirR = box(206, ry + 4, 48, 22);
        drawPill(m.bipolar ? @"↔" : @"→", dirR, m.bipolar, NSPointInRect(_mouse, dirR), accent(2), 12);
        [self addButton:dirR action:[self, idx] {
            [self mutatePatch:^(Patch& p) { if (idx < p.mods.size()) p.mods[idx].bipolar = !p.mods[idx].bipolar; }];
        }];

        // Horizontal bipolar Amount bar
        NSRect amtR = box(268, ry + 5, 280, 20);
        const float maxRange = (m.target == ModTarget::Pitch || m.target == ModTarget::Tuning) ? 24.f : 1.f;
        const float normAmt = unit(0.5f + 0.5f * std::clamp(m.amount / maxRange, -1.f, 1.f));
        panel(amtR, 0x0F1412, NSPointInRect(_mouse, amtR) ? 0x4A5E52 : 0x29352E, 5);
        const CGFloat midX = NSMidX(amtR);
        const CGFloat valX = NSMinX(amtR) + normAmt * NSWidth(amtR);
        const CGFloat bx0 = std::min(midX, valX), bx1 = std::max(midX, valX);
        if (bx1 - bx0 > 1.0)
            fillRound(box(bx0, NSMinY(amtR) + 3, bx1 - bx0, NSHeight(amtR) - 6), accent(0, 0.72), nil, 3, 0);
        stroke({midX, NSMinY(amtR) + 2}, {midX, NSMaxY(amtR) - 2}, rgb(0x526358));
        NSString* amtTxt = (m.target == ModTarget::Pitch || m.target == ModTarget::Tuning)
            ? [NSString stringWithFormat:@"%+.1f st", m.amount]
            : [NSString stringWithFormat:@"%+.0f%%", m.amount * 100.f];
        label(amtTxt, box(NSMinX(amtR) + 6, NSMinY(amtR) + 3, NSWidth(amtR) - 12, 14), 9.5,
              rgb(0xEAF2E8), NSFontWeightSemibold, NSTextAlignmentRight, true);
        _drags.push_back({amtR, normAmt, 0.5f, true, ParamCount, [self, idx, maxRange](float v) {
            [self mutatePatch:^(Patch& p) {
                if (idx < p.mods.size()) p.mods[idx].amount = std::clamp((v * 2.f - 1.f) * maxRange, -maxRange, maxRange);
            }];
        }});

        NSRect dstR = box(566, ry + 4, 180, 22);
        drawPill(str(modDestName(m)), dstR, true, NSPointInRect(_mouse, dstR), accent(0), 10);
        [self addButton:dstR action:[self, idx, dstCycle] {
            [self mutatePatch:^(Patch& p) {
                if (idx >= p.mods.size()) return;
                int k = 0;
                for (int i = 0; i < static_cast<int>(dstCycle.size()); ++i)
                    if (dstCycle[i].target == p.mods[idx].target && dstCycle[i].index == p.mods[idx].index) { k = i; break; }
                const auto& next = dstCycle[(k + 1) % dstCycle.size()];
                const bool wasPitch = p.mods[idx].target == ModTarget::Pitch || p.mods[idx].target == ModTarget::Tuning;
                const bool nowPitch = next.target == ModTarget::Pitch || next.target == ModTarget::Tuning;
                if (wasPitch && !nowPitch) p.mods[idx].amount = std::clamp(p.mods[idx].amount / 24.f, -1.f, 1.f);
                if (!wasPitch && nowPitch) p.mods[idx].amount = std::clamp(p.mods[idx].amount * 12.f, -24.f, 24.f);
                p.mods[idx].target = next.target;
                p.mods[idx].index = next.index;
            }];
        }];

        NSRect auxR = box(762, ry + 4, 118, 22);
        drawPill(m.aux ? str(modSourceName(m.aux)) : @"None", auxR, m.aux != 0, NSPointInRect(_mouse, auxR), accent(3), 9.5);
        [self addButton:auxR action:[self, idx] {
            constexpr std::array<int, 7> auxCycle{0, 1, 25, 26, 27, 28, 16};
            [self mutatePatch:^(Patch& p) {
                if (idx >= p.mods.size()) return;
                int k = 0;
                for (int i = 0; i < static_cast<int>(auxCycle.size()); ++i)
                    if (auxCycle[i] == p.mods[idx].aux) { k = i; break; }
                p.mods[idx].aux = auxCycle[(k + 1) % auxCycle.size()];
            }];
        }];

        NSRect delR = box(982, ry + 4, 42, 22);
        drawPill(@"×", delR, false, NSPointInRect(_mouse, delR), accent(5), 12);
        [self addButton:delR action:[self, idx] {
            [self mutatePatch:^(Patch& p) {
                if (idx < p.mods.size()) p.mods.erase(p.mods.begin() + static_cast<std::ptrdiff_t>(idx));
            }];
        }];
    }
    if (total > maxVis) {
        label([NSString stringWithFormat:@"Scroll to view %d–%d of %d routes", _matrixScroll + 1, _matrixScroll + visible, total],
              box(28, 530, 340, 14), 9, rgb(0x76877D), NSFontWeightMedium, NSTextAlignmentLeft, true);
    }
}

// =========================================================================
// TAB 3: PRESET BROWSER (FACTORY + USER/SERUM FOLDER)
// =========================================================================

- (void)drawPresetsTab
{
    // Left Category Sidebar
    panel(box(16, 72, 188, 476), 0x181F1C, 0x2E3A33, 10);
    label(@"CATEGORIES", box(28, 84, 160, 14), 9.5, rgb(0x88998E), NSFontWeightBold, NSTextAlignmentLeft, true);

    constexpr const char* cats[9]{"All Presets", "Factory Bank", "Bass", "Lead", "Pad", "Pluck", "Keys", "FX / Arp", "Folder / Serum"};
    for (int c = 0; c < 9; ++c) {
        NSRect cr = box(26, 106 + c * 31, 168, 26);
        drawPill([NSString stringWithUTF8String:cats[c]], cr, _presetCat == c, NSPointInRect(_mouse, cr), accent(0), 10.5);
        [self addButton:cr action:[self, c] {
            self->_presetCat = c;
            self->_presetScroll = 0;
            [self setNeedsDisplay:YES];
        }];
    }

    stroke({26, 396}, {194, 396}, rgb(0x2B3730));
    NSRect openB = box(26, 408, 168, 28);
    NSRect scanB = box(26, 442, 168, 28);
    NSRect saveB = box(26, 476, 168, 28);
    NSRect libB  = box(26, 510, 168, 28);
    drawSolidButton(@"Open Preset…", openB, true, NSPointInRect(_mouse, openB), 10.5);
    drawSolidButton(@"Scan Folder…", scanB, false, NSPointInRect(_mouse, scanB), 10.5);
    drawSolidButton(@"Save as .elxp…", saveB, false, NSPointInRect(_mouse, saveB), 10.5);
    drawSolidButton(@"Sample Library…", libB, false, NSPointInRect(_mouse, libB), 10.5);
    [self addButton:openB action:[self] { [self openPreset]; }];
    [self addButton:scanB action:[self] { [self scanPresetFolder]; }];
    [self addButton:saveB action:[self] { [self savePreset]; }];
    [self addButton:libB  action:[self] { [self chooseRoot]; }];

    // Right Preset List Table
    panel(box(214, 72, 830, 476), 0x181F1C, 0x2E3A33, 10);
    const auto items = [self browserItems];

    const CGFloat hy = 84;
    label(@"PRESET", box(228, hy, 250, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"CATEGORY", box(490, hy, 95, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"FORMAT", box(595, hy, 85, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"DESCRIPTION / NOTES", box(690, hy, 340, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    stroke({224, hy + 16}, {1034, hy + 16}, rgb(0x2B3730));

    if (items.empty()) {
        label(@"No presets in this category — click Scan Folder… or Open Preset… to browse Serum / .elxp banks",
              box(224, 290, 810, 24), 12.5, rgb(0x76877D), NSFontWeightMedium, NSTextAlignmentCenter, false);
        return;
    }

    const int total = static_cast<int>(items.size());
    const int maxVis = 13;
    _presetScroll = std::clamp(_presetScroll, 0, std::max(0, total - maxVis));
    const int visible = std::min(maxVis, total - _presetScroll);

    for (int r = 0; r < visible; ++r) {
        const auto& item = items[_presetScroll + r];
        const CGFloat ry = 106 + r * 31;
        NSRect rowR = box(222, ry, 814, 28);
        const bool selected = (item.factory && item.factoryIndex == _activeFactoryIndex && _patch->format == 3) ||
                              (!item.factory && !item.path.empty() && item.path == _patch->origin);
        const bool hover = NSPointInRect(_mouse, rowR);

        if (selected) {
            fillRound(rowR, accent(0, 0.16), accent(0, 0.75), 6, 1.0);
        } else if (hover) {
            panel(rowR, 0x222C26, 0x38493F, 6);
        } else if (r % 2 == 1) {
            panel(rowR, 0x151B18, 0, 5);
        }

        label(str(item.name), box(232, ry + 6, 248, 16), 11.5,
              selected ? accent(0) : rgb(0xEAEFE8), selected ? NSFontWeightBold : NSFontWeightMedium, NSTextAlignmentLeft, false);
        label(str(item.category), box(490, ry + 7, 92, 14), 10, rgb(0x9EAE9F), NSFontWeightMedium, NSTextAlignmentLeft, true);

        NSColor* tagCol = item.formatTag == "FACTORY" ? accent(0) :
                          item.formatTag == "SERUM 2" ? accent(1) :
                          item.formatTag == "SERUM 1" ? accent(4) : accent(2);
        label(str(item.formatTag), box(595, ry + 7, 82, 14), 9.5, tagCol, NSFontWeightBold, NSTextAlignmentLeft, true);
        label(str(item.desc), box(690, ry + 7, 336, 14), 10, rgb(0x88998E), NSFontWeightRegular, NSTextAlignmentLeft, false);

        [self addButton:rowR action:[self, item] {
            if (item.factory) {
                [self loadFactoryAt:item.factoryIndex];
            } else if (!item.path.empty()) {
                [self loadURL:[NSURL fileURLWithPath:str(item.path.string())]];
            }
        }];
    }

    label([NSString stringWithFormat:@"Showing %d–%d of %d presets (scroll with mouse wheel · click to load)",
           _presetScroll + 1, _presetScroll + visible, total],
          box(228, 526, 620, 14), 9, rgb(0x76877D), NSFontWeightMedium, NSTextAlignmentLeft, true);
}

// =========================================================================
// BOTTOM PERFORMANCE DOCK (MACROS + WHEELS + KEYBOARD + STATUS)
// =========================================================================

- (void)drawPerformanceDock
{
    // 8 Named Macro Controls (y: 556..610)
    panel(box(16, 556, 1028, 54), 0x161D1A, 0x2B3730, 8);
    for (int m = 0; m < 8; ++m) {
        const CGFloat mx = 22 + m * 127;
        const ParamID pid = static_cast<ParamID>(Macro1 + m);
        const float v = static_cast<float>(_plugin->getParamNormalized(pid));
        NSRect mr = box(mx, 560, 122, 46);
        const bool hover = NSPointInRect(_mouse, mr);

        // Mini horizontal macro bar + knob dot + name + %
        NSString* mName = str(_patch->macroNames[m].empty() ? ("Macro " + std::to_string(m + 1)) : _patch->macroNames[m]);
        label(mName, box(mx + 4, 564, 80, 13), 9.5, rgb(hover ? 0xEAF2E8 : 0xA8B6AC), NSFontWeightBold, NSTextAlignmentLeft, true);
        label(fmtPct(v), box(mx + 82, 564, 36, 13), 9.5, accent(m % 3), NSFontWeightSemibold, NSTextAlignmentRight, true);

        NSRect rail = box(mx + 4, 586, 114, 7);
        panel(rail, 0x26322B, 0, 3.5);
        if (v > 0.005f) fillRound(box(NSMinX(rail), NSMinY(rail), NSWidth(rail) * v, 7), accent(m % 3), nil, 3.5, 0);
        NSBezierPath* thumb = [NSBezierPath bezierPathWithOvalInRect:box(NSMinX(rail) + NSWidth(rail) * v - 5, NSMinY(rail) - 1.5, 10, 10)];
        [rgb(0xEFF6ED) setFill]; [thumb fill];

        _drags.push_back({mr, v, _patch->macros[m], true, pid, [self, pid](float next) {
            self->_plugin->editParam(pid, next);
        }});
    }

    // Pitch Bend & Mod Wheel vertical strips (x: 16..76, y: 616..670)
    auto drawWheel = [&](NSRect r, ParamID pid, NSString* lbl, bool bipolar, NSColor* col) {
        const float v = static_cast<float>(_plugin->getParamNormalized(pid));
        panel(r, 0x131916, NSPointInRect(_mouse, r) ? 0x46584D : 0x2B362F, 5);
        const CGFloat barY = NSMaxY(r) - 14 - v * (NSHeight(r) - 20);
        fillRound(box(NSMinX(r) + 4, barY - 3, NSWidth(r) - 8, 6), col, nil, 2.5, 0);
        label(lbl, box(NSMinX(r), NSMaxY(r) - 12, NSWidth(r), 11), 8, rgb(0x88998E), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({r, v, bipolar ? 0.5f : 0.f, false, pid, [self, pid](float next) {
            self->_plugin->editParam(pid, next);
        }});
    };
    drawWheel(box(16, 616, 28, 54), PitchBend, @"PB", true, accent(0));
    drawWheel(box(48, 616, 28, 54), ModWheel, @"MW", false, accent(1));

    // 4-Octave Playable Keyboard (C2..B5)
    for (int i = 0; i < 28; ++i) {
        const int key = 36 + (i / 7) * 12 + whites[i % 7];
        panel(whiteKey(i), key == _playing ? 0xC8F46B : 0xD7DFD4, 0, 2.5);
        if (i % 7 == 0) {
            label([NSString stringWithFormat:@"C%d", 2 + i / 7], NSOffsetRect(whiteKey(i), 0, 38),
                  8.5, rgb(0x455348), NSFontWeightBold, NSTextAlignmentCenter, true);
        }
    }
    for (int i = 0; i < 28; ++i) {
        if (blacks[i % 7] < 0) continue;
        const int key = 36 + (i / 7) * 12 + blacks[i % 7];
        panel(blackKey(i), key == _playing ? 0xA8D94A : 0x19231D, 0x0E1410, 2.0);
    }

    // Footer Status Strip (y: 676..700)
    NSString* info = _status;
    if (!info) {
        info = [NSString stringWithFormat:@"Voices %d/%d  ·  %zu mods  ·  %zu FX  ·  %zu notices  ·  Drag .fxp / .SerumPreset / .elxp anywhere",
                _voices, _patch->polyphony, _patch->mods.size(), _patch->effects.size(), _patch->issues.size()];
    }
    label(info, box(18, 681, 680, 16), 9.5, rgb(0x88998E), NSFontWeightMedium, NSTextAlignmentLeft, true);

    NSRect initR = box(712, 677, 52, 21);
    NSRect logR  = box(770, 677, 84, 21);
    NSRect libR  = box(860, 677, 126, 21);
    drawPill(@"Init", initR, false, NSPointInRect(_mouse, initR), accent(0), 9.5);
    drawPill(@"Import log", logR, false, NSPointInRect(_mouse, logR), accent(1), 9.5);
    drawPill(@"Sample library…", libR, false, NSPointInRect(_mouse, libR), accent(0), 9.5);
    [self addButton:initR action:[self] {
        auto init = initPatch();
        init->library = self->_root;
        self->_plugin->load(init);
        self->_patch = std::move(init);
        self->_activeFactoryIndex = -1;
        self->_bankIndex = -1;
        self->_status = nil;
        [self setNeedsDisplay:YES];
    }];
    [self addButton:logR action:[self] { [self showReport]; }];
    [self addButton:libR action:[self] { [self chooseRoot]; }];

    label([NSString stringWithFormat:@"v%s", version], box(994, 681, 50, 14), 9.5,
          rgb(0x697A6F), NSFontWeightSemibold, NSTextAlignmentRight, true);
}

- (void)drawRect:(NSRect)dirtyRect
{
    _buttons.clear();
    _drags.clear();
    _lfoCanvasRect = NSZeroRect;

    [rgb(0x0F1412) setFill];
    NSRectFill(self.bounds);

    [self drawHeader];
    switch (_tab) {
        case 0: [self drawOscTab]; break;
        case 1: [self drawFxTab]; break;
        case 2: [self drawMatrixTab]; break;
        case 3: [self drawPresetsTab]; break;
    }
    [self drawPerformanceDock];

    if (_dragHighlight) {
        auto* overlay = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(self.bounds, 6, 6) xRadius:14 yRadius:14];
        [rgb(0x0E1310, 0.62) setFill];
        [overlay fill];
        [accent(0) setStroke];
        [overlay setLineWidth:2.5];
        [overlay stroke];
        NSRect badge = box(W / 2 - 170, H / 2 - 26, 340, 52);
        panel(badge, 0x19231D, 0xC8F46B, 10);
        label(@"Drop Serum (.fxp / .SerumPreset) or .elxp preset",
              NSOffsetRect(badge, 0, 16), 13.5, rgb(0xEEF5EC), NSFontWeightSemibold, NSTextAlignmentCenter);
    }
}

// =========================================================================
// FILE IMPORT / SAVE / BANK / DIALOGS
// =========================================================================

- (void)updateBank:(NSURL*)url
{
    if (!url || url.path.length == 0) return;
    NSURL* dir = url.hasDirectoryPath ? url : [url URLByDeletingLastPathComponent];
    NSArray<NSURL*>* all = [[NSFileManager defaultManager] contentsOfDirectoryAtURL:dir
        includingPropertiesForKeys:@[NSURLIsRegularFileKey] options:NSDirectoryEnumerationSkipsHiddenFiles error:nil];
    NSMutableArray<NSURL*>* matching = [NSMutableArray array];
    for (NSURL* entry in all) {
        NSNumber* regular;
        if (presetURL(entry) && [entry getResourceValue:&regular forKey:NSURLIsRegularFileKey error:nil] && regular.boolValue)
            [matching addObject:entry];
    }
    _bank = [matching sortedArrayUsingComparator:^NSComparisonResult(NSURL* a, NSURL* b) {
        return [a.lastPathComponent localizedStandardCompare:b.lastPathComponent];
    }];
    _bankIndex = -1;
    if (!url.hasDirectoryPath) {
        for (NSUInteger i = 0; i < _bank.count; ++i) {
            if ([_bank[i].lastPathComponent isEqualToString:url.lastPathComponent]) {
                _bankIndex = static_cast<NSInteger>(i);
                break;
            }
        }
    }
}

- (void)loadURL:(NSURL*)url { [self loadURL:url reusing:{}]; }

- (void)loadURL:(NSURL*)url reusing:(std::shared_ptr<const Patch>)previous
{
    if (_busy || (!previous && (!url || !presetURL(url)))) return;
    _busy = true;
    _status = @"Loading preset and audio assets…";
    [self setNeedsDisplay:YES];
    const auto file = url ? filePath(url) : std::filesystem::path{};
    const auto root = _root;
    Parameters settings{};
    if (previous)
        for (unsigned i = 0; i < ParamCount; ++i) settings[i] = static_cast<float>(_plugin->getParamNormalized(i));
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        std::shared_ptr<const Patch> result;
        std::string error;
        try { result = previous ? importPreset(previous->original, previous->origin, root) : importFile(file, root); }
        catch (const std::exception& e) { error = e.what(); }
        catch (...) { error = "Unknown import error"; }
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_busy = false;
            if (result) {
                self->_plugin->load(result, previous ? &settings : nullptr);
                self->_patch = result;
                self->_activeFactoryIndex = -1;
                self->_status = nil;
                if (!previous) [self updateBank:url];
            } else {
                self->_status = [NSString stringWithFormat:@"Import failed · %@", str(error)];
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
    for (NSString* ext in @[@"fxp", @"SerumPreset", @"elxp"]) {
        if (UTType* t = [UTType typeWithFilenameExtension:ext]) [types addObject:t];
    }
    if (types.count > 0) dialog.allowedContentTypes = types;
    dialog.prompt = @"Import";
    if (!_patch->origin.empty())
        dialog.directoryURL = [NSURL fileURLWithPath:str(_patch->origin.parent_path().string()) isDirectory:YES];
    [dialog beginWithCompletionHandler:^(NSModalResponse result) {
        if (result == NSModalResponseOK) [self loadURL:dialog.URL];
    }];
}

- (void)scanPresetFolder
{
    NSOpenPanel* dialog = [NSOpenPanel openPanel];
    dialog.canChooseFiles = NO;
    dialog.canChooseDirectories = YES;
    dialog.allowsMultipleSelection = NO;
    dialog.message = @"Select a folder containing Serum (.fxp, .SerumPreset) or Elexerum (.elxp) presets.";
    dialog.prompt = @"Scan Folder";
    [dialog beginWithCompletionHandler:^(NSModalResponse result) {
        if (result != NSModalResponseOK || !dialog.URL) return;
        [self updateBank:dialog.URL];
        self->_presetCat = 8;
        self->_presetScroll = 0;
        self->_status = [NSString stringWithFormat:@"Scanned %lu presets in %@",
                         (unsigned long)self->_bank.count, dialog.URL.lastPathComponent];
        [self setNeedsDisplay:YES];
    }];
}

- (void)savePreset
{
    NSSavePanel* dialog = [NSSavePanel savePanel];
    dialog.prompt = @"Save";
    dialog.nameFieldStringValue = [NSString stringWithFormat:@"%@.elxp", str(_patch->name.empty() ? "My Preset" : _patch->name)];
    if (UTType* t = [UTType typeWithFilenameExtension:@"elxp"]) dialog.allowedContentTypes = @[t];
    [dialog beginWithCompletionHandler:^(NSModalResponse result) {
        if (result != NSModalResponseOK || !dialog.URL) return;
        auto toSave = std::make_shared<Patch>(*self->_patch);
        const auto path = filePath(dialog.URL);
        toSave->name = path.stem().string();
        toSave->format = 3;
        toSave->origin = path;
        toSave->modified = false;
        for (int m = 0; m < 8; ++m)
            toSave->macros[m] = static_cast<float>(self->_plugin->getParamNormalized(Macro1 + m));
        if (saveElxpFile(*toSave, path)) {
            toSave->original = serializeElxp(*toSave);
            self->_patch = toSave;
            self->_plugin->updateLive(toSave);
            [self updateBank:dialog.URL];
            self->_status = [NSString stringWithFormat:@"Saved %@.elxp", str(toSave->name)];
        } else {
            self->_status = @"Failed to write .elxp preset";
        }
        [self setNeedsDisplay:YES];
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
        if (!self->_patch->original.empty() && (self->_patch->format == 1 || self->_patch->format == 2)) {
            NSURL* url = self->_patch->origin.empty() ? nil :
                [NSURL fileURLWithPath:str(self->_patch->origin.string())];
            [self loadURL:url reusing:self->_patch];
        } else {
            [self mutatePatch:^(Patch& p) { p.library = self->_root; }];
            self->_status = [NSString stringWithFormat:@"Sample library · %@", dialog.URL.lastPathComponent];
            [self setNeedsDisplay:YES];
        }
    }];
}

- (void)showReport
{
    NSAlert* dialog = [NSAlert new];
    dialog.messageText = @"Preset import & engine info";
    dialog.informativeText = str(_patch->name);
    [dialog addButtonWithTitle:@"Done"];
    NSString* fmt = _patch->format == 1 ? @"Serum 1 (.fxp)" :
                    _patch->format == 2 ? @"Serum 2 (.SerumPreset)" :
                    _patch->format == 3 ? @"Elexerum Native (.elxp)" : @"Init";
    NSMutableString* text = [NSMutableString stringWithFormat:@"Format: %@  ·  %zu modulation routes  ·  %zu effects\n\n",
        fmt, _patch->mods.size(), _patch->effects.size()];
    for (const auto& issue : _patch->issues) [text appendFormat:@"• %@\n", str(issue)];
    if (_patch->issues.empty()) [text appendString:@"No missing assets or unmapped routes reported.\n"];
    [text appendString:@"\nElexerum uses its own band-limited DSP engine. Filter, warp and effect character can differ from Serum."];
    NSScrollView* scroll = [[NSScrollView alloc] initWithFrame:box(0, 0, 440, 185)];
    scroll.borderType = NSBezelBorder;
    scroll.hasVerticalScroller = YES;
    NSTextView* content = [[NSTextView alloc] initWithFrame:scroll.bounds];
    content.editable = NO;
    content.selectable = YES;
    content.verticallyResizable = YES;
    content.autoresizingMask = NSViewWidthSizable;
    content.textContainer.widthTracksTextView = YES;
    content.textContainerInset = NSMakeSize(9, 9);
    content.font = [NSFont systemFontOfSize:12];
    content.string = text;
    scroll.documentView = content;
    dialog.accessoryView = scroll;
    if (self.window) [dialog beginSheetModalForWindow:self.window completionHandler:nil];
    else [dialog runModal];
}

// =========================================================================
// MOUSE / KEYBOARD / SCROLL / DRAG-DROP INTERACTION
// =========================================================================

- (int)keyAt:(NSPoint)p
{
    if (!NSPointInRect(p, keysRect)) return -1;
    for (int i = 0; i < 28; ++i)
        if (blacks[i % 7] >= 0 && NSPointInRect(p, blackKey(i)))
            return 36 + (i / 7) * 12 + blacks[i % 7];
    const auto i = std::clamp(static_cast<int>((p.x - keysRect.origin.x) / (keysRect.size.width / 28.0)), 0, 27);
    return 36 + (i / 7) * 12 + whites[i % 7];
}

- (void)playKey:(int)note
{
    if (note == _playing) return;
    if (_playing >= 0) _plugin->preview(_playing, false);
    _playing = note;
    if (note >= 0) _plugin->preview(note, true);
    [self setNeedsDisplay:YES];
}

- (void)paintLfoAt:(NSPoint)p
{
    if (NSIsEmptyRect(_lfoCanvasRect)) return;
    const CGFloat pad = 6;
    const float xn = unit(static_cast<float>((p.x - (NSMinX(_lfoCanvasRect) + pad)) / (NSWidth(_lfoCanvasRect) - pad * 2)));
    const float yn = unit(static_cast<float>((NSMaxY(_lfoCanvasRect) - pad - p.y) / (NSHeight(_lfoCanvasRect) - pad * 2)));
    const int idx = std::clamp(static_cast<int>(std::lround(xn * 255.f)), 0, 255);
    const int li = std::clamp(_selLfo, 0, 3);
    const int prevIdx = _lastLfoIdx;
    _lastLfoIdx = idx;
    [self mutatePatch:^(Patch& patch) {
        auto& c = patch.lfos[li].curve;
        if (prevIdx >= 0 && std::abs(idx - prevIdx) > 1 && std::abs(idx - prevIdx) < 96) {
            const float y0 = c[prevIdx];
            const int lo = std::min(prevIdx, idx), hi = std::max(prevIdx, idx);
            for (int k = lo; k <= hi; ++k) {
                const float t = static_cast<float>(k - prevIdx) / static_cast<float>(idx - prevIdx);
                c[k] = unit(mix(y0, yn, t));
            }
        } else {
            for (int d = -2; d <= 2; ++d) {
                const int j = std::clamp(idx + d, 0, 255);
                c[j] = yn;
            }
        }
    }];
}

- (void)mouseDown:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];

    // Interactive LFO freehand drawing
    if (_tab == 0 && !NSIsEmptyRect(_lfoCanvasRect) && NSPointInRect(p, _lfoCanvasRect)) {
        _drawingLfo = true;
        _lastLfoIdx = -1;
        [self paintLfoAt:p];
        return;
    }

    // Playable keyboard
    if (auto key = [self keyAt:p]; key >= 0) {
        [self playKey:key];
        return;
    }

    // Buttons (reverse order for top-most hit)
    for (int i = static_cast<int>(_buttons.size()) - 1; i >= 0; --i) {
        if (NSPointInRect(p, _buttons[i].rect)) {
            auto fn = _buttons[i].onClick;
            if (fn) fn();
            return;
        }
    }

    // Knobs / Sliders / Numeric Drags
    for (int i = static_cast<int>(_drags.size()) - 1; i >= 0; --i) {
        if (!NSPointInRect(p, _drags[i].rect)) continue;
        const auto& d = _drags[i];
        if (d.vstParam < ParamCount) _plugin->beginParam(d.vstParam);
        if (event.clickCount > 1) {
            if (d.onChange) d.onChange(d.resetValue);
            if (d.vstParam < ParamCount) _plugin->endParam(d.vstParam);
            return;
        }
        _activeDrag = i;
        _dragOrigin = p;
        _dragStartVal = d.initialValue;
        if (d.horizontal) {
            const float next = unit(static_cast<float>((p.x - NSMinX(d.rect)) / std::max<CGFloat>(1.0, NSWidth(d.rect))));
            if (d.onChange) d.onChange(next);
        }
        return;
    }
}

- (void)mouseDragged:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    if (_drawingLfo) {
        [self paintLfoAt:p];
        return;
    }
    if (_playing >= 0) {
        if (auto key = [self keyAt:p]; key >= 0) [self playKey:key];
        return;
    }
    if (_activeDrag >= 0 && _activeDrag < static_cast<int>(_drags.size())) {
        const auto& d = _drags[_activeDrag];
        const bool fine = (event.modifierFlags & NSEventModifierFlagShift) != 0;
        float next = _dragStartVal;
        if (d.horizontal) {
            if (fine) {
                next = unit(_dragStartVal + static_cast<float>((p.x - _dragOrigin.x) / (NSWidth(d.rect) * 4.0)));
            } else {
                next = unit(static_cast<float>((p.x - NSMinX(d.rect)) / std::max<CGFloat>(1.0, NSWidth(d.rect))));
            }
        } else {
            const CGFloat sens = fine ? 520.0 : 140.0;
            next = unit(_dragStartVal + static_cast<float>((_dragOrigin.y - p.y) / sens));
        }
        if (d.onChange) d.onChange(next);
    }
}

- (void)mouseUp:(NSEvent*)event
{
    _drawingLfo = false;
    _lastLfoIdx = -1;
    if (_playing >= 0) [self playKey:-1];
    if (_activeDrag >= 0 && _activeDrag < static_cast<int>(_drags.size())) {
        const auto& d = _drags[_activeDrag];
        if (d.vstParam == PitchBend && d.onChange) d.onChange(0.5f); // Pitch bend springs back to center!
        if (d.vstParam < ParamCount) _plugin->endParam(d.vstParam);
    }
    _activeDrag = -1;
}

- (void)scrollWheel:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    const CGFloat dy = event.scrollingDeltaY;
    if (std::abs(dy) < 0.001) return;

    // Scroll preset list / matrix / FX rack
    if (_tab == 3 && NSPointInRect(p, box(214, 72, 830, 476))) {
        _presetScroll += dy < 0 ? 1 : -1;
        [self setNeedsDisplay:YES];
        return;
    }
    if (_tab == 2 && NSPointInRect(p, box(16, 72, 1028, 476))) {
        _matrixScroll += dy < 0 ? 1 : -1;
        [self setNeedsDisplay:YES];
        return;
    }
    if (_tab == 1 && NSPointInRect(p, box(16, 118, 1028, 430))) {
        _fxScroll += dy < 0 ? 1 : -1;
        [self setNeedsDisplay:YES];
        return;
    }

    const float step = (event.modifierFlags & NSEventModifierFlagShift) ? 0.003f : 0.015f;
    for (int i = static_cast<int>(_drags.size()) - 1; i >= 0; --i) {
        if (!NSPointInRect(p, _drags[i].rect)) continue;
        const auto& d = _drags[i];
        const float next = unit(d.initialValue + static_cast<float>(dy > 0 ? step : -step));
        if (d.vstParam < ParamCount) _plugin->beginParam(d.vstParam);
        if (d.onChange) d.onChange(next);
        if (d.vstParam < ParamCount) _plugin->endParam(d.vstParam);
        return;
    }
}

- (NSURL*)pasteURL:(id<NSDraggingInfo>)data
{
    return [[data draggingPasteboard] readObjectsForClasses:@[[NSURL class]]
        options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}].firstObject;
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender
{
    const bool ok = !_busy && presetURL([self pasteURL:sender]);
    if (ok && !_dragHighlight) { _dragHighlight = true; [self setNeedsDisplay:YES]; }
    return ok ? NSDragOperationCopy : NSDragOperationNone;
}
- (void)draggingExited:(id<NSDraggingInfo>)sender
{
    if (_dragHighlight) { _dragHighlight = false; [self setNeedsDisplay:YES]; }
}
- (void)draggingEnded:(id<NSDraggingInfo>)sender
{
    if (_dragHighlight) { _dragHighlight = false; [self setNeedsDisplay:YES]; }
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender
{
    if (_dragHighlight) { _dragHighlight = false; [self setNeedsDisplay:YES]; }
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
        if (std::memcmp(iid, IPlugView_iid, 16) != 0 && std::memcmp(iid, FUnknown_iid, 16) != 0)
            return kNoInterface;
        *out = static_cast<IPlugView*>(this);
        addRef();
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { auto left = --refs; if (!left) delete this; return left; }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString name) override {
        return name && std::strcmp(name, kPlatformTypeNSView) == 0 ? kResultOk : kResultFalse;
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
    tresult PLUGIN_API onKeyDown(char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API onKeyUp(char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API getSize(ViewRect* rect) override {
        if (!rect) return kInvalidArgument;
        *rect = ViewRect(0, 0, W, H);
        return kResultOk;
    }
    tresult PLUGIN_API onSize(ViewRect* rect) override {
        return rect && rect->getWidth() == W && rect->getHeight() == H ? kResultOk : kResultFalse;
    }
    tresult PLUGIN_API onFocus(TBool) override { return kResultOk; }
    tresult PLUGIN_API setFrame(IPlugFrame*) override { return kResultOk; }
    tresult PLUGIN_API canResize() override { return kResultFalse; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* rect) override {
        if (!rect) return kInvalidArgument;
        rect->right = rect->left + W;
        rect->bottom = rect->top + H;
        return kResultOk;
    }
};
} // namespace
IPlugView* makeEditor(Plugin& p) { return new Editor(p); }
} // namespace elexerum
