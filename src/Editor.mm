#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <Accelerate/Accelerate.h>
#include "Plugin.hpp"
#include <functional>
#include <optional>
#include <set>
#include <unordered_map>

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
    label(text, box(NSMinX(r) + 2, ty, NSWidth(r) - 4, fontSize + 5), fontSize, fg,
          NSFontWeightSemibold, NSTextAlignmentCenter, true);
}
void drawSolidButton(NSString* text, NSRect r, bool primary, bool hover, CGFloat fontSize = 11) {
    NSColor* bg = primary ? rgb(hover ? 0xDCFCA0 : 0xC8F46B) : rgb(hover ? 0x2F3A33 : 0x202823);
    NSColor* bd = primary ? nil : rgb(hover ? 0x4B5C51 : 0x35423A);
    fillRound(r, bg, bd, 6.5, 1.0);
    const CGFloat ty = NSMinY(r) + std::floor((NSHeight(r) - (fontSize + 4)) * 0.5);
    label(text, box(NSMinX(r) + 3, ty, NSWidth(r) - 6, fontSize + 5), fontSize,
          primary ? rgb(0x12190B) : rgb(0xE5ECE4), NSFontWeightSemibold, NSTextAlignmentCenter, false);
}

struct ModRingInfo {
    bool active{};
    float minVal{}, maxVal{}, liveVal{};
};

// Precision rotary knob with live Serum/Vital-style modulation arc & drop highlight
void drawRotaryKnob(NSRect r, float norm, NSColor* col, NSString* title, NSString* readout,
                    bool bipolar = false, bool hover = false, bool dimmed = false,
                    ModRingInfo modRing = {}, bool dropHighlight = false) {
    norm = unit(norm);
    const CGFloat cx = NSMidX(r);
    const CGFloat maxRad = NSHeight(r) < 58 ? 13.0 : 17.0;
    const CGFloat radius = std::min(NSWidth(r) * 0.40, maxRad);
    const CGFloat cy = NSMinY(r) + radius + 3.0;
    const CGFloat startDeg = 135.0;
    const CGFloat sweepDeg = 270.0;
    const CGFloat valDeg = startDeg + norm * sweepDeg;

    auto arcPath = [&](CGFloat rad, CGFloat a0, CGFloat a1) {
        NSBezierPath* p = [NSBezierPath bezierPath];
        [p appendBezierPathWithArcWithCenter:NSMakePoint(cx, cy) radius:rad
                                  startAngle:a0 endAngle:a1 clockwise:NO];
        [p setLineCapStyle:NSLineCapStyleRound];
        return p;
    };

    // Modulation drop-target pulsing ring
    if (dropHighlight) {
        NSBezierPath* ring = [NSBezierPath bezierPathWithOvalInRect:box(cx - radius - 3.5, cy - radius - 3.5, (radius + 3.5) * 2, (radius + 3.5) * 2)];
        [accent(1, hover ? 0.95 : 0.45) setStroke];
        [ring setLineWidth:hover ? 2.2 : 1.3];
        [ring stroke];
    }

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

    // Outer live modulation arc (Vital / Serum signature!)
    if (modRing.active && !dimmed) {
        const CGFloat m0 = startDeg + unit(modRing.minVal) * sweepDeg;
        const CGFloat m1 = startDeg + unit(modRing.maxVal) * sweepDeg;
        if (m1 - m0 > 1.0) {
            NSBezierPath* mRange = arcPath(radius + 2.8, m0, m1);
            [accent(1, 0.52) setStroke];
            [mRange setLineWidth:1.8];
            [mRange stroke];
        }
        const CGFloat liveDeg = startDeg + unit(modRing.liveVal) * sweepDeg;
        const CGFloat lRad = liveDeg * M_PI / 180.0;
        const CGFloat lx = cx + std::cos(lRad) * (radius + 2.8);
        const CGFloat ly = cy + std::sin(lRad) * (radius + 2.8);
        NSBezierPath* dot = [NSBezierPath bezierPathWithOvalInRect:box(lx - 2.3, ly - 2.3, 4.6, 4.6)];
        [accent(0) setFill];
        [dot fill];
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
    const CGFloat textY = cy + radius + 2.5;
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
bool warpUsesSource(Warp w) {
    return w == Warp::FM || w == Warp::PD || w == Warp::AM || w == Warp::Ring;
}
const char* oscShortName(int idx) {
    constexpr const char* n[5]{"A", "B", "C", "NZ", "SB"};
    return n[std::clamp(idx, 0, 4)];
}
const char* filterModeLabel(const Filter& f) {
    switch (f.mode) {
        case FilterMode::Low: return f.stages >= 2 ? "LP 24" : "LP 12";
        case FilterMode::High: return f.stages >= 2 ? "HP 24" : "HP 12";
        case FilterMode::Band: return f.stages >= 2 ? "BP 24" : "BP 12";
        case FilterMode::Notch: return "Notch";
        case FilterMode::Peak: return "Peak";
        case FilterMode::Comb: return "Comb";
        case FilterMode::Ladder: return "Ladder 24";
        case FilterMode::Formant: return "Formant";
    }
    return "LP 12";
}
struct FilterSpec { const char* name; FilterMode mode; int stages; };
constexpr std::array<FilterSpec, 11> kFilterSpecs{{
    {"LP 12 (SVF)",       FilterMode::Low,     1},
    {"LP 24 (SVF)",       FilterMode::Low,     2},
    {"Ladder 24 (ZDF)",   FilterMode::Ladder,  2},
    {"HP 12 (SVF)",       FilterMode::High,    1},
    {"HP 24 (SVF)",       FilterMode::High,    2},
    {"BP 12 (SVF)",       FilterMode::Band,    1},
    {"BP 24 (SVF)",       FilterMode::Band,    2},
    {"Notch",             FilterMode::Notch,   1},
    {"Peak",              FilterMode::Peak,    1},
    {"Comb",              FilterMode::Comb,    1},
    {"Formant (A-E-I-O-U)", FilterMode::Formant, 1},
}};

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
const char* eqModeName(int m) {
    constexpr std::array<const char*, 3> names{"Shf", "Cut", "Pk"};
    return names[((m % 3) + 3) % 3];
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
std::string modDestName(const Mod& m, const Patch* p = nullptr) {
    auto oscLbl = [&](int i) -> std::string {
        constexpr const char* n[5]{"Osc A", "Osc B", "Osc C", "Noise", "Sub"};
        return n[std::clamp(i, 0, 4)];
    };
    auto fxLbl = [&](int i) -> std::string {
        if (p && i >= 0 && static_cast<size_t>(i) < p->effects.size())
            return "FX " + std::to_string(i + 1) + " (" + fxShort(p->effects[i]) + ")";
        return "FX " + std::to_string(i + 1);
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
        case ModTarget::FxWet: return fxLbl(m.index) + " Mix";
        case ModTarget::FxDrive: return fxLbl(m.index) + " Drive";
        case ModTarget::FxRate: return fxLbl(m.index) + " Rate";
        case ModTarget::FxFrequency: return fxLbl(m.index) + " Freq";
        case ModTarget::FxResonance: return fxLbl(m.index) + " Reso";
        case ModTarget::FxTime: return fxLbl(m.index) + " Time";
        case ModTarget::FxFeedback: return fxLbl(m.index) + " Fdbk";
        case ModTarget::FxGain: return fxLbl(m.index) + " Gain";
        case ModTarget::FxWidth: return fxLbl(m.index) + " Width";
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

// Delay musical beat divisions (in seconds at 120 BPM, where 1/4 = 0.5s)
constexpr std::array<float, 11> delayDivs{0.0625f, 0.125f, 0.1667f, 0.1875f, 0.25f, 0.3333f, 0.375f, 0.5f, 0.75f, 1.0f, 2.0f};
constexpr std::array<const char*, 11> delayDivLabels{"1/32", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2", "1/1"};
int nearestDelayDiv(float t) {
    int best = 6; float d = 1e9f;
    for (int i = 0; i < 11; ++i) {
        const float err = std::abs(std::log2(std::max(t, 1e-4f)) - std::log2(delayDivs[i]));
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
NSString* fmtVowel(float cut) {
    constexpr const char* v[5]{"A", "E", "I", "O", "U"};
    const int idx = std::clamp(static_cast<int>(std::lround(unit(cut) * 4.f)), 0, 4);
    return [NSString stringWithFormat:@"%s %d%%", v[idx], static_cast<int>(std::lround(unit(cut) * 100.f))];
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
    std::string key, name, category, author, formatTag, desc;
    std::filesystem::path path;
};

struct ButtonHit {
    NSRect rect;
    std::function<void()> onClick;
    std::function<void()> onRightClick;
    int modDragSource{}; // >0 means dragging >8px initiates mod assignment
};
struct DragHit {
    NSRect rect;
    float initialValue{};
    float resetValue{};
    bool horizontal{};
    ParamID vstParam{ParamCount};
    std::function<void(float)> onChange;
    bool hasModTarget{};
    ModTarget modTarget{};
    int modIndex{};
};

// Remap FX mod indices safely when reordering or removing FX slots
void remapFxModsSwap(Patch& p, size_t a, size_t b) {
    for (auto& m : p.mods) {
        if (m.target < ModTarget::FxWet) continue;
        if (static_cast<size_t>(m.index) == a) m.index = static_cast<int>(b);
        else if (static_cast<size_t>(m.index) == b) m.index = static_cast<int>(a);
    }
}
void remapFxModsErase(Patch& p, size_t removed) {
    p.mods.erase(std::remove_if(p.mods.begin(), p.mods.end(), [&](Mod& m) {
        if (m.target < ModTarget::FxWet) return false;
        if (static_cast<size_t>(m.index) == removed) return true;
        if (static_cast<size_t>(m.index) > removed) --m.index;
        return false;
    }), p.mods.end());
}

// Helper for block-based NSMenuItem callbacks
} // namespace

@interface ElexerumMenuTarget : NSObject
@property (nonatomic, copy) void (^handler)(void);
+ (NSMenuItem*)itemWithTitle:(NSString*)title checked:(BOOL)checked block:(void (^)(void))block;
@end

@implementation ElexerumMenuTarget
- (void)invoke:(id)sender { if (self.handler) self.handler(); }
+ (NSMenuItem*)itemWithTitle:(NSString*)title checked:(BOOL)checked block:(void (^)(void))block {
    ElexerumMenuTarget* t = [ElexerumMenuTarget new];
    t.handler = block;
    NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:@selector(invoke:) keyEquivalent:@""];
    item.target = t;
    item.representedObject = t; // retain target for lifetime of menu item
    if (checked) item.state = NSControlStateValueOn;
    return item;
}
@end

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
    std::set<int> _qwertyNotes;
    std::unordered_map<unichar, int> _qwertyKeyMap;
    int _qwertyOctave;
    int _tab;            // 0=OSC, 1=FX, 2=MATRIX, 3=PRESETS
    int _selFilter;      // 0 or 1
    int _selEnv;         // 0..3
    int _selLfo;         // 0..7
    bool _lfoBankHigh;   // false=LFO 1-4, true=LFO 5-8
    int _lfoGrid;        // 0=free, 4, 8, 16
    std::array<int, 3> _selWarp; // 0 or 1 per osc A/B/C
    std::array<bool, 3> _wt2D;   // 2D vs 3D wavetable toggle
    bool _spectrumMode;  // Header Oscilloscope vs FFT Spectrum Analyzer
    int _presetCat;      // 0=All, 1=Favorites, 2=Factory, 3=Bass, 4=Lead, 5=Pad, 6=Pluck, 7=Keys, 8=FX, 9=Folder
    int _presetScroll;
    int _matrixScroll;
    int _fxScroll;
    CGFloat _scrollAccum;
    std::string _searchQuery;
    bool _searchFocused;
    std::set<std::string> _favorites;
    // Undo / Redo & A/B compare
    std::vector<std::shared_ptr<const Patch>> _undoStack;
    std::vector<std::shared_ptr<const Patch>> _redoStack;
    bool _undoBatchActive;
    std::shared_ptr<const Patch> _slotB;
    bool _inSlotB;
    // Telemetry & Audio visualization
    float _meter;
    int _voices;
    Parameters _lastParams;
    std::array<float, 512> _scope;
    std::array<float, 32> _spectrum;
    FFTSetup _fftSetup;
    // Declarative hit testing & interactions
    std::vector<ButtonHit> _buttons;
    std::vector<DragHit> _drags;
    std::optional<DragHit> _activeDragHit;
    NSPoint _dragOrigin;
    float _dragStartVal;
    // Modulator drag-and-drop
    int _pendingModSource;
    int _modDragSource;
    NSPoint _modDragStart;
    std::function<void()> _pendingModClick;
    // Interactive canvas drags
    bool _drawingLfo;
    NSRect _lfoCanvasRect;
    int _lastLfoIdx;
    bool _draggingFilterXY;
    NSRect _filterGraphRect;
    int _draggingEnvCurve; // 0=none, 1=atk, 2=dec, 3=rel
    NSRect _envGraphRect;
    float _envCurveStart;
}
- (instancetype)initWithPlugin:(Plugin*)plugin;
- (void)refresh:(NSTimer*)timer;
- (void)loadURL:(NSURL*)url reusing:(std::shared_ptr<const Patch>)previous;
- (void)selectTab:(NSInteger)tab;
- (void)loadFactoryAt:(int)index;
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
        _qwertyOctave = 4; // C4
        _bankIndex = -1;
        _activeFactoryIndex = -1;
        _lastLfoIdx = -1;
        _scope.fill(0.f);
        _spectrum.fill(0.f);
        _selWarp = {0, 0, 0};
        _wt2D = {false, false, false};
        _fftSetup = vDSP_create_fftsetup(9, kFFTRadix2); // 512-point FFT
        [self loadFavorites];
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
    if (_fftSetup) { vDSP_destroy_fftsetup(_fftSetup); _fftSetup = nullptr; }
    if (_plugin) _plugin->release();
}

- (void)deactivateEditor
{
    [_timer invalidate];
    _timer = nil;
    if (_playing >= 0) { _plugin->preview(_playing, false); _playing = -1; }
    for (int n : _qwertyNotes) _plugin->preview(n, false);
    _qwertyNotes.clear();
    _qwertyKeyMap.clear();
    if (_activeDragHit && _activeDragHit->vstParam < ParamCount) {
        _plugin->endParam(_activeDragHit->vstParam);
    }
    _activeDragHit.reset();
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }

- (void)loadFavorites
{
    NSArray* arr = [[NSUserDefaults standardUserDefaults] stringArrayForKey:@"ElexerumFavorites"];
    _favorites.clear();
    for (NSString* s in arr) {
        if (s.UTF8String) _favorites.insert(s.UTF8String);
    }
}
- (void)saveFavorites
{
    NSMutableArray* arr = [NSMutableArray arrayWithCapacity:_favorites.size()];
    for (const auto& s : _favorites) [arr addObject:str(s)];
    [[NSUserDefaults standardUserDefaults] setObject:arr forKey:@"ElexerumFavorites"];
}

- (void)selectTab:(NSInteger)tab
{
    _tab = std::clamp(static_cast<int>(tab), 0, 3);
    if (_tab != 3) _searchFocused = false;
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

- (void)pushUndoSnapshot
{
    if (!_patch) return;
    _undoStack.push_back(_patch);
    if (_undoStack.size() > 32) _undoStack.erase(_undoStack.begin());
    _redoStack.clear();
}

- (void)syncMacrosFromPatch:(const std::shared_ptr<const Patch>&)prev to:(const std::shared_ptr<const Patch>&)next
{
    if (!prev || !next || prev->macros == next->macros) return;
    for (int m = 0; m < 8; ++m) {
        const ParamID pid = static_cast<ParamID>(Macro1 + m);
        _plugin->beginParam(pid);
        _plugin->editParam(pid, next->macros[m]);
        _plugin->endParam(pid);
    }
}

- (void)undoPatch
{
    if (_undoStack.empty()) return;
    auto old = _patch;
    _redoStack.push_back(_patch);
    auto prev = _undoStack.back();
    _undoStack.pop_back();
    _patch = prev;
    _plugin->updateLive(prev);
    [self syncMacrosFromPatch:old to:prev];
    _status = @"Undo";
    [self setNeedsDisplay:YES];
}

- (void)redoPatch
{
    if (_redoStack.empty()) return;
    auto old = _patch;
    _undoStack.push_back(_patch);
    auto next = _redoStack.back();
    _redoStack.pop_back();
    _patch = next;
    _plugin->updateLive(next);
    [self syncMacrosFromPatch:old to:next];
    _status = @"Redo";
    [self setNeedsDisplay:YES];
}

- (void)toggleAB
{
    if (!_slotB) {
        auto snap = std::make_shared<Patch>(*_patch);
        for (int m = 0; m < 8; ++m) snap->macros[m] = static_cast<float>(_plugin->getParamNormalized(Macro1 + m));
        _slotB = snap;
        _inSlotB = true;
        _status = @"Copied current patch to Slot B";
    } else {
        auto cur = std::make_shared<Patch>(*_patch);
        for (int m = 0; m < 8; ++m) cur->macros[m] = static_cast<float>(_plugin->getParamNormalized(Macro1 + m));
        auto next = _slotB;
        _patch = next;
        _slotB = cur;
        _inSlotB = !_inSlotB;
        _plugin->updateLive(_patch);
        [self syncMacrosFromPatch:cur to:next];
        _status = _inSlotB ? @"Switched to Slot B" : @"Switched to Slot A";
    }
    [self setNeedsDisplay:YES];
}

- (void)syncTrimParam:(ParamID)pid
{
    if (std::abs(_plugin->getParamNormalized(pid) - 0.5) > 1e-4) {
        _plugin->beginParam(pid);
        _plugin->editParam(pid, 0.5f);
        _plugin->endParam(pid);
    }
}

- (void)mutatePatch:(void (^)(Patch&))fn
{
    if (!_undoBatchActive) [self pushUndoSnapshot];
    auto next = std::make_shared<Patch>(*_patch);
    fn(*next);
    next->modified = true;
    _patch = next;
    _plugin->updateLive(next);
    [self setNeedsDisplay:YES];
}

- (void)updateSpectrumFromScope
{
    if (!_fftSetup) return;
    constexpr int N = 512;
    std::array<float, N> re{}, im{};
    for (int i = 0; i < N; ++i) {
        const float win = 0.5f - 0.5f * std::cos(2.f * elexerum::pi * i / (N - 1));
        re[i] = _scope[i] * win;
    }
    DSPSplitComplex split{re.data(), im.data()};
    vDSP_fft_zip(_fftSetup, &split, 1, 9, FFT_FORWARD);
    // Group 256 bins into 32 logarithmic bars
    for (int b = 0; b < 32; ++b) {
        const float f0 = std::pow(2.f, static_cast<float>(b) / 32.f * 8.f);
        const float f1 = std::pow(2.f, static_cast<float>(b + 1) / 32.f * 8.f);
        const int i0 = std::clamp(static_cast<int>(f0), 1, 255);
        const int i1 = std::clamp(static_cast<int>(std::ceil(f1)), i0 + 1, 256);
        float peakMag = 0.f;
        for (int k = i0; k < i1; ++k) {
            const float m = std::sqrt(re[k] * re[k] + im[k] * im[k]) / (N * 0.25f);
            peakMag = std::max(peakMag, m);
        }
        const float db = peakMag > 1e-6f ? 20.f * std::log10(peakMag) : -72.f;
        const float norm = unit((db + 60.f) / 60.f);
        _spectrum[b] = std::max(norm, _spectrum[b] * 0.78f);
    }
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
    // Keep animating free-running LFO playhead even when idle
    if (!dirty && _tab == 0 && _patch->lfos[std::clamp(_selLfo, 0, 7)].free) dirty = true;
    for (unsigned i = 0; i < ParamCount; ++i) {
        const float v = static_cast<float>(_plugin->getParamNormalized(i));
        if (std::abs(v - _lastParams[i]) > 1.e-5f) {
            _lastParams[i] = v;
            dirty = true;
        }
    }
    if (dirty) {
        _plugin->copyScope(_scope.data(), _scope.size());
        if (_spectrumMode) [self updateSpectrumFromScope];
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

// Compute live modulation ring bounds + current modulated position for any target knob
- (ModRingInfo)modRingFor:(ModTarget)target index:(int)idx base:(float)baseVal
{
    ModRingInfo info{};
    if (!_patch) return info;
    float minDelta = 0.f, maxDelta = 0.f, liveDelta = 0.f;
    float scale = 1.f;
    if (target == ModTarget::Pitch) scale = (idx == 3) ? 96.f : 24.f;
    else if (target == ModTarget::Tuning) scale = 24.f;
    else if (target == ModTarget::Pan || target == ModTarget::Warp1 || target == ModTarget::Warp2) scale = 2.f;
    else if (target == ModTarget::FxGain) scale = 1.5f;
    else if (target == ModTarget::FxWidth && idx >= 0 && static_cast<size_t>(idx) < _patch->effects.size() &&
             _patch->effects[idx].kind == FxKind::Width) scale = 2.f;
    for (const auto& m : _patch->mods) {
        if (m.target != target || m.index != idx || m.source <= 0) continue;
        info.active = true;
        const float amt = m.amount / scale;
        const float lo = m.bipolar ? -std::abs(amt) : std::min(0.f, amt);
        const float hi = m.bipolar ?  std::abs(amt) : std::max(0.f, amt);
        minDelta += lo;
        maxDelta += hi;
        const float src = _plugin->sourceTelemetry(m.source);
        const float fade = (m.source >= 6 && m.source < 16) ? _plugin->lfoFadeTelemetry(m.source - 6) : 1.f;
        float aux = m.aux > 0 ? _plugin->sourceTelemetry(m.aux) : 1.f;
        if (m.aux >= 6 && m.aux < 16) aux *= _plugin->lfoFadeTelemetry(m.aux - 6);
        liveDelta += (m.bipolar ? 2.f * src - 1.f : src) * fade * amt * aux;
    }
    if (info.active) {
        info.minVal = unit(baseVal + minDelta);
        info.maxVal = unit(baseVal + maxDelta);
        info.liveVal = unit(baseVal + liveDelta);
    }
    return info;
}

// Build combined filtered preset browser list (with Favorites & Search!)
- (std::vector<BrowserItem>)browserItems
{
    std::vector<BrowserItem> list;
    // 0=All, 1=Favorites, 2=Factory, 3=Bass, 4=Lead, 5=Pad, 6=Pluck, 7=Keys, 8=Brass, 9=Strings, 10=FX, 11=Folder
    constexpr const char* catNames[]{"All", "Fav", "Factory", "Bass", "Lead", "Pad", "Pluck", "Keys", "Brass", "Strings", "FX", "Folder"};
    const std::string wantCat = catNames[std::clamp(_presetCat, 0, 11)];
    auto lower = [](const std::string& s) {
        std::string r = s;
        std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return std::tolower(c); });
        return r;
    };
    const std::string q = lower(_searchQuery);
    auto matches = [&](const BrowserItem& item) {
        if (_presetCat == 1 && _favorites.find(item.key) == _favorites.end()) return false;
        if (q.empty()) return true;
        return lower(item.name).find(q) != std::string::npos ||
               lower(item.category).find(q) != std::string::npos ||
               lower(item.desc).find(q) != std::string::npos ||
               lower(item.formatTag).find(q) != std::string::npos;
    };

    if (_presetCat != 11) {
        const int n = factoryPresetCount();
        for (int i = 0; i < n; ++i) {
            const auto& m = factoryPresetMeta(i);
            if (_presetCat >= 3 && _presetCat <= 10 && m.category != wantCat) continue;
            BrowserItem item{true, i, "factory:" + m.name, m.name, m.category, m.author, "FACTORY", m.description, {}};
            if (matches(item)) list.push_back(std::move(item));
        }
    }
    if (_presetCat == 0 || _presetCat == 1 || _presetCat == 11) {
        for (NSURL* u in _bank) {
            auto path = filePath(u);
            NSString* ext = u.pathExtension.lowercaseString;
            std::string tag = [ext isEqualToString:@"fxp"] ? "SERUM 1" :
                              [ext isEqualToString:@"elxp"] ? "ELXP" : "SERUM 2";
            BrowserItem item{false, -1, "file:" + path.string(), path.stem().string(), "Folder", "External", tag, path.parent_path().filename().string(), path};
            if (matches(item)) list.push_back(std::move(item));
        }
    }
    return list;
}

- (void)loadFactoryAt:(int)index
{
    if (index < 0 || index >= factoryPresetCount()) return;
    [self pushUndoSnapshot];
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
// POPUP MENUS (Wavetable, Warp, Filter, Matrix Source/Dest/Aux, Knob Mod)
// =========================================================================

- (void)showMenu:(NSMenu*)menu at:(NSPoint)pt
{
    [menu popUpMenuPositioningItem:nil atLocation:pt inView:self];
}

- (void)showWavetableMenuForOsc:(int)i at:(NSRect)r
{
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Wavetable"];
    std::vector<std::string> cats;
    for (int k = 0; k < builtinTableCount; ++k) {
        std::string c(builtinTableInfo(k).category);
        if (std::find(cats.begin(), cats.end(), c) == cats.end()) cats.push_back(std::move(c));
    }
    for (const auto& cat : cats) {
        NSMenuItem* subItem = [[NSMenuItem alloc] initWithTitle:str(cat) action:nil keyEquivalent:@""];
        NSMenu* sub = [[NSMenu alloc] initWithTitle:subItem.title];
        for (int k = 0; k < builtinTableCount; ++k) {
            const auto& info = builtinTableInfo(k);
            if (cat != info.category) continue;
            const bool cur = _patch->osc[i].builtinTableIndex == k;
            [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithUTF8String:info.name] checked:cur block:^{
                [self mutatePatch:^(Patch& p) {
                    auto& o = p.osc[i];
                    o.kind = OscKind::Table;
                    o.builtinTableIndex = k;
                    o.table = builtinTable(k);
                    o.sample.reset();
                    o.regions.clear();
                    o.label = builtinTableInfo(k).name;
                    o.enabled = true;
                }];
            }]];
        }
        subItem.submenu = sub;
        [menu addItem:subItem];
    }
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:[ElexerumMenuTarget itemWithTitle:@"Load Custom .wav Wavetable…" checked:NO block:^{
        [self loadCustomWavetableForOsc:i];
    }]];
    [self showMenu:menu at:NSMakePoint(NSMinX(r), NSMaxY(r) + 2)];
}

- (void)loadCustomWavetableForOsc:(int)i
{
    NSOpenPanel* dialog = [NSOpenPanel openPanel];
    dialog.canChooseFiles = YES;
    dialog.canChooseDirectories = NO;
    dialog.allowsMultipleSelection = NO;
    NSMutableArray<UTType*>* types = [NSMutableArray array];
    for (NSString* ext in @[@"wav", @"aiff", @"aif", @"flac"]) {
        if (UTType* t = [UTType typeWithFilenameExtension:ext]) [types addObject:t];
    }
    if (types.count > 0) dialog.allowedContentTypes = types;
    dialog.prompt = @"Load Wavetable";
    [dialog beginWithCompletionHandler:^(NSModalResponse result) {
        if (result != NSModalResponseOK || !dialog.URL) return;
        const auto path = filePath(dialog.URL);
        try {
            auto table = loadWavetableFile(path);
            if (!table) {
                self->_status = @"Could not decode wavetable audio";
                [self setNeedsDisplay:YES];
                return;
            }
            const std::string stem = path.stem().string();
            [self mutatePatch:^(Patch& p) {
                auto& o = p.osc[i];
                o.kind = OscKind::Table;
                o.builtinTableIndex = -1;
                o.table = table;
                o.sample.reset();
                o.regions.clear();
                o.label = stem;
                o.enabled = true;
            }];
            self->_status = [NSString stringWithFormat:@"Loaded wavetable %@ (%d frames)", str(stem), table->frames];
            [self setNeedsDisplay:YES];
        } catch (const std::exception& e) {
            self->_status = [NSString stringWithFormat:@"Wavetable load failed · %s", e.what()];
            [self setNeedsDisplay:YES];
        }
    }];
}

- (void)showWarpMenuForOsc:(int)i slot:(int)ws at:(NSRect)r
{
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Warp Mode"];
    const auto cur = _patch->osc[i].warps[ws];
    auto addWarp = [&](Warp w) {
        [menu addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithUTF8String:warpName(w)]
                                                checked:(cur.mode == w) block:^{
            [self mutatePatch:^(Patch& p) {
                auto& slot = p.osc[i].warps[ws];
                slot.mode = w;
                if (w != Warp::Off && std::abs(slot.amount) < 0.01f) slot.amount = 0.35f;
            }];
        }]];
    };
    addWarp(Warp::Off);
    [menu addItem:[NSMenuItem separatorItem]];
    for (Warp w : {Warp::Sync, Warp::BendUp, Warp::BendDown, Warp::BendBoth, Warp::Pulse,
                   Warp::Asym, Warp::Mirror, Warp::Quantize, Warp::EvenOdd, Warp::Lowpass,
                   Warp::Tube, Warp::Fold}) {
        addWarp(w);
    }
    [menu addItem:[NSMenuItem separatorItem]];
    constexpr const char* srcNames[5]{"Osc A", "Osc B", "Osc C", "Noise", "Sub"};
    for (Warp w : {Warp::FM, Warp::PD, Warp::AM, Warp::Ring}) {
        NSMenuItem* subItem = [[NSMenuItem alloc] initWithTitle:[NSString stringWithFormat:@"%s (from…)", warpName(w)] action:nil keyEquivalent:@""];
        NSMenu* sub = [[NSMenu alloc] initWithTitle:subItem.title];
        for (int s = 0; s < 5; ++s) {
            if (s == i) continue;
            const bool isCur = (cur.mode == w && cur.source == s);
            [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithUTF8String:srcNames[s]] checked:isCur block:^{
                [self mutatePatch:^(Patch& p) {
                    auto& slot = p.osc[i].warps[ws];
                    slot.mode = w;
                    slot.source = s;
                    if (std::abs(slot.amount) < 0.01f) slot.amount = 0.35f;
                }];
            }]];
        }
        subItem.submenu = sub;
        [menu addItem:subItem];
    }
    [self showMenu:menu at:NSMakePoint(NSMinX(r), NSMaxY(r) + 2)];
}

- (void)showFilterMenuFor:(const Filter&)cur at:(NSRect)r onSelect:(void (^)(FilterMode, int))cb
{
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Filter Mode"];
    for (const auto& sp : kFilterSpecs) {
        const bool match = (cur.mode == sp.mode &&
            (sp.mode == FilterMode::Notch || sp.mode == FilterMode::Peak ||
             sp.mode == FilterMode::Comb || sp.mode == FilterMode::Ladder ||
             sp.mode == FilterMode::Formant || cur.stages == sp.stages));
        [menu addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithUTF8String:sp.name] checked:match block:^{
            cb(sp.mode, sp.stages);
        }]];
    }
    [self showMenu:menu at:NSMakePoint(NSMinX(r), NSMaxY(r) + 2)];
}

- (NSMenu*)buildSourceMenuCurrent:(int)cur includeNone:(bool)incNone onPick:(void (^)(int))cb
{
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Source"];
    if (incNone) {
        [menu addItem:[ElexerumMenuTarget itemWithTitle:@"None" checked:(cur == 0) block:^{ cb(0); }]];
        [menu addItem:[NSMenuItem separatorItem]];
    }
    auto addGroup = [&](NSString* title, std::initializer_list<int> ids) {
        NSMenuItem* si = [[NSMenuItem alloc] initWithTitle:title action:nil keyEquivalent:@""];
        NSMenu* sub = [[NSMenu alloc] initWithTitle:title];
        for (int id : ids) {
            std::string nm = modSourceName(id);
            if (id >= 25 && id <= 32 && !_patch->macroNames[id - 25].empty())
                nm += " (" + _patch->macroNames[id - 25] + ")";
            [sub addItem:[ElexerumMenuTarget itemWithTitle:str(nm) checked:(cur == id) block:^{ cb(id); }]];
        }
        si.submenu = sub;
        [menu addItem:si];
    };
    addGroup(@"LFOs", {6, 7, 8, 9, 10, 11, 12, 13});
    addGroup(@"Envelopes", {2, 3, 4, 5});
    addGroup(@"Macros", {25, 26, 27, 28, 29, 30, 31, 32});
    addGroup(@"MIDI / Voice", {16, 17, 1, 33, 18, 19, 37, 21, 22, 20, 38});
    return menu;
}

- (void)showDestMenuForMod:(size_t)idx at:(NSRect)r
{
    if (idx >= _patch->mods.size()) return;
    const auto cur = _patch->mods[idx];
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Destination"];
    auto pick = [self, idx](ModTarget t, int targetIdx) {
        [self mutatePatch:^(Patch& p) {
            if (idx >= p.mods.size()) return;
            const bool wasPitch = p.mods[idx].target == ModTarget::Pitch || p.mods[idx].target == ModTarget::Tuning;
            const bool nowPitch = t == ModTarget::Pitch || t == ModTarget::Tuning;
            if (wasPitch && !nowPitch) p.mods[idx].amount = std::clamp(p.mods[idx].amount / 24.f, -1.f, 1.f);
            if (!wasPitch && nowPitch) p.mods[idx].amount = std::clamp(p.mods[idx].amount * 12.f, -24.f, 24.f);
            p.mods[idx].target = t;
            p.mods[idx].index = targetIdx;
        }];
    };
    auto addSub = [&](NSString* title, auto&& populate) {
        NSMenuItem* si = [[NSMenuItem alloc] initWithTitle:title action:nil keyEquivalent:@""];
        NSMenu* sub = [[NSMenu alloc] initWithTitle:title];
        populate(sub);
        si.submenu = sub;
        [menu addItem:si];
    };
    constexpr const char* oscTitles[5]{"Osc A", "Osc B", "Osc C", "Noise", "Sub"};
    for (int oi = 0; oi < 5; ++oi) {
        addSub([NSString stringWithUTF8String:oscTitles[oi]], [&](NSMenu* sub) {
            auto add = [&](const char* lbl, ModTarget t) {
                [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithUTF8String:lbl]
                                                       checked:(cur.target == t && cur.index == oi) block:^{ pick(t, oi); }]];
            };
            add("Level", ModTarget::Level);
            add("Pan", ModTarget::Pan);
            add("Pitch", ModTarget::Pitch);
            if (oi < 3) {
                add("WT Position", ModTarget::Position);
                add("Warp 1", ModTarget::Warp1);
                add("Warp 2", ModTarget::Warp2);
                add("Detune", ModTarget::Detune);
                add("Unison Width", ModTarget::Width);
            }
        });
    }
    for (int fi = 0; fi < 2; ++fi) {
        addSub([NSString stringWithFormat:@"Filter %d", fi + 1], [&](NSMenu* sub) {
            auto add = [&](const char* lbl, ModTarget t) {
                [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithUTF8String:lbl]
                                                       checked:(cur.target == t && cur.index == fi) block:^{ pick(t, fi); }]];
            };
            add("Cutoff", ModTarget::Cutoff);
            add("Resonance", ModTarget::Resonance);
            add("Drive", ModTarget::Drive);
            add("Mix", ModTarget::FilterMix);
        });
    }
    addSub(@"Envelopes & LFOs", [&](NSMenu* sub) {
        for (int e = 0; e < 4; ++e) {
            [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithFormat:@"Env %d Attack", e + 1]
                                                   checked:(cur.target == ModTarget::Attack && cur.index == e) block:^{ pick(ModTarget::Attack, e); }]];
            [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithFormat:@"Env %d Decay", e + 1]
                                                   checked:(cur.target == ModTarget::Decay && cur.index == e) block:^{ pick(ModTarget::Decay, e); }]];
            [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithFormat:@"Env %d Sustain", e + 1]
                                                   checked:(cur.target == ModTarget::Sustain && cur.index == e) block:^{ pick(ModTarget::Sustain, e); }]];
            [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithFormat:@"Env %d Release", e + 1]
                                                   checked:(cur.target == ModTarget::Release && cur.index == e) block:^{ pick(ModTarget::Release, e); }]];
        }
        [sub addItem:[NSMenuItem separatorItem]];
        for (int l = 0; l < 8; ++l) {
            [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithFormat:@"LFO %d Rate", l + 1]
                                                   checked:(cur.target == ModTarget::LfoRate && cur.index == l) block:^{ pick(ModTarget::LfoRate, l); }]];
        }
    });
    addSub(@"Global", [&](NSMenu* sub) {
        [sub addItem:[ElexerumMenuTarget itemWithTitle:@"Voice Amp" checked:(cur.target == ModTarget::Amp) block:^{ pick(ModTarget::Amp, 0); }]];
        [sub addItem:[ElexerumMenuTarget itemWithTitle:@"Master Tuning" checked:(cur.target == ModTarget::Tuning) block:^{ pick(ModTarget::Tuning, 0); }]];
        [sub addItem:[ElexerumMenuTarget itemWithTitle:@"Master Volume" checked:(cur.target == ModTarget::Master) block:^{ pick(ModTarget::Master, 0); }]];
    });
    if (!_patch->effects.empty()) {
        [menu addItem:[NSMenuItem separatorItem]];
        for (size_t fi = 0; fi < _patch->effects.size(); ++fi) {
            const auto& fx = _patch->effects[fi];
            NSString* t = [NSString stringWithFormat:@"FX %zu · %s", fi + 1, fxTitle(fx)];
            addSub(t, [&](NSMenu* sub) {
                auto add = [&](const char* lbl, ModTarget mt) {
                    [sub addItem:[ElexerumMenuTarget itemWithTitle:[NSString stringWithUTF8String:lbl]
                                                           checked:(cur.target == mt && cur.index == static_cast<int>(fi))
                                                             block:^{ pick(mt, static_cast<int>(fi)); }]];
                };
                add("Mix (Wet)", ModTarget::FxWet);
                if (fx.kind == FxKind::Distortion || fx.kind == FxKind::Filter) add("Drive", ModTarget::FxDrive);
                if (fx.kind == FxKind::Chorus || fx.kind == FxKind::Flanger || fx.kind == FxKind::Phaser || fx.kind == FxKind::Shift) add("Rate", ModTarget::FxRate);
                if (fx.kind == FxKind::Filter || fx.kind == FxKind::Phaser || fx.kind == FxKind::EQ || fx.kind == FxKind::Compressor) add("Frequency / Thresh", ModTarget::FxFrequency);
                if (fx.kind == FxKind::Filter || fx.kind == FxKind::EQ) add("Resonance / Q", ModTarget::FxResonance);
                if (fx.kind == FxKind::Delay || fx.kind == FxKind::Reverb) add("Time / Decay", ModTarget::FxTime);
                if (fx.kind == FxKind::Delay || fx.kind == FxKind::Chorus || fx.kind == FxKind::Flanger || fx.kind == FxKind::Phaser) add("Feedback", ModTarget::FxFeedback);
                if (fx.kind == FxKind::Compressor || fx.kind == FxKind::EQ || fx.kind == FxKind::Width) add("Gain", ModTarget::FxGain);
                if (fx.kind == FxKind::Reverb || fx.kind == FxKind::Width) add("Width", ModTarget::FxWidth);
            });
        }
    }
    [self showMenu:menu at:NSMakePoint(NSMinX(r), NSMaxY(r) + 2)];
}

- (void)showKnobContextMenu:(const DragHit&)d at:(NSPoint)pt
{
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Knob"];
    auto onChange = d.onChange;
    const float resetVal = d.resetValue;
    const ParamID vst = d.vstParam;
    [menu addItem:[ElexerumMenuTarget itemWithTitle:@"Reset to Default" checked:NO block:^{
        if (vst < ParamCount) self->_plugin->beginParam(vst);
        if (onChange) onChange(resetVal);
        if (vst < ParamCount) self->_plugin->endParam(vst);
    }]];
    if (d.hasModTarget) {
        [menu addItem:[NSMenuItem separatorItem]];
        const ModTarget mt = d.modTarget;
        const int mi = d.modIndex;
        NSMenuItem* modItem = [[NSMenuItem alloc] initWithTitle:@"Modulate with…" action:nil keyEquivalent:@""];
        modItem.submenu = [self buildSourceMenuCurrent:0 includeNone:false onPick:^(int src) {
            [self assignModSource:src toTarget:mt index:mi];
        }];
        [menu addItem:modItem];
        bool hasAny = false;
        for (size_t k = 0; k < _patch->mods.size(); ++k) {
            const auto& m = _patch->mods[k];
            if (m.target != mt || m.index != mi) continue;
            if (!hasAny) { [menu addItem:[NSMenuItem separatorItem]]; hasAny = true; }
            NSString* rmTitle = [NSString stringWithFormat:@"Remove: %@ (%+.0f%%)",
                str(modSourceName(m.source)), m.amount * 100.f];
            [menu addItem:[ElexerumMenuTarget itemWithTitle:rmTitle checked:NO block:^{
                [self mutatePatch:^(Patch& p) {
                    if (k < p.mods.size() && p.mods[k].target == mt && p.mods[k].index == mi)
                        p.mods.erase(p.mods.begin() + static_cast<std::ptrdiff_t>(k));
                }];
            }]];
        }
        if (hasAny) {
            [menu addItem:[ElexerumMenuTarget itemWithTitle:@"Clear All Modulations" checked:NO block:^{
                [self mutatePatch:^(Patch& p) {
                    p.mods.erase(std::remove_if(p.mods.begin(), p.mods.end(), [&](const Mod& m) {
                        return m.target == mt && m.index == mi;
                    }), p.mods.end());
                }];
            }]];
        }
    }
    [self showMenu:menu at:pt];
}

- (void)assignModSource:(int)src toTarget:(ModTarget)mt index:(int)mi
{
    if (src <= 0) return;
    [self mutatePatch:^(Patch& p) {
        if (p.mods.size() >= 64) return;
        const float defAmt = (mt == ModTarget::Pitch || mt == ModTarget::Tuning) ? 12.f : 0.35f;
        p.mods.push_back({src, 0, mi, mt, defAmt, false});
    }];
    Mod tmp{src, 0, mi, mt, 0.35f, false};
    _status = [NSString stringWithFormat:@"Assigned %@ → %@", str(modSourceName(src)), str(modDestName(tmp, _patch.get()))];
    [self setNeedsDisplay:YES];
}

// =========================================================================
// DRAWING HELPERS
// =========================================================================

- (void)addButton:(NSRect)r action:(std::function<void()>)fn
{
    _buttons.push_back({r, std::move(fn), nullptr, 0});
}

- (void)addModSourceButton:(NSRect)r source:(int)src action:(std::function<void()>)fn
{
    _buttons.push_back({r, std::move(fn), nullptr, src});
}

- (void)knob:(NSRect)r val:(float)v def:(float)def col:(NSColor*)col title:(NSString*)title
     readout:(NSString*)readout bipolar:(bool)bipolar dimmed:(bool)dimmed
    vstParam:(ParamID)vst onChange:(std::function<void(float)>)fn
{
    const bool hover = NSPointInRect(_mouse, r);
    drawRotaryKnob(r, v, col, title, readout, bipolar, hover, dimmed, {}, false);
    _drags.push_back({r, v, def, false, vst, std::move(fn), false, ModTarget::Level, 0});
}

- (void)modKnob:(NSRect)r val:(float)v def:(float)def col:(NSColor*)col title:(NSString*)title
        readout:(NSString*)readout bipolar:(bool)bipolar dimmed:(bool)dimmed
      modTarget:(ModTarget)mt modIndex:(int)mi onChange:(std::function<void(float)>)fn
{
    const bool hover = NSPointInRect(_mouse, r);
    const auto ring = [self modRingFor:mt index:mi base:v];
    drawRotaryKnob(r, v, col, title, readout, bipolar, hover, dimmed, ring, _modDragSource > 0);
    _drags.push_back({r, v, def, false, ParamCount, std::move(fn), true, mt, mi});
}

// 3D / 2D Wavetable Visualizer
- (void)drawWavetable3D:(const Osc&)o rect:(NSRect)r index:(int)i
{
    panel(r, 0x0E1311, 0x2B3831, 7);
    const CGFloat padX = 8, padY = 8;
    const CGFloat iw = NSWidth(r) - padX * 2;
    const CGFloat ih = NSHeight(r) - padY * 2;
    const CGFloat midY = NSMidY(r);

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
        const bool is3D = !_wt2D[i] && frames > 1;
        const int slices = is3D ? 7 : 1;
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

        const float activeFrame = posNorm * static_cast<float>(frames - 1);
        auto* fg = [NSBezierPath bezierPath];
        auto* fillP = [NSBezierPath bezierPath];
        constexpr int pts = 140;
        const CGFloat fgBaseY = midY + (slices > 1 ? 8.0 : 0.0);
        const CGFloat fgAmp = ih * (slices > 1 ? 0.30 : 0.37);
        for (int k = 0; k < pts; ++k) {
            float ph = static_cast<float>(k) / (pts - 1);
            for (int w = 0; w < 2; ++w) {
                const auto& ws = o.warps[w];
                const float wa = std::clamp(ws.amount, -1.f, 1.f);
                if (std::abs(wa) <= 0.001f) continue;
                switch (ws.mode) {
                    case Warp::Sync: ph = wrap(ph * (1.f + 5.f * std::abs(wa))); break;
                    case Warp::BendUp: ph = mix(ph, ph * ph, std::abs(wa)); break;
                    case Warp::BendDown: ph = mix(ph, 1.f - (1.f - ph) * (1.f - ph), std::abs(wa)); break;
                    case Warp::BendBoth: ph = wrap(ph + wa * 0.15f * std::sin(2.f * elexerum::pi * ph)); break;
                    case Warp::Pulse: {
                        const float m = std::clamp(0.5f + 0.45f * wa, 0.04f, 0.96f);
                        ph = ph < m ? ph * 0.5f / m : 0.5f + (ph - m) * 0.5f / (1.f - m);
                        break;
                    }
                    case Warp::Asym: ph = mix(ph, wrap(ph + ph * (1.f - ph)), wa); break;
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
            for (int w = 0; w < 2; ++w) {
                const auto& ws = o.warps[w];
                const float wa = std::abs(std::clamp(ws.amount, -1.f, 1.f));
                if (wa <= 0.001f) continue;
                if (ws.mode == Warp::Tube) yVal = mix(yVal, std::tanh(yVal * (1.f + 9.f * wa)), wa);
                else if (ws.mode == Warp::Fold) yVal = mix(yVal, std::sin(yVal * (1.f + 7.f * wa)), wa);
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

        if (frames > 1) {
            // 2D/3D toggle badge
            NSRect modeB = box(NSMinX(r) + 4, NSMinY(r) + 4, 24, 14);
            drawPill(_wt2D[i] ? @"2D" : @"3D", modeB, !self->_wt2D[i], NSPointInRect(_mouse, modeB), accent(i), 7.5);
            [self addButton:modeB action:[self, i] { self->_wt2D[i] = !self->_wt2D[i]; [self setNeedsDisplay:YES]; }];

            const int fIdx = static_cast<int>(std::lround(activeFrame)) + 1;
            label([NSString stringWithFormat:@"%d/%d", fIdx, frames],
                  box(NSMaxX(r) - 48, NSMinY(r) + 4, 42, 12), 8.5,
                  rgb(0x7F9085), NSFontWeightMedium, NSTextAlignmentRight, true);
        }
        _drags.push_back({r, posNorm, 0.f, false, ParamCount, [self, i](float v) {
            [self syncTrimParam:static_cast<ParamID>(PositionA + i)];
            [self mutatePatch:^(Patch& p) { p.osc[i].position = unit(v); }];
        }, true, ModTarget::Position, i});
    } else {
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

// Live Filter Magnitude Frequency Response Plot (draggable X=Cut, Y=Reso!)
- (void)drawFilterResponse:(const Filter&)f cutEff:(float)cutEff resoEff:(float)resoEff rect:(NSRect)r
{
    _filterGraphRect = r;
    panel(r, 0x0E1311, NSPointInRect(_mouse, r) ? 0x455B4E : 0x2B3831, 6);
    const CGFloat pad = 6;
    const CGFloat iw = NSWidth(r) - pad * 2;
    const CGFloat ih = NSHeight(r) - pad * 2;
    const CGFloat baseY = NSMinY(r) + pad + ih * 0.56;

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
        const float hz = 20.f * std::pow(1000.f, xn);
        const float w = hz / std::max(fc, 10.f);
        const float w2 = w * w;
        const float denom = std::sqrt((1.f - w2) * (1.f - w2) + (w / q) * (w / q));
        float mag = 1.f;
        switch (f.mode) {
            case FilterMode::Low: mag = 1.f / std::max(denom, 0.05f); break;
            case FilterMode::Ladder: {
                const float lp4 = 1.f / std::pow(1.f + w2, 2.f);
                const float resPeak = 3.2f * resoEff * resoEff * std::exp(-12.f * (w - 1.f) * (w - 1.f));
                mag = lp4 + resPeak;
                break;
            }
            case FilterMode::High: mag = w2 / std::max(denom, 0.05f); break;
            case FilterMode::Band: mag = (w / q) / std::max(denom, 0.05f); break;
            case FilterMode::Notch: mag = std::abs(1.f - w2) / std::max(denom, 0.05f); break;
            case FilterMode::Peak: mag = 1.f + 0.85f * (w / q) / std::max(denom, 0.05f); break;
            case FilterMode::Comb: {
                const float c = std::cos(2.f * elexerum::pi * hz / std::max(fc, 20.f));
                mag = 0.7f / std::max(0.18f, 1.f - 0.82f * resoEff * c);
                break;
            }
            case FilterMode::Formant: {
                constexpr float f1v[5]{730.f, 530.f, 270.f, 570.f, 300.f};
                constexpr float f2v[5]{1090.f, 1840.f, 2290.f, 840.f, 870.f};
                const float seg = cutEff * 4.f;
                const int k = std::clamp(static_cast<int>(seg), 0, 3);
                const float t = seg - k;
                const float p1 = mix(f1v[k], f1v[k + 1], t);
                const float p2 = mix(f2v[k], f2v[k + 1], t);
                const float fq = 2.5f + 9.f * resoEff;
                auto bp = [&](float f0) {
                    const float r0 = hz / f0;
                    return (r0 / fq) / std::max(0.05f, std::sqrt((1.f - r0 * r0) * (1.f - r0 * r0) + (r0 / fq) * (r0 / fq)));
                };
                mag = 0.15f + 1.5f * bp(p1) + 1.2f * bp(p2);
                break;
            }
        }
        if (stages == 2 && f.mode != FilterMode::Comb && f.mode != FilterMode::Ladder && f.mode != FilterMode::Formant)
            mag = std::pow(mag, 1.55f);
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

    NSColor* col = f.enabled ? accent(_selFilter == 0 ? 1 : 2) : rgb(0x5B6B62);
    [[col colorWithAlphaComponent:0.15] setFill];
    [fillP fill];
    [col setStroke];
    [curve setLineWidth:1.75];
    [curve stroke];

    // Interactive XY handle dot
    const CGFloat hx = NSMinX(r) + pad + cutEff * iw;
    const CGFloat hy = NSMaxY(r) - pad - resoEff * ih;
    NSBezierPath* dot = [NSBezierPath bezierPathWithOvalInRect:box(hx - 3.2, hy - 3.2, 6.4, 6.4)];
    [col setFill]; [dot fill];
}

// =========================================================================
// HEADER + TABS + UNDO/REDO + A/B + SCOPE/SPECTRUM
// =========================================================================

- (void)drawHeader
{
    [rgb(0x131916) setFill];
    NSRectFill(box(0, 0, W, 64));
    stroke({0, 64}, {W, 64}, rgb(0x2A362F), 1.0);

    // Brand mark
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

    label(@"ELEXERUM", box(46, 15, 118, 24), 18, rgb(0xEFF6ED), NSFontWeightBold, NSTextAlignmentLeft, false);
    label(@"WAVETABLE SYNTH", box(47, 39, 116, 12), 8.2, rgb(0x7E9084), NSFontWeightSemibold, NSTextAlignmentLeft, true);

    // 4 Main Tabs
    constexpr std::array<const char*, 4> tabNames{"OSC", "FX", "MATRIX", "PRESETS"};
    constexpr CGFloat tabX[4]{166, 218, 260, 322};
    constexpr CGFloat tabW[4]{48, 38, 58, 64};
    for (int t = 0; t < 4; ++t) {
        NSRect tr = box(tabX[t], 16, tabW[t], 32);
        drawPill([NSString stringWithUTF8String:tabNames[t]], tr, _tab == t, NSPointInRect(_mouse, tr), accent(0), 10.0);
        [self addButton:tr action:[self, t] { [self selectTab:t]; }];
    }

    // Undo / Redo / A-B Compare
    NSRect undoR = box(394, 18, 22, 28);
    NSRect redoR = box(418, 18, 22, 28);
    NSRect abR   = box(444, 18, 30, 28);
    drawPill(@"↩", undoR, !_undoStack.empty(), NSPointInRect(_mouse, undoR), accent(0), 11);
    drawPill(@"↪", redoR, !_redoStack.empty(), NSPointInRect(_mouse, redoR), accent(0), 11);
    drawPill(_inSlotB ? @"B" : @"A|B", abR, _slotB != nullptr, NSPointInRect(_mouse, abR), accent(1), 9.0);
    [self addButton:undoR action:[self] { [self undoPatch]; }];
    [self addButton:redoR action:[self] { [self redoPatch]; }];
    _buttons.push_back({abR,
        [self] { [self toggleAB]; },
        [self] {
            self->_slotB = std::make_shared<Patch>(*self->_patch);
            self->_status = @"Copied current patch to compare slot";
            [self setNeedsDisplay:YES];
        }, 0});

    // Preset selector bar
    NSRect prevR = box(480, 16, 22, 32);
    NSRect dispR = box(505, 12, 204, 40);
    NSRect nextR = box(712, 16, 22, 32);
    NSRect openR = box(739, 16, 44, 32);
    NSRect saveR = box(787, 16, 44, 32);

    drawSolidButton(@"‹", prevR, false, NSPointInRect(_mouse, prevR), 15);
    [self addButton:prevR action:[self] { [self stepPreset:-1]; }];

    const bool dispHover = NSPointInRect(_mouse, dispR);
    panel(dispR, dispHover ? 0x161E1A : 0x0E1310, dispHover ? 0x4E6356 : 0x2F3C34, 7);
    NSString* badge = _patch->format == 1 ? @"SERUM 1 · FXP" :
                      _patch->format == 2 ? @"SERUM 2 · PRESET" :
                      _patch->format == 3 ? [NSString stringWithFormat:@"ELEXERUM · %@", str(_patch->category).uppercaseString]
                                          : @"INIT PATCH";
    label(badge, box(NSMinX(dispR) + 9, NSMinY(dispR) + 4, NSWidth(dispR) - 18, 12), 8.2,
          accent(_patch->format == 2 ? 1 : 0), NSFontWeightBold, NSTextAlignmentLeft, true);
    NSString* pname = _patch->modified ? [str(_patch->name) stringByAppendingString:@" *"] : str(_patch->name);
    label(pname, box(NSMinX(dispR) + 9, NSMinY(dispR) + 16, NSWidth(dispR) - 18, 20), 13.5,
          rgb(0xF2F7F0), NSFontWeightSemibold, NSTextAlignmentLeft, false);
    [self addButton:dispR action:[self] { [self selectTab:_tab == 3 ? 0 : 3]; }];

    drawSolidButton(@"›", nextR, false, NSPointInRect(_mouse, nextR), 15);
    [self addButton:nextR action:[self] { [self stepPreset:1]; }];

    drawSolidButton(@"Open", openR, true, NSPointInRect(_mouse, openR), 10.0);
    [self addButton:openR action:[self] { [self openPreset]; }];

    drawSolidButton(@"Save", saveR, false, NSPointInRect(_mouse, saveR), 10.0);
    [self addButton:saveR action:[self] { [self savePreset]; }];

    // Live Oscilloscope <-> FFT Spectrum Analyzer (click to toggle!)
    NSRect scopeR = box(839, 13, 117, 38);
    panel(scopeR, 0x0B0F0D, NSPointInRect(_mouse, scopeR) ? 0x455A4D : 0x2B3830, 6);
    if (_spectrumMode) {
        const CGFloat pad = 4;
        const CGFloat barW = (NSWidth(scopeR) - pad * 2) / 32.0;
        for (int b = 0; b < 32; ++b) {
            const CGFloat bh = std::max<CGFloat>(1.5, _spectrum[b] * (NSHeight(scopeR) - 8));
            NSColor* bc = b > 24 ? accent(2) : b > 14 ? accent(1) : accent(0);
            fillRound(box(NSMinX(scopeR) + pad + b * barW, NSMaxY(scopeR) - 4 - bh, std::max<CGFloat>(1.5, barW - 1.0), bh),
                      bc, nil, 0.8, 0);
        }
        label(@"FFT", box(NSMaxX(scopeR) - 24, NSMinY(scopeR) + 2, 20, 10), 7.5, rgb(0x6D8075), NSFontWeightBold, NSTextAlignmentRight, true);
    } else {
        stroke({NSMinX(scopeR) + 4, NSMidY(scopeR)}, {NSMaxX(scopeR) - 4, NSMidY(scopeR)}, rgb(0x212C26));
        auto* scopePath = [NSBezierPath bezierPath];
        constexpr size_t step = 4;
        for (size_t k = 0; k < _scope.size(); k += step) {
            const CGFloat px = NSMinX(scopeR) + 4 + (static_cast<CGFloat>(k) / (_scope.size() - step)) * (NSWidth(scopeR) - 8);
            const CGFloat py = NSMidY(scopeR) - std::clamp(_scope[k], -1.f, 1.f) * (NSHeight(scopeR) * 0.42);
            if (k == 0) [scopePath moveToPoint:{px, py}]; else [scopePath lineToPoint:{px, py}];
        }
        [accent(0, 0.25) setStroke]; [scopePath setLineWidth:3.5]; [scopePath stroke];
        [accent(0) setStroke]; [scopePath setLineWidth:1.25]; [scopePath stroke];
        label(@"OSC", box(NSMaxX(scopeR) - 24, NSMinY(scopeR) + 2, 20, 10), 7.5, rgb(0x6D8075), NSFontWeightBold, NSTextAlignmentRight, true);
    }
    [self addButton:scopeR action:[self] {
        self->_spectrumMode = !self->_spectrumMode;
        if (self->_spectrumMode) [self updateSpectrumFromScope];
        [self setNeedsDisplay:YES];
    }];

    // Master Output Knob + vertical stereo meter
    const float outVal = static_cast<float>(_plugin->getParamNormalized(Output));
    NSRect outR = box(964, 6, 48, 52);
    [self knob:outR val:outVal def:0.5f col:accent(0) title:@"OUT"
       readout:[NSString stringWithFormat:@"%+.1f", 36.f * (outVal - 0.5f)]
       bipolar:true dimmed:false vstParam:Output onChange:[self](float v) {
           self->_plugin->editParam(Output, v);
       }];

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
    for (int i = 0; i < 3; ++i) {
        const CGFloat x = 16 + i * 346;
        const CGFloat y = 72;
        NSRect card = box(x, y, 336, 210);
        const auto& o = _patch->osc[i];
        panel(card, 0x181F1C, o.enabled ? 0x35443B : 0x252E29, 10);

        // Power toggle
        NSRect pwrR = box(x + 10, y + 8, 60, 22);
        drawPill([NSString stringWithFormat:@"%@OSC %c", o.enabled ? @"● " : @"○ ", 'A' + i],
                 pwrR, o.enabled, NSPointInRect(_mouse, pwrR), accent(i), 9.5);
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

        // Wavetable selector (< Name[NSMenu] >)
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
        panel(wtDisp, NSPointInRect(_mouse, wtDisp) ? 0x1A231E : 0x111714, 0x2D3A33, 5);
        label(str(o.label.empty() ? "Wavetable" : o.label), box(NSMinX(wtDisp) + 5, NSMinY(wtDisp) + 4, NSWidth(wtDisp) - 10, 14),
              10, o.enabled ? rgb(0xDDE6DC) : rgb(0x6C7A71), NSFontWeightMedium, NSTextAlignmentCenter, false);
        [self addButton:wtDisp action:[self, i, wtDisp] { [self showWavetableMenuForOsc:i at:wtDisp]; }];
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

        // 3D/2D Wavetable Display
        [self drawWavetable3D:o rect:box(x + 10, y + 36, 198, 92) index:i];

        // Right Tuning / Unison / Dual-Warp controls (FIXED std::trunc pitch decomposition!)
        const int oct = static_cast<int>(std::trunc(o.pitch / 12.f));
        const float remPitch = o.pitch - oct * 12.f;
        const int semi = static_cast<int>(std::trunc(remPitch));
        const int fineCents = static_cast<int>(std::lround((remPitch - semi) * 100.f));

        // Row 1: OCT, SEMI, FINE
        NSRect octR  = box(x + 214, y + 36, 35, 27);
        NSRect semiR = box(x + 252, y + 36, 36, 27);
        NSRect fineR = box(x + 291, y + 36, 35, 27);
        panel(octR, NSPointInRect(_mouse, octR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"OCT", box(NSMinX(octR), NSMinY(octR) + 2, NSWidth(octR), 10), 7.5, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%+d", oct], box(NSMinX(octR), NSMinY(octR) + 12, NSWidth(octR), 13), 10, accent(i), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({octR, (oct + 4.f) / 8.f, 0.5f, false, ParamCount, [self, i](float v) {
            const int newOct = std::clamp(static_cast<int>(std::lround(v * 8.f)) - 4, -4, 4);
            [self mutatePatch:^(Patch& p) {
                const int curOct = static_cast<int>(std::trunc(p.osc[i].pitch / 12.f));
                p.osc[i].pitch = std::clamp(newOct * 12.f + (p.osc[i].pitch - curOct * 12.f), -96.f, 96.f);
            }];
        }, false, ModTarget::Pitch, i});

        panel(semiR, NSPointInRect(_mouse, semiR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"SEMI", box(NSMinX(semiR), NSMinY(semiR) + 2, NSWidth(semiR), 10), 7.5, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%+d", semi], box(NSMinX(semiR), NSMinY(semiR) + 12, NSWidth(semiR), 13), 10, accent(i), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({semiR, (semi + 12.f) / 24.f, 0.5f, false, ParamCount, [self, i](float v) {
            const int newSemi = std::clamp(static_cast<int>(std::lround(v * 24.f)) - 12, -12, 12);
            [self mutatePatch:^(Patch& p) {
                const int curOct = static_cast<int>(std::trunc(p.osc[i].pitch / 12.f));
                const float rem = p.osc[i].pitch - curOct * 12.f;
                const float fine = rem - std::trunc(rem);
                p.osc[i].pitch = std::clamp(curOct * 12.f + newSemi + fine, -96.f, 96.f);
            }];
        }, true, ModTarget::Pitch, i});

        panel(fineR, NSPointInRect(_mouse, fineR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"FINE", box(NSMinX(fineR), NSMinY(fineR) + 2, NSWidth(fineR), 10), 7.5, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%+d", fineCents], box(NSMinX(fineR), NSMinY(fineR) + 12, NSWidth(fineR), 13), 9.5, rgb(0xD8E2D8), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({fineR, (fineCents + 100.f) / 200.f, 0.5f, false, ParamCount, [self, i](float v) {
            const float newFine = std::clamp(std::round(v * 200.f - 100.f), -99.f, 99.f) * 0.01f;
            [self mutatePatch:^(Patch& p) {
                const float whole = std::trunc(p.osc[i].pitch);
                p.osc[i].pitch = std::clamp(whole + newFine, -96.f, 96.f);
            }];
        }, false, ModTarget::Pitch, i});

        // Row 2: UNIS, STK, RND (phase randomness)
        NSRect uniR = box(x + 214, y + 68, 35, 27);
        NSRect stkR = box(x + 252, y + 68, 36, 27);
        NSRect rndR = box(x + 291, y + 68, 35, 27);
        panel(uniR, NSPointInRect(_mouse, uniR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"UNIS", box(NSMinX(uniR), NSMinY(uniR) + 2, NSWidth(uniR), 10), 7.5, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%d", o.unison], box(NSMinX(uniR), NSMinY(uniR) + 12, NSWidth(uniR), 13), 10, rgb(0xE8EFE6), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({uniR, (o.unison - 1.f) / 15.f, 0.f, false, ParamCount, [self, i](float v) {
            const int u = std::clamp(1 + static_cast<int>(std::lround(v * 15.f)), 1, 16);
            [self mutatePatch:^(Patch& p) { p.osc[i].unison = u; }];
        }, false, ModTarget::Level, i});

        NSString* stkTxt = o.stack == 12 ? @"+O" : o.stack == 7 ? @"+5" : @"STK";
        drawPill(stkTxt, stkR, o.stack != 0, NSPointInRect(_mouse, stkR), accent(i), 9.0);
        [self addButton:stkR action:[self, i] {
            [self mutatePatch:^(Patch& p) {
                p.osc[i].stack = p.osc[i].stack == 0 ? 12 : p.osc[i].stack == 12 ? 7 : 0;
            }];
        }];

        panel(rndR, NSPointInRect(_mouse, rndR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"RND", box(NSMinX(rndR), NSMinY(rndR) + 2, NSWidth(rndR), 10), 7.5, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%d", static_cast<int>(std::lround(o.randomPhase * 100.f))],
              box(NSMinX(rndR), NSMinY(rndR) + 12, NSWidth(rndR), 13), 9.5, o.randomPhase > 0.01f ? accent(i) : rgb(0x88978E), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({rndR, o.randomPhase, 1.f, false, ParamCount, [self, i](float v) {
            [self mutatePatch:^(Patch& p) { p.osc[i].randomPhase = unit(v); }];
        }, false, ModTarget::Level, i});

        // Row 3: Dual Warp Slot toggle (W1/W2) + Warp Mode/Source NSMenu!
        const int ws = std::clamp(_selWarp[i], 0, 1);
        const auto& wSlot = o.warps[ws];
        NSRect wIdxR = box(x + 214, y + 100, 24, 26);
        NSRect warpSelR = box(x + 241, y + 100, 85, 26);
        drawPill(ws == 0 ? @"W1" : @"W2", wIdxR, o.warps[ws].mode != Warp::Off, NSPointInRect(_mouse, wIdxR), accent(i), 8.5);
        [self addButton:wIdxR action:[self, i] {
            self->_selWarp[i] = self->_selWarp[i] ? 0 : 1;
            [self setNeedsDisplay:YES];
        }];
        NSString* wLbl = warpUsesSource(wSlot.mode)
            ? [NSString stringWithFormat:@"%s:%s", warpName(wSlot.mode), oscShortName(wSlot.source)]
            : [NSString stringWithUTF8String:warpName(wSlot.mode)];
        drawPill(wLbl, warpSelR, wSlot.mode != Warp::Off, NSPointInRect(_mouse, warpSelR), accent(i), 9.0);
        [self addButton:warpSelR action:[self, i, ws, warpSelR] { [self showWarpMenuForOsc:i slot:ws at:warpSelR]; }];

        // 5 Bottom Rotary Knobs: WT POS, WARP (W1/W2), DETUNE, PAN, LEVEL
        const bool dim = !o.enabled;
        const float posTrim = static_cast<float>(_plugin->getParamNormalized(PositionA + i) - 0.5) * 2.f;
        const float effPos = unit(o.position + posTrim);
        const float lvlTrim = static_cast<float>(_plugin->getParamNormalized(OscA + i));
        const float effLvl = unit(o.level * std::sqrt(2.f * lvlTrim));

        const CGFloat ky = y + 138;
        const CGFloat kw = 62;
        [self modKnob:box(x + 12 + kw * 0, ky, kw, 62) val:effPos def:0.f col:accent(i) title:@"WT POS"
              readout:o.table ? fmtPct(effPos) : @"—" bipolar:false dimmed:dim || !o.table
            modTarget:ModTarget::Position modIndex:i onChange:[self, i](float v) {
                [self syncTrimParam:static_cast<ParamID>(PositionA + i)];
                [self mutatePatch:^(Patch& p) { p.osc[i].position = unit(v); }];
            }];

        const float warpNorm = 0.5f + 0.5f * std::clamp(wSlot.amount, -1.f, 1.f);
        [self modKnob:box(x + 12 + kw * 1, ky, kw, 62) val:warpNorm def:0.5f col:accent(i)
                title:(ws == 0 ? @"WARP 1" : @"WARP 2")
              readout:wSlot.mode != Warp::Off ? [NSString stringWithFormat:@"%+.0f%%", wSlot.amount * 100.f] : @"—"
              bipolar:true dimmed:dim || wSlot.mode == Warp::Off
            modTarget:(ws == 0 ? ModTarget::Warp1 : ModTarget::Warp2) modIndex:i onChange:[self, i, ws](float v) {
                [self mutatePatch:^(Patch& p) { p.osc[i].warps[ws].amount = std::clamp(v * 2.f - 1.f, -1.f, 1.f); }];
            }];

        [self modKnob:box(x + 12 + kw * 2, ky, kw, 62) val:o.detune def:0.2f col:accent(i) title:@"DETUNE"
              readout:o.unison > 1 ? fmtPct(o.detune) : @"—" bipolar:false dimmed:dim || o.unison <= 1
            modTarget:ModTarget::Detune modIndex:i onChange:[self, i](float v) {
                [self mutatePatch:^(Patch& p) { p.osc[i].detune = unit(v); }];
            }];

        [self modKnob:box(x + 12 + kw * 3, ky, kw, 62) val:0.5f + 0.5f * o.pan def:0.5f col:accent(i) title:@"PAN"
              readout:std::abs(o.pan) < 0.02f ? @"C" : [NSString stringWithFormat:@"%c%d", o.pan < 0 ? 'L' : 'R', static_cast<int>(std::abs(o.pan) * 100.f)]
              bipolar:true dimmed:dim modTarget:ModTarget::Pan modIndex:i onChange:[self, i](float v) {
                  [self mutatePatch:^(Patch& p) { p.osc[i].pan = std::clamp(v * 2.f - 1.f, -1.f, 1.f); }];
              }];

        [self modKnob:box(x + 12 + kw * 4, ky, kw, 62) val:effLvl def:0.75f col:accent(i) title:@"LEVEL"
              readout:fmtPct(effLvl) bipolar:false dimmed:dim modTarget:ModTarget::Level modIndex:i onChange:[self, i](float v) {
                  [self syncTrimParam:static_cast<ParamID>(OscA + i)];
                  [self mutatePatch:^(Patch& p) { p.osc[i].level = unit(v); }];
              }];
    }

    // ==================== MIDDLE ROW (y: 292..406) ====================
    const CGFloat my = 292;

    // SUB mini-card
    {
        const auto& sub = _patch->osc[4];
        panel(box(16, my, 164, 114), 0x181F1C, sub.enabled ? 0x35443B : 0x252E29, 10);
        NSRect pwrR = box(24, my + 8, 56, 20);
        drawPill(sub.enabled ? @"● SUB" : @"○ SUB", pwrR, sub.enabled, NSPointInRect(_mouse, pwrR), accent(3), 9.5);
        [self addButton:pwrR action:[self] {
            [self mutatePatch:^(Patch& p) { p.osc[4].enabled = !p.osc[4].enabled; }];
        }];

        // Routing pill: F1 / F2 / DIR
        NSRect rtR = box(85, my + 8, 40, 20);
        NSString* rtTxt = sub.direct > 0.5f ? @"DIR" : sub.filter2 > 0.5f ? @"F2" : @"F1";
        drawPill(rtTxt, rtR, true, NSPointInRect(_mouse, rtR), sub.direct > 0.5f ? accent(4) : accent(1), 9);
        [self addButton:rtR action:[self] {
            [self mutatePatch:^(Patch& p) {
                auto& s = p.osc[4];
                if (s.direct > 0.5f) { s.direct = 0.f; s.filter1 = 1.f; s.filter2 = 0.f; }
                else if (s.filter1 > 0.5f) { s.direct = 0.f; s.filter1 = 0.f; s.filter2 = 1.f; }
                else { s.direct = 1.f; s.filter1 = 0.f; s.filter2 = 0.f; }
            }];
        }];

        const int subOct = static_cast<int>(std::lround(sub.pitch / 12.f));
        NSRect octR = box(129, my + 8, 43, 20);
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
        [self modKnob:box(114, my + 36, 56, 62) val:subEff def:0.75f col:accent(3) title:@"LEVEL"
              readout:fmtPct(subEff) bipolar:false dimmed:!sub.enabled modTarget:ModTarget::Level modIndex:4
             onChange:[self](float v) {
                 [self syncTrimParam:Sub];
                 [self mutatePatch:^(Patch& p) { p.osc[4].level = unit(v); }];
             }];

        label(@"DIR = bypass FX", box(24, my + 70, 86, 20), 8.2, rgb(0x6D7D73), NSFontWeightRegular, NSTextAlignmentLeft, false);
    }

    // NOISE mini-card
    {
        const auto& nz = _patch->osc[3];
        panel(box(188, my, 164, 114), 0x181F1C, nz.enabled ? 0x35443B : 0x252E29, 10);
        NSRect pwrR = box(196, my + 8, 60, 20);
        drawPill(nz.enabled ? @"● NZ" : @"○ NZ", pwrR, nz.enabled, NSPointInRect(_mouse, pwrR), accent(4), 9.5);
        [self addButton:pwrR action:[self] {
            [self mutatePatch:^(Patch& p) { p.osc[3].enabled = !p.osc[3].enabled; }];
        }];

        NSRect trkR = box(260, my + 8, 28, 20);
        drawPill(@"K", trkR, nz.tracking, NSPointInRect(_mouse, trkR), accent(4), 9);
        [self addButton:trkR action:[self] {
            [self mutatePatch:^(Patch& p) { p.osc[3].tracking = !p.osc[3].tracking; }];
        }];

        NSRect typR = box(291, my + 8, 30, 20);
        drawPill(nz.pink ? @"PNK" : @"WHT", typR, nz.pink, NSPointInRect(_mouse, typR), accent(4), 8.2);
        [self addButton:typR action:[self] {
            [self mutatePatch:^(Patch& p) {
                p.osc[3].pink = !p.osc[3].pink;
                if (!p.osc[3].sample) p.osc[3].label = p.osc[3].pink ? "Pink" : "White";
            }];
        }];

        NSRect nRtR = box(323, my + 8, 22, 20);
        NSString* nRt = nz.direct > 0.5f ? @"D" : nz.filter2 > 0.5f ? @"F2" : @"F1";
        drawPill(nRt, nRtR, true, NSPointInRect(_mouse, nRtR), accent(1), 8.2);
        [self addButton:nRtR action:[self] {
            [self mutatePatch:^(Patch& p) {
                auto& s = p.osc[3];
                if (s.filter1 > 0.5f && s.direct < 0.5f) { s.filter1 = 0.f; s.filter2 = 1.f; s.direct = 0.f; }
                else if (s.filter2 > 0.5f && s.direct < 0.5f) { s.filter1 = 0.f; s.filter2 = 0.f; s.direct = 1.f; }
                else { s.filter1 = 1.f; s.filter2 = 0.f; s.direct = 0.f; }
            }];
        }];

        label(str(nz.label.empty() ? "White" : nz.label), box(196, my + 34, 146, 14), 9.5,
              nz.enabled ? rgb(0xD4DDD3) : rgb(0x69786F), NSFontWeightMedium, NSTextAlignmentLeft, false);

        const float nzEff = unit(nz.level * std::sqrt(2.f * static_cast<float>(_plugin->getParamNormalized(Noise))));
        [self modKnob:box(200, my + 48, 62, 60) val:unit((nz.pitch + 48.f) / 96.f) def:0.5f col:accent(4) title:@"PITCH"
              readout:[NSString stringWithFormat:@"%+.0f", nz.pitch] bipolar:true dimmed:!nz.enabled
            modTarget:ModTarget::Pitch modIndex:3 onChange:[self](float v) {
                [self mutatePatch:^(Patch& p) { p.osc[3].pitch = std::clamp(v * 96.f - 48.f, -48.f, 48.f); }];
            }];
        [self modKnob:box(274, my + 48, 62, 60) val:nzEff def:0.25f col:accent(4) title:@"LEVEL"
              readout:fmtPct(nzEff) bipolar:false dimmed:!nz.enabled modTarget:ModTarget::Level modIndex:3
             onChange:[self](float v) {
                 [self syncTrimParam:Noise];
                 [self mutatePatch:^(Patch& p) { p.osc[3].level = unit(v); }];
             }];
    }

    // DUAL FILTER Module (with Ladder/Formant NSMenu, Serial F1->F2 toggle, fixed OFF cutoff!)
    {
        const int fi = std::clamp(_selFilter, 0, 1);
        const auto& flt = _patch->filters[fi];
        panel(box(362, my, 336, 114), 0x181F1C, flt.enabled ? 0x35443B : 0x252E29, 10);

        NSRect pwrR = box(370, my + 8, 62, 22);
        drawPill(flt.enabled ? @"● FLT" : @"○ FLT", pwrR, flt.enabled, NSPointInRect(_mouse, pwrR), accent(fi == 0 ? 1 : 2), 9.5);
        [self addButton:pwrR action:[self, fi] {
            [self mutatePatch:^(Patch& p) { p.filters[fi].enabled = !p.filters[fi].enabled; }];
        }];

        NSRect f1R = box(436, my + 8, 22, 22);
        NSRect f2R = box(460, my + 8, 22, 22);
        drawPill(@"1", f1R, fi == 0, NSPointInRect(_mouse, f1R), accent(1), 9.5);
        drawPill(@"2", f2R, fi == 1, NSPointInRect(_mouse, f2R), accent(2), 9.5);
        [self addButton:f1R action:[self] { self->_selFilter = 0; [self setNeedsDisplay:YES]; }];
        [self addButton:f2R action:[self] { self->_selFilter = 1; [self setNeedsDisplay:YES]; }];

        NSRect serR = box(486, my + 8, 38, 22);
        drawPill(_patch->serialFilters ? @"1→2" : @"1‖2", serR, _patch->serialFilters, NSPointInRect(_mouse, serR), accent(0), 9.0);
        [self addButton:serR action:[self] {
            [self mutatePatch:^(Patch& p) { p.serialFilters = !p.serialFilters; }];
        }];

        NSRect modeR = box(528, my + 8, 112, 22);
        drawPill([NSString stringWithUTF8String:filterModeLabel(flt)], modeR, flt.enabled,
                 NSPointInRect(_mouse, modeR), accent(fi == 0 ? 1 : 2), 9.5);
        [self addButton:modeR action:[self, fi, modeR] {
            [self showFilterMenuFor:self->_patch->filters[fi] at:modeR onSelect:^(FilterMode m, int st) {
                [self mutatePatch:^(Patch& p) {
                    p.filters[fi].mode = m;
                    p.filters[fi].stages = st;
                    p.filters[fi].enabled = true;
                }];
            }];
        }];

        NSRect keyR = box(644, my + 8, 46, 22);
        drawPill(@"KEY", keyR, flt.keytrack > 0.05f, NSPointInRect(_mouse, keyR), accent(1), 9);
        [self addButton:keyR action:[self, fi] {
            [self mutatePatch:^(Patch& p) { p.filters[fi].keytrack = p.filters[fi].keytrack > 0.05f ? 0.f : 0.5f; }];
        }];

        // Fixed: show actual flt.cut even when filter is bypassed!
        const float cutTrim = fi == 0 ? static_cast<float>(_plugin->getParamNormalized(Cutoff) - 0.5) * 1.5f : 0.f;
        const float resoTrim = fi == 0 ? static_cast<float>(_plugin->getParamNormalized(Resonance) - 0.5) * 2.f : 0.f;
        const float effCut = unit(flt.cut + cutTrim);
        const float effReso = unit(flt.resonance + resoTrim);

        [self drawFilterResponse:flt cutEff:effCut resoEff:effReso rect:box(370, my + 36, 118, 68)];

        const bool dim = !flt.enabled;
        const CGFloat fkX = 492;
        const CGFloat fkW = 50;
        NSColor* fCol = accent(fi == 0 ? 1 : 2);
        [self modKnob:box(fkX + fkW * 0, my + 40, fkW, 62) val:effCut def:0.65f col:fCol
                title:(flt.mode == FilterMode::Formant ? @"VOWEL" : @"CUTOFF")
              readout:(flt.mode == FilterMode::Formant ? fmtVowel(effCut) : fmtHz(cutoffHz(effCut)))
              bipolar:false dimmed:dim modTarget:ModTarget::Cutoff modIndex:fi onChange:[self, fi](float v) {
                  if (fi == 0) [self syncTrimParam:Cutoff];
                  [self mutatePatch:^(Patch& p) { p.filters[fi].cut = unit(v); p.filters[fi].enabled = true; }];
              }];
        [self modKnob:box(fkX + fkW * 1, my + 40, fkW, 62) val:effReso def:0.1f col:fCol title:@"RESO"
              readout:fmtPct(effReso) bipolar:false dimmed:dim modTarget:ModTarget::Resonance modIndex:fi
             onChange:[self, fi](float v) {
                 if (fi == 0) [self syncTrimParam:Resonance];
                 [self mutatePatch:^(Patch& p) { p.filters[fi].resonance = unit(v); }];
             }];
        [self modKnob:box(fkX + fkW * 2, my + 40, fkW, 62) val:flt.drive def:0.f col:accent(4) title:@"DRIVE"
              readout:fmtPct(flt.drive) bipolar:false dimmed:dim modTarget:ModTarget::Drive modIndex:fi
             onChange:[self, fi](float v) {
                 [self mutatePatch:^(Patch& p) { p.filters[fi].drive = unit(v); }];
             }];
        [self modKnob:box(fkX + fkW * 3, my + 40, fkW, 62) val:flt.wet def:1.f col:fCol title:@"MIX"
              readout:fmtPct(flt.wet) bipolar:false dimmed:dim modTarget:ModTarget::FilterMix modIndex:fi
             onChange:[self, fi](float v) {
                 [self mutatePatch:^(Patch& p) { p.filters[fi].wet = unit(v); }];
             }];
    }

    // VOICING + FX QUICK STRIP
    {
        panel(box(708, my, 336, 114), 0x181F1C, 0x2F3B34, 10);
        label(@"VOICING & FX CHAIN", box(718, my + 7, 150, 14), 9.5, rgb(0x8EA094), NSFontWeightBold, NSTextAlignmentLeft, true);

        NSRect fxJump = box(978, my + 6, 58, 20);
        drawPill(@"FX RACK›", fxJump, false, NSPointInRect(_mouse, fxJump), accent(0), 8.5);
        [self addButton:fxJump action:[self] { [self selectTab:1]; }];

        NSRect polyR = box(718, my + 28, 48, 30);
        panel(polyR, NSPointInRect(_mouse, polyR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"POLY", box(NSMinX(polyR), NSMinY(polyR) + 2, NSWidth(polyR), 10), 7.8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%d", _patch->polyphony], box(NSMinX(polyR), NSMinY(polyR) + 13, NSWidth(polyR), 14), 10.5, accent(0), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({polyR, (_patch->polyphony - 1.f) / 31.f, 15.f / 31.f, false, ParamCount, [self](float v) {
            const int n = std::clamp(1 + static_cast<int>(std::lround(v * 31.f)), 1, 32);
            [self mutatePatch:^(Patch& p) { p.polyphony = n; }];
        }, false, ModTarget::Level, 0});

        NSRect monoR = box(770, my + 28, 42, 30);
        drawPill(@"MONO", monoR, _patch->polyphony == 1, NSPointInRect(_mouse, monoR), accent(0), 9.0);
        [self addButton:monoR action:[self] {
            [self mutatePatch:^(Patch& p) { p.polyphony = p.polyphony == 1 ? 16 : 1; }];
        }];

        NSRect legR = box(816, my + 28, 38, 30);
        drawPill(@"LEG", legR, _patch->legato, NSPointInRect(_mouse, legR), accent(0), 9.0);
        [self addButton:legR action:[self] {
            [self mutatePatch:^(Patch& p) { p.legato = !p.legato; if (p.legato) p.polyphony = 1; }];
        }];

        NSRect alwR = box(858, my + 28, 38, 30);
        drawPill(@"ALW", alwR, _patch->glideAlways, NSPointInRect(_mouse, alwR), accent(1), 9.0);
        [self addButton:alwR action:[self] {
            [self mutatePatch:^(Patch& p) { p.glideAlways = !p.glideAlways; }];
        }];

        NSRect glR = box(900, my + 28, 66, 30);
        panel(glR, NSPointInRect(_mouse, glR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"PORTA", box(NSMinX(glR), NSMinY(glR) + 2, NSWidth(glR), 10), 7.8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label(_patch->glide > 0.001f ? fmtTime(_patch->glide) : @"Off", box(NSMinX(glR), NSMinY(glR) + 13, NSWidth(glR), 14), 9.5,
              _patch->glide > 0.001f ? accent(1) : rgb(0x88978E), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({glR, timeToNorm(_patch->glide, 2.f), 0.f, false, ParamCount, [self](float v) {
            [self mutatePatch:^(Patch& p) { p.glide = v < 0.02f ? 0.f : normToTime(v, 2.f); }];
        }, false, ModTarget::Level, 0});

        NSRect bendR = box(970, my + 28, 66, 30);
        panel(bendR, NSPointInRect(_mouse, bendR) ? 0x222C26 : 0x121815, 0x2F3C34, 5);
        label(@"BEND ±", box(NSMinX(bendR), NSMinY(bendR) + 2, NSWidth(bendR), 10), 7.8, rgb(0x7C8C82), NSFontWeightSemibold, NSTextAlignmentCenter, true);
        label([NSString stringWithFormat:@"%.0f st", _patch->bendUp], box(NSMinX(bendR), NSMinY(bendR) + 13, NSWidth(bendR), 14), 9.5, rgb(0xE0EAE0), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({bendR, _patch->bendUp / 24.f, 2.f / 24.f, false, ParamCount, [self](float v) {
            const float st = std::round(std::clamp(v * 24.f, 0.f, 24.f));
            [self mutatePatch:^(Patch& p) { p.bendUp = p.bendDown = st; }];
        }, false, ModTarget::Level, 0});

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

    // LEFT: ENVELOPES 1-4 (true curve rendering + draggable curve tension + drag-to-mod!)
    {
        const int ei = std::clamp(_selEnv, 0, 3);
        const auto& env = _patch->env[ei];
        panel(box(16, dy, 508, 132), 0x181F1C, 0x2F3B34, 10);
        for (int k = 0; k < 4; ++k) {
            NSRect tr = box(24 + k * 66, dy + 8, 62, 20);
            NSString* t = k == 0 ? @"ENV 1*" : [NSString stringWithFormat:@"ENV %d", k + 1];
            drawPill(t, tr, ei == k, NSPointInRect(_mouse, tr), accent(0), 9.5);
            [self addModSourceButton:tr source:(2 + k) action:[self, k] { self->_selEnv = k; [self setNeedsDisplay:YES]; }];
        }
        label(@"Drag pill → knob to mod", box(292, dy + 11, 224, 13), 8.2, rgb(0x607267), NSFontWeightMedium, NSTextAlignmentRight, true);

        // True Mathematical ADSR Curve Canvas (drag segments vertically to bend curves!)
        NSRect er = box(24, dy + 35, 210, 86);
        _envGraphRect = er;
        panel(er, 0x0E1311, NSPointInRect(_mouse, er) ? 0x3D4F44 : 0x2B3831, 6);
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
        const CGFloat wA = std::clamp<CGFloat>(10.0 + totalW * 0.24 * timeToNorm(effAtk), 10, totalW * 0.28);
        const CGFloat wH = std::clamp<CGFloat>(totalW * 0.14 * timeToNorm(env.hold), 0, totalW * 0.15);
        const CGFloat wD = std::clamp<CGFloat>(14.0 + totalW * 0.26 * timeToNorm(effDec), 14, totalW * 0.30);
        const CGFloat wR = std::clamp<CGFloat>(12.0 + totalW * 0.24 * timeToNorm(effRel), 12, totalW * 0.28);
        const CGFloat susEnd = std::max(x0 + wA + wH + wD + 6.0, xEnd - wR);
        const CGFloat ySus = mix(yBot, yTop, effSus);

        auto* path = [NSBezierPath bezierPath];
        auto* fillP = [NSBezierPath bezierPath];
        [path moveToPoint:{x0, yBot}];
        [fillP moveToPoint:{x0, yBot}];
        constexpr int segPts = 20;
        for (int k = 1; k <= segPts; ++k) {
            const float t = static_cast<float>(k) / segPts;
            const float val = std::pow(t, env.attackCurve);
            const NSPoint pt{x0 + wA * t, mix(yBot, yTop, val)};
            [path lineToPoint:pt]; [fillP lineToPoint:pt];
        }
        if (wH > 0.5) {
            [path lineToPoint:{x0 + wA + wH, yTop}];
            [fillP lineToPoint:{x0 + wA + wH, yTop}];
        }
        for (int k = 1; k <= segPts; ++k) {
            const float t = static_cast<float>(k) / segPts;
            const float val = mix(effSus, 1.f, std::pow(1.f - t, env.decayCurve));
            const NSPoint pt{x0 + wA + wH + wD * t, mix(yBot, yTop, val)};
            [path lineToPoint:pt]; [fillP lineToPoint:pt];
        }
        [path lineToPoint:{susEnd, ySus}];
        [fillP lineToPoint:{susEnd, ySus}];
        for (int k = 1; k <= segPts; ++k) {
            const float t = static_cast<float>(k) / segPts;
            const float val = effSus * std::pow(1.f - t, env.releaseCurve);
            const NSPoint pt{susEnd + (xEnd - susEnd) * t, mix(yBot, yTop, val)};
            [path lineToPoint:pt]; [fillP lineToPoint:pt];
        }
        [fillP lineToPoint:{xEnd, yBot}];
        [fillP closePath];
        [accent(0, 0.12) setFill]; [fillP fill];
        [accent(0) setStroke]; [path setLineWidth:1.8]; [path stroke];

        // Curve midpoint handles
        auto drawCurveDot = [&](CGFloat px, CGFloat py) {
            NSBezierPath* d = [NSBezierPath bezierPathWithOvalInRect:box(px - 2.4, py - 2.4, 4.8, 4.8)];
            [rgb(0x161E19) setFill]; [d fill];
            [accent(0, 0.85) setStroke]; [d setLineWidth:1.1]; [d stroke];
        };
        drawCurveDot(x0 + wA * 0.5, mix(yBot, yTop, std::pow(0.5f, env.attackCurve)));
        drawCurveDot(x0 + wA + wH + wD * 0.5, mix(yBot, yTop, mix(effSus, 1.f, std::pow(0.5f, env.decayCurve))));
        drawCurveDot(susEnd + (xEnd - susEnd) * 0.5, mix(yBot, yTop, effSus * std::pow(0.5f, env.releaseCurve)));

        const float liveE = _plugin->envTelemetry(ei);
        if (liveE > 0.005f) {
            const CGFloat py = mix(yBot, yTop, unit(liveE));
            NSBezierPath* dot = [NSBezierPath bezierPathWithOvalInRect:box(x0 - 3, py - 3, 6, 6)];
            [accent(0) setFill]; [dot fill];
        }
        label(@"Drag curve", box(NSMinX(er) + 12, NSMaxY(er) - 14, 62, 11), 7.8, rgb(0x55665C), NSFontWeightMedium, NSTextAlignmentLeft, true);

        const CGFloat kx = 242, kw = 54, ky = dy + 44;
        [self knob:box(kx + kw * 0, ky, kw, 64) val:timeToNorm(effAtk) def:timeToNorm(0.005f) col:accent(0) title:@"ATK"
           readout:fmtTime(effAtk) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) [self syncTrimParam:Attack];
               [self mutatePatch:^(Patch& p) { p.env[ei].attack = normToTime(v); }];
           }];
        [self knob:box(kx + kw * 1, ky, kw, 64) val:timeToNorm(env.hold) def:0.f col:accent(0) title:@"HOLD"
           readout:fmtTime(env.hold) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               [self mutatePatch:^(Patch& p) { p.env[ei].hold = normToTime(v); }];
           }];
        [self knob:box(kx + kw * 2, ky, kw, 64) val:timeToNorm(effDec) def:timeToNorm(2.f) col:accent(0) title:@"DEC"
           readout:fmtTime(effDec) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) [self syncTrimParam:Decay];
               [self mutatePatch:^(Patch& p) { p.env[ei].decay = normToTime(v); }];
           }];
        [self knob:box(kx + kw * 3, ky, kw, 64) val:effSus def:1.f col:accent(0) title:@"SUS"
           readout:fmtPct(effSus) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) [self syncTrimParam:Sustain];
               [self mutatePatch:^(Patch& p) { p.env[ei].sustain = unit(v); }];
           }];
        [self knob:box(kx + kw * 4, ky, kw, 64) val:timeToNorm(effRel) def:timeToNorm(0.075f) col:accent(0) title:@"REL"
           readout:fmtTime(effRel) bipolar:false dimmed:false vstParam:ParamCount onChange:[self, ei](float v) {
               if (ei == 0) [self syncTrimParam:Release];
               [self mutatePatch:^(Patch& p) { p.env[ei].release = normToTime(v); }];
           }];
    }

    // RIGHT: INTERACTIVE LFOs 1-8 (with 5-8 bank toggle, Grid Snap, Delay + Rise, fixed playhead!)
    {
        const int li = std::clamp(_selLfo, 0, 7);
        const int baseLfo = _lfoBankHigh ? 4 : 0;
        const auto& lfo = _patch->lfos[li];
        panel(box(536, dy, 508, 132), 0x181F1C, 0x2F3B34, 10);

        for (int k = 0; k < 4; ++k) {
            const int idx = baseLfo + k;
            NSRect tr = box(544 + k * 46, dy + 8, 43, 20);
            drawPill([NSString stringWithFormat:@"L%d", idx + 1], tr, li == idx, NSPointInRect(_mouse, tr), accent(1), 9.5);
            [self addModSourceButton:tr source:(6 + idx) action:[self, idx] { self->_selLfo = idx; [self setNeedsDisplay:YES]; }];
        }
        NSRect bankR = box(728, dy + 8, 30, 20);
        drawPill(_lfoBankHigh ? @"5-8" : @"1-4", bankR, _lfoBankHigh, NSPointInRect(_mouse, bankR), accent(2), 8.2);
        [self addButton:bankR action:[self] {
            self->_lfoBankHigh = !self->_lfoBankHigh;
            self->_selLfo = self->_lfoBankHigh ? (self->_selLfo % 4 + 4) : (self->_selLfo % 4);
            [self setNeedsDisplay:YES];
        }];

        NSRect modeR = box(762, dy + 8, 38, 20);
        NSString* mStr = lfo.oneShot ? @"ENV" : lfo.free ? @"FREE" : @"TRG";
        drawPill(mStr, modeR, true, NSPointInRect(_mouse, modeR), accent(1), 8.5);
        [self addButton:modeR action:[self, li] {
            [self mutatePatch:^(Patch& p) {
                auto& l = p.lfos[li];
                if (!l.oneShot && !l.free) { l.oneShot = true; l.free = false; }
                else if (l.oneShot) { l.oneShot = false; l.free = true; }
                else { l.oneShot = false; l.free = false; }
            }];
        }];

        NSRect syncR = box(803, dy + 8, 34, 20);
        drawPill(@"BPM", syncR, lfo.synced, NSPointInRect(_mouse, syncR), accent(0), 8.5);
        [self addButton:syncR action:[self, li] {
            [self mutatePatch:^(Patch& p) { p.lfos[li].synced = !p.lfos[li].synced; }];
        }];

        // Step Grid Snap toggle (OFF -> 4 -> 8 -> 16)
        NSRect gridR = box(840, dy + 8, 34, 20);
        NSString* gTxt = _lfoGrid == 0 ? @"GRD" : [NSString stringWithFormat:@"%dS", _lfoGrid];
        drawPill(gTxt, gridR, _lfoGrid > 0, NSPointInRect(_mouse, gridR), accent(4), 8.5);
        [self addButton:gridR action:[self] {
            self->_lfoGrid = self->_lfoGrid == 0 ? 4 : self->_lfoGrid == 4 ? 8 : self->_lfoGrid == 8 ? 16 : 0;
            [self setNeedsDisplay:YES];
        }];

        constexpr const char* shapes[6]{"△", "∿", "◺", "◿", "⊓", "▥"};
        for (int s = 0; s < 6; ++s) {
            NSRect sr = box(880 + s * 26, dy + 8, 24, 20);
            drawPill([NSString stringWithUTF8String:shapes[s]], sr, false, NSPointInRect(_mouse, sr), accent(1), 9.5);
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

        // Drawable LFO Canvas
        _lfoCanvasRect = box(544, dy + 35, 290, 86);
        panel(_lfoCanvasRect, 0x0E1311, 0x2B3831, 6);
        const CGFloat pad = 6;
        const CGFloat iw = NSWidth(_lfoCanvasRect) - pad * 2;
        const CGFloat ih = NSHeight(_lfoCanvasRect) - pad * 2;
        const int gLines = _lfoGrid > 0 ? _lfoGrid : 8;
        for (int g = 1; g < gLines; ++g) {
            const CGFloat gx = NSMinX(_lfoCanvasRect) + pad + g * iw / static_cast<CGFloat>(gLines);
            stroke({gx, NSMinY(_lfoCanvasRect) + 4}, {gx, NSMaxY(_lfoCanvasRect) - 4}, rgb(_lfoGrid > 0 ? 0x24312A : 0x1C2520));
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

        // Live LFO playhead (fixed: animates in FREE mode even when idle; doesn't wrap ENV 1.0 -> 0.0!)
        if (_voices > 0 || lfo.free) {
            const float rawPh = _plugin->lfoTelemetry(li);
            const float ph = lfo.oneShot ? unit(rawPh) : wrap(rawPh);
            const CGFloat cx = NSMinX(_lfoCanvasRect) + pad + ph * iw;
            stroke({cx, NSMinY(_lfoCanvasRect) + 4}, {cx, NSMaxY(_lfoCanvasRect) - 4}, accent(0, 0.78), 1.4);
        }
        label(_lfoGrid > 0 ? [NSString stringWithFormat:@"Snap %d steps", _lfoGrid] : @"Draw to sculpt",
              box(NSMaxX(_lfoCanvasRect) - 86, NSMinY(_lfoCanvasRect) + 3, 80, 11),
              7.8, rgb(0x55665C), NSFontWeightMedium, NSTextAlignmentRight, true);

        // 4 LFO Knobs: RATE, PHASE, DELAY, RISE
        const CGFloat lkx = 840, lkw = 49, lky = dy + 44;
        if (lfo.synced) {
            const int ri = nearestSyncRate(lfo.rate);
            [self modKnob:box(lkx + lkw * 0, lky, lkw, 62) val:ri / 10.f def:0.4f col:accent(1) title:@"RATE"
                  readout:[NSString stringWithUTF8String:syncRateLabels[ri]] bipolar:false dimmed:false
                modTarget:ModTarget::LfoRate modIndex:li onChange:[self, li](float v) {
                    const int idx = std::clamp(static_cast<int>(std::lround(v * 10.f)), 0, 10);
                    [self mutatePatch:^(Patch& p) { p.lfos[li].rate = syncRates[idx]; }];
                }];
        } else {
            const float rNorm = unit(std::pow(std::clamp(lfo.rate, 0.02f, 40.f) / 40.f, 0.35f));
            [self modKnob:box(lkx + lkw * 0, lky, lkw, 62) val:rNorm def:0.35f col:accent(1) title:@"RATE"
                  readout:[NSString stringWithFormat:@"%.2fHz", lfo.rate] bipolar:false dimmed:false
                modTarget:ModTarget::LfoRate modIndex:li onChange:[self, li](float v) {
                    [self mutatePatch:^(Patch& p) { p.lfos[li].rate = std::max(0.02f, 40.f * std::pow(unit(v), 1.f / 0.35f)); }];
                }];
        }
        [self knob:box(lkx + lkw * 1, lky, lkw, 62) val:lfo.phase def:0.f col:accent(1) title:@"PHASE"
           readout:[NSString stringWithFormat:@"%.0f°", lfo.phase * 360.f] bipolar:false dimmed:false vstParam:ParamCount
          onChange:[self, li](float v) {
              [self mutatePatch:^(Patch& p) { p.lfos[li].phase = unit(v); }];
          }];
        [self knob:box(lkx + lkw * 2, lky, lkw, 62) val:timeToNorm(lfo.delay, 4.f) def:0.f col:accent(1) title:@"DELAY"
           readout:fmtTime(lfo.delay) bipolar:false dimmed:false vstParam:ParamCount
          onChange:[self, li](float v) {
              [self mutatePatch:^(Patch& p) { p.lfos[li].delay = normToTime(v, 4.f); }];
          }];
        [self knob:box(lkx + lkw * 3, lky, lkw, 62) val:timeToNorm(lfo.rise, 4.f) def:0.f col:accent(1) title:@"RISE"
           readout:fmtTime(lfo.rise) bipolar:false dimmed:false vstParam:ParamCount
          onChange:[self, li](float v) {
              [self mutatePatch:^(Patch& p) { p.lfos[li].rise = normToTime(v, 4.f); }];
          }];
    }
}

// =========================================================================
// TAB 1: FX RACK (12 FX types, OTT GR meters, Biquad EQ, BPM Delay, Mod-safe reorder!)
// =========================================================================

- (void)drawFxTab
{
    panel(box(16, 72, 1028, 38), 0x161D1A, 0x2B362F, 8);
    label(@"ADD FX:", box(24, 84, 58, 15), 9.2, rgb(0x88998E), NSFontWeightBold, NSTextAlignmentLeft, true);

    struct AddSpec { const char* lbl; FxKind kind; int variant; };
    constexpr std::array<AddSpec, 12> addList{{
        {"+DIST", FxKind::Distortion, 0},
        {"+HYPR", FxKind::Chorus, 1},
        {"+CHOR", FxKind::Chorus, 0},
        {"+FLNG", FxKind::Flanger, 0},
        {"+PHAS", FxKind::Phaser, 0},
        {"+OTT",  FxKind::Compressor, 1},
        {"+EQ",   FxKind::EQ, 0},
        {"+FILT", FxKind::Filter, 0},
        {"+DLY",  FxKind::Delay, 1},
        {"+VERB", FxKind::Reverb, 0},
        {"+WID",  FxKind::Width, 0},
        {"+SHFT", FxKind::Shift, 0},
    }};
    for (size_t i = 0; i < addList.size(); ++i) {
        NSRect br = box(84 + i * 79.5, 80, 75, 22);
        const auto spec = addList[i];
        drawPill([NSString stringWithUTF8String:spec.lbl], br, false, NSPointInRect(_mouse, br), accent(fxTint(spec.kind)), 9.0);
        [self addButton:br action:[self, spec] {
            [self mutatePatch:^(Patch& p) {
                if (p.effects.size() >= 24) return;
                Effect e;
                e.kind = spec.kind;
                e.variant = spec.variant;
                e.enabled = true;
                if (e.kind == FxKind::Distortion) { e.drive = 0.4f; e.wet = 0.65f; e.filter.cut = 0.72f; }
                else if (e.kind == FxKind::Chorus) { e.rate = 0.5f; e.depth = 0.45f; e.time = spec.variant ? 0.014f : 0.018f; e.wet = 0.38f; }
                else if (e.kind == FxKind::Flanger) { e.rate = 0.35f; e.depth = 0.5f; e.time = 0.003f; e.feedback = 0.4f; e.wet = 0.35f; }
                else if (e.kind == FxKind::Phaser) { e.rate = 0.4f; e.depth = 0.5f; e.frequency = 0.5f; e.wet = 0.45f; }
                else if (e.kind == FxKind::Compressor) { e.frequency = -20.f; e.depth = 6.f; e.time = 0.1f; e.gain = 3.5f; e.wet = 0.55f; }
                else if (e.kind == FxKind::EQ) { e.frequency = 140.f; e.gain = 2.f; e.frequency2 = 5500.f; e.gain2 = 2.5f; e.resonance = 0.35f; e.wet = 1.f; }
                else if (e.kind == FxKind::Filter) { e.filter = {true, FilterMode::Ladder, 2, 0.65f, 0.25f, 0.15f, 1.f, 0.f}; e.frequency = 0.65f; e.resonance = 0.25f; e.wet = 1.f; }
                else if (e.kind == FxKind::Delay) { e.time = 0.375f; e.timeR = 0.5f; e.feedback = 0.38f; e.sync = true; e.damp = 0.25f; e.wet = 0.30f; }
                else if (e.kind == FxKind::Reverb) { e.time = 3.2f; e.width = 0.9f; e.damp = 0.35f; e.preDelay = 0.015f; e.wet = 0.32f; }
                else if (e.kind == FxKind::Width) { e.width = 1.35f; e.gain = 0.f; e.wet = 1.f; }
                else if (e.kind == FxKind::Shift) { e.rate = 18.f; e.wet = 0.4f; }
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
        fillRound(box(x + 2, y + 6, 4, 69), fx.enabled ? c : rgb(0x3D4942), nil, 2, 0);

        NSRect pwrR = box(x + 14, y + 8, 126, 22);
        NSString* hdr = [NSString stringWithFormat:@"%zu. %@%s", idx + 1, fx.enabled ? @"● " : @"○ ", fxTitle(fx)];
        drawPill(hdr, pwrR, fx.enabled, NSPointInRect(_mouse, pwrR), c, 9.0);
        [self addButton:pwrR action:[self, idx] {
            [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].enabled = !p.effects[idx].enabled; }];
        }];

        // Context-sensitive variant/mode controls
        NSRect varR = box(x + 14, y + 36, 126, 22);
        if (fx.kind == FxKind::Distortion) {
            NSRect mR = box(x + 14, y + 36, 76, 22);
            NSRect fR = box(x + 94, y + 36, 46, 22);
            drawPill([NSString stringWithUTF8String:distVariantName(fx.variant)], mR, fx.enabled, NSPointInRect(_mouse, mR), c, 9);
            drawPill(@"POST", fR, fx.filter.enabled, NSPointInRect(_mouse, fR), accent(1), 8.5);
            [self addButton:mR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].variant = (p.effects[idx].variant + 1) % 5; }];
            }];
            [self addButton:fR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].filter.enabled = !p.effects[idx].filter.enabled; }];
            }];
        } else if (fx.kind == FxKind::Compressor) {
            drawPill(fx.variant == 1 ? @"OTT Multiband" : @"Single Band", varR, fx.variant == 1, NSPointInRect(_mouse, varR), c, 9);
            [self addButton:varR action:[self, idx] {
                [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].variant = p.effects[idx].variant ? 0 : 1; }];
            }];
        } else if (fx.kind == FxKind::Delay) {
            NSRect ppR = box(x + 14, y + 36, 62, 22);
            NSRect syR = box(x + 80, y + 36, 60, 22);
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
            [self addButton:varR action:[self, idx, varR] {
                [self showFilterMenuFor:self->_patch->effects[idx].filter at:varR onSelect:^(FilterMode m, int st) {
                    [self mutatePatch:^(Patch& p) {
                        if (idx < p.effects.size()) {
                            p.effects[idx].filter.mode = m;
                            p.effects[idx].filter.stages = st;
                        }
                    }];
                }];
            }];
        } else if (fx.kind == FxKind::EQ) {
            const int loM = ((fx.variant % 3) + 3) % 3;
            const int hiM = (((fx.variant / 3) % 3) + 3) % 3;
            NSRect loR = box(x + 14, y + 36, 61, 22);
            NSRect hiR = box(x + 79, y + 36, 61, 22);
            drawPill([NSString stringWithFormat:@"L:%s", eqModeName(loM)], loR, fx.enabled, NSPointInRect(_mouse, loR), c, 8.8);
            drawPill([NSString stringWithFormat:@"H:%s", eqModeName(hiM)], hiR, fx.enabled, NSPointInRect(_mouse, hiR), c, 8.8);
            [self addButton:loR action:[self, idx] {
                [self mutatePatch:^(Patch& p) {
                    if (idx >= p.effects.size()) return;
                    int lm = ((p.effects[idx].variant % 3) + 1) % 3;
                    int hm = (p.effects[idx].variant / 3) % 3;
                    p.effects[idx].variant = lm + 3 * hm;
                }];
            }];
            [self addButton:hiR action:[self, idx] {
                [self mutatePatch:^(Patch& p) {
                    if (idx >= p.effects.size()) return;
                    int lm = p.effects[idx].variant % 3;
                    int hm = ((p.effects[idx].variant / 3) + 1) % 3;
                    p.effects[idx].variant = lm + 3 * hm;
                }];
            }];
        }

        // Reorder ↑ ↓ and Remove DEL (with automatic Mod index remapping!)
        NSRect upR = box(x + 14, y + 61, 38, 15);
        NSRect dnR = box(x + 56, y + 61, 38, 15);
        NSRect rmR = box(x + 98, y + 61, 42, 15);
        drawPill(@"↑", upR, false, NSPointInRect(_mouse, upR), c, 9);
        drawPill(@"↓", dnR, false, NSPointInRect(_mouse, dnR), c, 9);
        drawPill(@"DEL", rmR, false, NSPointInRect(_mouse, rmR), accent(5), 8.5);
        [self addButton:upR action:[self, idx] {
            [self mutatePatch:^(Patch& p) {
                if (idx > 0 && idx < p.effects.size()) {
                    std::swap(p.effects[idx], p.effects[idx - 1]);
                    remapFxModsSwap(p, idx, idx - 1);
                }
            }];
        }];
        [self addButton:dnR action:[self, idx] {
            [self mutatePatch:^(Patch& p) {
                if (idx + 1 < p.effects.size()) {
                    std::swap(p.effects[idx], p.effects[idx + 1]);
                    remapFxModsSwap(p, idx, idx + 1);
                }
            }];
        }];
        [self addButton:rmR action:[self, idx] {
            [self mutatePatch:^(Patch& p) {
                if (idx < p.effects.size()) {
                    p.effects.erase(p.effects.begin() + static_cast<std::ptrdiff_t>(idx));
                    remapFxModsErase(p, idx);
                }
            }];
        }];

        // Effect-specific rotary knobs (5 slots max across x+148..500 -> kw=69 or 60 for 6)
        const bool dim = !fx.enabled;
        const CGFloat kx = x + 148, ky = y + 10, kw = 69;
        int kSlot = 0;
        auto putKnob = [&](float v, float def, NSString* title, NSString* read, bool bip,
                           bool hasMt, ModTarget mt, std::function<void(float)> fn) {
            NSRect kr = box(kx + kw * kSlot++, ky, 62, 64);
            if (hasMt) [self modKnob:kr val:v def:def col:c title:title readout:read bipolar:bip dimmed:dim modTarget:mt modIndex:static_cast<int>(idx) onChange:std::move(fn)];
            else       [self knob:kr val:v def:def col:c title:title readout:read bipolar:bip dimmed:dim vstParam:ParamCount onChange:std::move(fn)];
        };

        switch (fx.kind) {
            case FxKind::Distortion:
                putKnob(fx.drive, 0.25f, @"DRIVE", fmtPct(fx.drive), false, true, ModTarget::FxDrive, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].drive = unit(v); }];
                });
                putKnob(fx.filter.cut, 0.72f, @"FLT CUT", fx.filter.enabled ? fmtHz(cutoffHz(fx.filter.cut)) : @"Off", false, false, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) { p.effects[idx].filter.cut = unit(v); p.effects[idx].filter.enabled = true; } }];
                });
                putKnob(fx.wet, 0.5f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Delay:
                if (fx.sync) {
                    const int iL = nearestDelayDiv(fx.time);
                    const int iR = nearestDelayDiv(fx.timeR);
                    putKnob(iL / 10.f, 0.6f, @"TIME L", [NSString stringWithUTF8String:delayDivLabels[iL]], false, true, ModTarget::FxTime, [self, idx](float v) {
                        const int k = std::clamp(static_cast<int>(std::lround(v * 10.f)), 0, 10);
                        [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].time = delayDivs[k]; }];
                    });
                    putKnob(iR / 10.f, 0.7f, @"TIME R", [NSString stringWithUTF8String:delayDivLabels[iR]], false, false, ModTarget::FxTime, [self, idx](float v) {
                        const int k = std::clamp(static_cast<int>(std::lround(v * 10.f)), 0, 10);
                        [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].timeR = delayDivs[k]; }];
                    });
                } else {
                    putKnob(unit(fx.time / 2.f), 0.18f, @"TIME L", fmtTime(fx.time), false, true, ModTarget::FxTime, [self, idx](float v) {
                        [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].time = std::max(0.01f, v * 2.f); }];
                    });
                    putKnob(unit(fx.timeR / 2.f), 0.25f, @"TIME R", fmtTime(fx.timeR), false, false, ModTarget::FxTime, [self, idx](float v) {
                        [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].timeR = std::max(0.01f, v * 2.f); }];
                    });
                }
                putKnob(unit(fx.feedback / 0.89f), 0.4f, @"FDBK", fmtPct(fx.feedback), false, true, ModTarget::FxFeedback, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].feedback = std::clamp(v * 0.89f, 0.f, 0.89f); }];
                });
                putKnob(unit(fx.damp), 0.22f, @"DAMP", fmtPct(fx.damp), false, false, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].damp = unit(v); }];
                });
                putKnob(fx.wet, 0.3f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Reverb:
                putKnob(unit((fx.time - 0.2f) / 9.8f), 0.32f, @"DECAY", fmtTime(fx.time), false, true, ModTarget::FxTime, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].time = 0.2f + 9.8f * unit(v); }];
                });
                putKnob(unit(fx.preDelay / 0.25f), 0.05f, @"PRE-D", fmtTime(fx.preDelay), false, false, ModTarget::FxTime, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].preDelay = 0.25f * unit(v); }];
                });
                putKnob(unit(fx.damp), 0.35f, @"DAMP", fmtPct(fx.damp), false, false, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].damp = unit(v); }];
                });
                putKnob(fx.width, 0.85f, @"WIDTH", fmtPct(fx.width), false, true, ModTarget::FxWidth, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].width = unit(v); }];
                });
                putKnob(fx.wet, 0.3f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Chorus:
            case FxKind::Flanger:
                putKnob(unit((fx.rate - 0.05f) / 7.95f), 0.1f, @"RATE", [NSString stringWithFormat:@"%.2fHz", fx.rate], false, true, ModTarget::FxRate, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].rate = 0.05f + 7.95f * unit(v); }];
                });
                putKnob(unit(fx.depth), 0.45f, @"DEPTH", fmtPct(fx.depth), false, false, ModTarget::FxDrive, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].depth = unit(v); }];
                });
                putKnob(unit(fx.feedback / 0.8f), 0.3f, @"FDBK", fmtPct(fx.feedback), false, true, ModTarget::FxFeedback, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].feedback = 0.8f * unit(v); }];
                });
                putKnob(fx.wet, 0.4f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Phaser:
                putKnob(unit((fx.rate - 0.05f) / 7.95f), 0.1f, @"RATE", [NSString stringWithFormat:@"%.2fHz", fx.rate], false, true, ModTarget::FxRate, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].rate = 0.05f + 7.95f * unit(v); }];
                });
                putKnob(unit(fx.depth), 0.45f, @"DEPTH", fmtPct(fx.depth), false, false, ModTarget::FxDrive, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].depth = unit(v); }];
                });
                putKnob(unit(fx.frequency), 0.5f, @"FREQ", fmtHz(cutoffHz(fx.frequency)), false, true, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = unit(v); }];
                });
                putKnob(unit(fx.feedback / 0.75f), 0.4f, @"FDBK", fmtPct(fx.feedback), false, true, ModTarget::FxFeedback, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].feedback = 0.75f * unit(v); }];
                });
                putKnob(fx.wet, 0.45f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Compressor: {
                putKnob(unit((fx.frequency + 60.f) / 60.f), 0.65f, @"THRESH", [NSString stringWithFormat:@"%.0fdB", fx.frequency], false, true, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = -60.f + 60.f * unit(v); }];
                });
                putKnob(unit((fx.depth - 1.f) / 19.f), 0.25f, @"RATIO", [NSString stringWithFormat:@"%.1f:1", fx.depth], false, false, ModTarget::FxDrive, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].depth = 1.f + 19.f * unit(v); }];
                });
                // Fixed symmetric -18..+18dB so 0dB is exact bipolar center 0.5!
                putKnob(unit((fx.gain + 18.f) / 36.f), 0.5f, @"GAIN", [NSString stringWithFormat:@"%+.1fdB", fx.gain], true, true, ModTarget::FxGain, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain = -18.f + 36.f * unit(v); }];
                });
                putKnob(fx.wet, 0.55f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                // Live Gain Reduction / 3-band OTT meter!
                NSRect mBox = box(kx + kw * 4 + 4, y + 12, 54, 58);
                panel(mBox, 0x0E1311, 0x28352E, 5);
                const int bands = fx.variant == 1 ? 3 : 1;
                constexpr const char* bLbl[3]{"L", "M", "H"};
                for (int b = 0; b < bands; ++b) {
                    const float gr = _plugin->fxGrTelemetry(static_cast<int>(idx), b);
                    const CGFloat bw = bands == 3 ? 11 : 24;
                    const CGFloat bx = bands == 3 ? (NSMinX(mBox) + 6 + b * 15) : (NSMidX(mBox) - 12);
                    const CGFloat barMax = 36;
                    panel(box(bx, NSMinY(mBox) + 6, bw, barMax), 0x1A231E, 0, 2);
                    const CGFloat fh = std::max<CGFloat>(1.5, gr * barMax);
                    fillRound(box(bx, NSMinY(mBox) + 6 + (barMax - fh), bw, fh), accent(b), nil, 2, 0);
                    label(bands == 3 ? [NSString stringWithUTF8String:bLbl[b]] : @"GR",
                          box(bx - 2, NSMaxY(mBox) - 14, bw + 4, 12), 7.5, rgb(0x7F9085), NSFontWeightBold, NSTextAlignmentCenter, true);
                }
                break;
            }
            case FxKind::EQ:
                putKnob(unit(std::log2(std::max(fx.frequency, 20.f) / 20.f) / 7.f), 0.4f, @"LO FRQ", fmtHz(fx.frequency), false, true, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = 20.f * std::exp2(7.f * unit(v)); }];
                });
                putKnob(unit((fx.gain + 18.f) / 36.f), 0.5f, @"LO GAIN", [NSString stringWithFormat:@"%+.1f", fx.gain], true, true, ModTarget::FxGain, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain = -18.f + 36.f * unit(v); }];
                });
                putKnob(unit(std::log2(std::max(fx.frequency2, 500.f) / 500.f) / 5.f), 0.6f, @"HI FRQ", fmtHz(fx.frequency2), false, false, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency2 = 500.f * std::exp2(5.f * unit(v)); }];
                });
                putKnob(unit((fx.gain2 + 18.f) / 36.f), 0.5f, @"HI GAIN", [NSString stringWithFormat:@"%+.1f", fx.gain2], true, false, ModTarget::FxGain, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain2 = -18.f + 36.f * unit(v); }];
                });
                putKnob(unit(fx.resonance), 0.35f, @"Q", [NSString stringWithFormat:@"%.1f", 0.65f + 5.f * fx.resonance * fx.resonance], false, true, ModTarget::FxResonance, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].resonance = unit(v); }];
                });
                break;
            case FxKind::Filter:
                putKnob(unit(fx.frequency), 0.65f, @"CUTOFF", fx.filter.mode == FilterMode::Formant ? fmtVowel(fx.frequency) : fmtHz(cutoffHz(fx.frequency)), false, true, ModTarget::FxFrequency, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].frequency = unit(v); }];
                });
                putKnob(unit(fx.resonance), 0.2f, @"RESO", fmtPct(fx.resonance), false, true, ModTarget::FxResonance, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].resonance = unit(v); }];
                });
                putKnob(unit(fx.drive), 0.f, @"DRIVE", fmtPct(fx.drive), false, true, ModTarget::FxDrive, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].drive = unit(v); }];
                });
                putKnob(fx.wet, 1.f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Width:
                putKnob(unit(fx.width / 2.f), 0.5f, @"WIDTH", fmtPct(fx.width), true, true, ModTarget::FxWidth, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].width = 2.f * unit(v); }];
                });
                putKnob(unit((fx.gain + 18.f) / 36.f), 0.5f, @"GAIN", [NSString stringWithFormat:@"%+.1f", fx.gain], true, true, ModTarget::FxGain, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].gain = -18.f + 36.f * unit(v); }];
                });
                putKnob(fx.wet, 1.f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
            case FxKind::Shift:
                putKnob(unit((fx.rate + 500.f) / 1000.f), 0.5f, @"SHIFT", [NSString stringWithFormat:@"%+.0fHz", fx.rate], true, true, ModTarget::FxRate, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].rate = -500.f + 1000.f * unit(v); }];
                });
                putKnob(fx.wet, 0.5f, @"MIX", fmtPct(fx.wet), false, true, ModTarget::FxWet, [self, idx](float v) {
                    [self mutatePatch:^(Patch& p) { if (idx < p.effects.size()) p.effects[idx].wet = unit(v); }];
                });
                break;
        }
    }
}

// =========================================================================
// TAB 2: MODULATION MATRIX (Full NSMenu for all Sources, Dests, FX & Aux!)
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

    const CGFloat hy = 114;
    label(@"#", box(28, hy, 28, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"SOURCE", box(62, hy, 130, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"TYPE", box(206, hy, 48, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentCenter, true);
    label(@"AMOUNT", box(268, hy, 280, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentCenter, true);
    label(@"DESTINATION", box(566, hy, 196, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"AUX SRC", box(774, hy, 130, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    stroke({24, hy + 16}, {1036, hy + 16}, rgb(0x2B3730));

    if (_patch->mods.empty()) {
        label(@"No modulation routes — click + Add Route or drag an LFO/ENV/Macro onto any knob",
              box(24, 310, 1012, 24), 13, rgb(0x76877D), NSFontWeightMedium, NSTextAlignmentCenter, false);
        return;
    }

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
        [self addButton:srcR action:[self, idx, srcR] {
            if (idx >= self->_patch->mods.size()) return;
            NSMenu* menu = [self buildSourceMenuCurrent:self->_patch->mods[idx].source includeNone:false onPick:^(int src) {
                [self mutatePatch:^(Patch& p) { if (idx < p.mods.size()) p.mods[idx].source = src; }];
            }];
            [self showMenu:menu at:NSMakePoint(NSMinX(srcR), NSMaxY(srcR) + 2)];
        }];

        NSRect dirR = box(206, ry + 4, 48, 22);
        drawPill(m.bipolar ? @"↔" : @"→", dirR, m.bipolar, NSPointInRect(_mouse, dirR), accent(2), 12);
        [self addButton:dirR action:[self, idx] {
            [self mutatePatch:^(Patch& p) { if (idx < p.mods.size()) p.mods[idx].bipolar = !p.mods[idx].bipolar; }];
        }];

        // Horizontal bipolar Amount bar + live activity indicator
        NSRect amtR = box(268, ry + 5, 280, 20);
        const float maxRange = (m.target == ModTarget::Pitch || m.target == ModTarget::Tuning) ? 24.f : 1.f;
        const float normAmt = unit(0.5f + 0.5f * std::clamp(m.amount / maxRange, -1.f, 1.f));
        panel(amtR, 0x0F1412, NSPointInRect(_mouse, amtR) ? 0x4A5E52 : 0x29352E, 5);
        const CGFloat midX = NSMidX(amtR);
        const CGFloat valX = NSMinX(amtR) + normAmt * NSWidth(amtR);
        const CGFloat bx0 = std::min(midX, valX), bx1 = std::max(midX, valX);
        if (bx1 - bx0 > 1.0)
            fillRound(box(bx0, NSMinY(amtR) + 3, bx1 - bx0, NSHeight(amtR) - 6), accent(0, 0.55), nil, 3, 0);
        // Live animated source telemetry tick inside amount bar
        if (m.source > 0) {
            const float sv = _plugin->sourceTelemetry(m.source);
            const float fade = (m.source >= 6 && m.source < 16) ? _plugin->lfoFadeTelemetry(m.source - 6) : 1.f;
            float av = m.aux > 0 ? _plugin->sourceTelemetry(m.aux) : 1.f;
            if (m.aux >= 6 && m.aux < 16) av *= _plugin->lfoFadeTelemetry(m.aux - 6);
            const float liveNorm = unit(0.5f + 0.5f * std::clamp(((m.bipolar ? 2.f * sv - 1.f : sv) * fade * m.amount * av) / maxRange, -1.f, 1.f));
            const CGFloat lx = NSMinX(amtR) + liveNorm * NSWidth(amtR);
            stroke({lx, NSMinY(amtR) + 2}, {lx, NSMaxY(amtR) - 2}, accent(1), 2.0);
        }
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
        }, false, ModTarget::Level, 0});

        NSRect dstR = box(566, ry + 4, 196, 22);
        drawPill(str(modDestName(m, _patch.get())), dstR, true, NSPointInRect(_mouse, dstR), accent(0), 9.8);
        [self addButton:dstR action:[self, idx, dstR] { [self showDestMenuForMod:idx at:dstR]; }];

        NSRect auxR = box(774, ry + 4, 128, 22);
        drawPill(m.aux ? str(modSourceName(m.aux)) : @"None", auxR, m.aux != 0, NSPointInRect(_mouse, auxR), accent(3), 9.5);
        [self addButton:auxR action:[self, idx, auxR] {
            if (idx >= self->_patch->mods.size()) return;
            NSMenu* menu = [self buildSourceMenuCurrent:self->_patch->mods[idx].aux includeNone:true onPick:^(int src) {
                [self mutatePatch:^(Patch& p) { if (idx < p.mods.size()) p.mods[idx].aux = src; }];
            }];
            [self showMenu:menu at:NSMakePoint(NSMinX(auxR), NSMaxY(auxR) + 2)];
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
// TAB 3: PRESET BROWSER (LIVE SEARCH + FAVORITES ★ + 32 FACTORY + SERUM)
// =========================================================================

- (void)drawPresetsTab
{
    panel(box(16, 72, 188, 476), 0x181F1C, 0x2E3A33, 10);
    label(@"CATEGORIES", box(28, 84, 160, 14), 9.5, rgb(0x88998E), NSFontWeightBold, NSTextAlignmentLeft, true);

    constexpr const char* cats[12]{
        "All Presets", "★ Favorites", "Factory Bank", "Bass", "Lead", "Pad", "Pluck", "Keys", "Brass", "Strings", "FX / Arp", "Folder / Serum"
    };
    for (int c = 0; c < 12; ++c) {
        NSRect cr = box(26, 102 + c * 24, 168, 21);
        drawPill([NSString stringWithUTF8String:cats[c]], cr, _presetCat == c, NSPointInRect(_mouse, cr),
                 c == 1 ? accent(4) : accent(0), 9.5);
        [self addButton:cr action:[self, c] {
            self->_presetCat = c;
            self->_presetScroll = 0;
            [self setNeedsDisplay:YES];
        }];
    }

    stroke({26, 394}, {194, 394}, rgb(0x2B3730));
    NSRect openB = box(26, 404, 168, 28);
    NSRect scanB = box(26, 438, 168, 28);
    NSRect saveB = box(26, 472, 168, 28);
    NSRect libB  = box(26, 506, 168, 28);
    drawSolidButton(@"Open Preset…", openB, true, NSPointInRect(_mouse, openB), 10.5);
    drawSolidButton(@"Scan Folder…", scanB, false, NSPointInRect(_mouse, scanB), 10.5);
    drawSolidButton(@"Save as .elxp…", saveB, false, NSPointInRect(_mouse, saveB), 10.5);
    drawSolidButton(@"Sample Library…", libB, false, NSPointInRect(_mouse, libB), 10.5);
    [self addButton:openB action:[self] { [self openPreset]; }];
    [self addButton:scanB action:[self] { [self scanPresetFolder]; }];
    [self addButton:saveB action:[self] { [self savePreset]; }];
    [self addButton:libB  action:[self] { [self chooseRoot]; }];

    // Right Preset List Table + Live Search Bar
    panel(box(214, 72, 830, 476), 0x181F1C, 0x2E3A33, 10);

    NSRect searchR = box(224, 80, 320, 24);
    panel(searchR, 0x0F1512, _searchFocused ? 0xC8F46B : (NSPointInRect(_mouse, searchR) ? 0x45584C : 0x2C3931), 6);
    NSString* sTxt = _searchQuery.empty()
        ? (_searchFocused ? @"Type to filter presets…|" : @"⌕ Search presets by name or tag…")
        : (_searchFocused ? [str(_searchQuery) stringByAppendingString:@"|"] : str(_searchQuery));
    label(sTxt, box(NSMinX(searchR) + 8, NSMinY(searchR) + 4, NSWidth(searchR) - 34, 16), 10.5,
          _searchQuery.empty() && !_searchFocused ? rgb(0x6D7E74) : rgb(0xEDF4EC), NSFontWeightMedium, NSTextAlignmentLeft, false);
    [self addButton:searchR action:[self] {
        self->_searchFocused = true;
        [self.window makeFirstResponder:self];
        [self setNeedsDisplay:YES];
    }];
    if (!_searchQuery.empty()) {
        NSRect clrR = box(NSMaxX(searchR) - 22, NSMinY(searchR) + 3, 18, 18);
        drawPill(@"×", clrR, false, NSPointInRect(_mouse, clrR), accent(5), 10);
        [self addButton:clrR action:[self] {
            self->_searchQuery.clear();
            self->_presetScroll = 0;
            [self setNeedsDisplay:YES];
        }];
    }

    const auto items = [self browserItems];
    label([NSString stringWithFormat:@"%zu matches  ·  %zu favorites", items.size(), _favorites.size()],
          box(560, 84, 470, 14), 9.5, rgb(0x7B8C81), NSFontWeightMedium, NSTextAlignmentRight, true);

    const CGFloat hy = 110;
    label(@"★", box(228, hy, 20, 14), 9.5, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentCenter, true);
    label(@"PRESET", box(252, hy, 226, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"CATEGORY", box(490, hy, 95, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"FORMAT", box(595, hy, 85, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    label(@"DESCRIPTION / NOTES", box(690, hy, 340, 14), 9, rgb(0x7C8D82), NSFontWeightBold, NSTextAlignmentLeft, true);
    stroke({224, hy + 16}, {1034, hy + 16}, rgb(0x2B3730));

    if (items.empty()) {
        label(@"No matching presets — clear search or click Scan Folder… to index Serum / .elxp banks",
              box(224, 290, 810, 24), 12.5, rgb(0x76877D), NSFontWeightMedium, NSTextAlignmentCenter, false);
        return;
    }

    const int total = static_cast<int>(items.size());
    const int maxVis = 12;
    _presetScroll = std::clamp(_presetScroll, 0, std::max(0, total - maxVis));
    const int visible = std::min(maxVis, total - _presetScroll);

    for (int r = 0; r < visible; ++r) {
        const auto& item = items[_presetScroll + r];
        const CGFloat ry = 132 + r * 32;
        NSRect rowR = box(222, ry, 814, 29);
        const bool selected = (item.factory && item.factoryIndex == _activeFactoryIndex && _patch->format == 3 && _patch->origin.empty()) ||
                              (!item.factory && !item.path.empty() && item.path == _patch->origin);
        const bool hover = NSPointInRect(_mouse, rowR);
        const bool isFav = _favorites.find(item.key) != _favorites.end();

        if (selected) fillRound(rowR, accent(0, 0.16), accent(0, 0.75), 6, 1.0);
        else if (hover) panel(rowR, 0x222C26, 0x38493F, 6);
        else if (r % 2 == 1) panel(rowR, 0x151B18, 0, 5);

        NSRect starR = box(226, ry + 4, 22, 21);
        label(isFav ? @"★" : @"☆", starR, 12.5, isFav ? accent(4) : rgb(0x5A6A60), NSFontWeightBold, NSTextAlignmentCenter, false);
        label(str(item.name), box(252, ry + 6, 228, 16), 11.5,
              selected ? accent(0) : rgb(0xEAEFE8), selected ? NSFontWeightBold : NSFontWeightMedium, NSTextAlignmentLeft, false);
        label(str(item.category), box(490, ry + 7, 92, 14), 10, rgb(0x9EAE9F), NSFontWeightMedium, NSTextAlignmentLeft, true);

        NSColor* tagCol = item.formatTag == "FACTORY" ? accent(0) :
                          item.formatTag == "SERUM 2" ? accent(1) :
                          item.formatTag == "SERUM 1" ? accent(4) : accent(2);
        label(str(item.formatTag), box(595, ry + 7, 82, 14), 9.5, tagCol, NSFontWeightBold, NSTextAlignmentLeft, true);
        label(str(item.desc), box(690, ry + 7, 336, 14), 10, rgb(0x88998E), NSFontWeightRegular, NSTextAlignmentLeft, false);

        // Register row click first, then star button on top (reverse hit order)
        [self addButton:rowR action:[self, item] {
            self->_searchFocused = false;
            if (item.factory) [self loadFactoryAt:item.factoryIndex];
            else if (!item.path.empty()) [self loadURL:[NSURL fileURLWithPath:str(item.path.string())]];
        }];
        [self addButton:starR action:[self, key = item.key] {
            if (self->_favorites.count(key)) self->_favorites.erase(key);
            else self->_favorites.insert(key);
            [self saveFavorites];
            [self setNeedsDisplay:YES];
        }];
    }

    label([NSString stringWithFormat:@"Showing %d–%d of %d presets (scroll with mouse wheel · click ★ to favorite)",
           _presetScroll + 1, _presetScroll + visible, total],
          box(228, 526, 660, 14), 9, rgb(0x76877D), NSFontWeightMedium, NSTextAlignmentLeft, true);
}

// =========================================================================
// BOTTOM PERFORMANCE DOCK (MACROS + WHEELS + KEYBOARD + STATUS)
// =========================================================================

- (void)drawPerformanceDock
{
    panel(box(16, 556, 1028, 54), 0x161D1A, 0x2B3730, 8);
    for (int m = 0; m < 8; ++m) {
        const CGFloat mx = 22 + m * 127;
        const ParamID pid = static_cast<ParamID>(Macro1 + m);
        const float v = static_cast<float>(_plugin->getParamNormalized(pid));
        NSRect mr = box(mx, 560, 122, 46);
        NSRect lblR = box(mx + 2, 562, 82, 16);
        NSRect dragR = box(mx, 578, 122, 28);
        const bool hover = NSPointInRect(_mouse, mr);

        NSString* mName = str(_patch->macroNames[m].empty() ? ("Macro " + std::to_string(m + 1)) : _patch->macroNames[m]);
        label(mName, box(mx + 4, 564, 80, 13), 9.5, rgb(hover ? 0xEAF2E8 : 0xA8B6AC), NSFontWeightBold, NSTextAlignmentLeft, true);
        label(fmtPct(v), box(mx + 82, 564, 36, 13), 9.5, accent(m % 3), NSFontWeightSemibold, NSTextAlignmentRight, true);

        // Dragging the Macro label assigns it to any knob!
        [self addModSourceButton:lblR source:(25 + m) action:nullptr];

        NSRect rail = box(mx + 4, 586, 114, 7);
        panel(rail, 0x26322B, 0, 3.5);
        if (v > 0.005f) fillRound(box(NSMinX(rail), NSMinY(rail), NSWidth(rail) * v, 7), accent(m % 3), nil, 3.5, 0);
        NSBezierPath* thumb = [NSBezierPath bezierPathWithOvalInRect:box(NSMinX(rail) + NSWidth(rail) * v - 5, NSMinY(rail) - 1.5, 10, 10)];
        [rgb(0xEFF6ED) setFill]; [thumb fill];

        _drags.push_back({dragR, v, _patch->macros[m], true, pid, [self, pid](float next) {
            self->_plugin->editParam(pid, next);
        }, false, ModTarget::Level, 0});
    }

    auto drawWheel = [&](NSRect r, ParamID pid, NSString* lbl, bool bipolar, NSColor* col) {
        const float v = static_cast<float>(_plugin->getParamNormalized(pid));
        panel(r, 0x131916, NSPointInRect(_mouse, r) ? 0x46584D : 0x2B362F, 5);
        const CGFloat barY = NSMaxY(r) - 14 - v * (NSHeight(r) - 20);
        fillRound(box(NSMinX(r) + 4, barY - 3, NSWidth(r) - 8, 6), col, nil, 2.5, 0);
        label(lbl, box(NSMinX(r), NSMaxY(r) - 12, NSWidth(r), 11), 8, rgb(0x88998E), NSFontWeightBold, NSTextAlignmentCenter, true);
        _drags.push_back({r, v, bipolar ? 0.5f : 0.f, false, pid, [self, pid](float next) {
            self->_plugin->editParam(pid, next);
        }, false, ModTarget::Level, 0});
    };
    drawWheel(box(16, 616, 28, 54), PitchBend, @"PB", true, accent(0));
    drawWheel(box(48, 616, 28, 54), ModWheel, @"MW", false, accent(1));

    // 4-Octave Playable Keyboard (highlights mouse + QWERTY polyphonic notes!)
    for (int i = 0; i < 28; ++i) {
        const int key = 36 + (i / 7) * 12 + whites[i % 7];
        const bool lit = (key == _playing) || (_qwertyNotes.count(key) > 0);
        panel(whiteKey(i), lit ? 0xC8F46B : 0xD7DFD4, 0, 2.5);
        if (i % 7 == 0) {
            label([NSString stringWithFormat:@"C%d", 2 + i / 7], NSOffsetRect(whiteKey(i), 0, 38),
                  8.5, rgb(0x455348), NSFontWeightBold, NSTextAlignmentCenter, true);
        }
    }
    for (int i = 0; i < 28; ++i) {
        if (blacks[i % 7] < 0) continue;
        const int key = 36 + (i / 7) * 12 + blacks[i % 7];
        const bool lit = (key == _playing) || (_qwertyNotes.count(key) > 0);
        panel(blackKey(i), lit ? 0xA8D94A : 0x19231D, 0x0E1410, 2.0);
    }

    // Footer Status Strip
    NSString* info = _status;
    if (!info) {
        info = [NSString stringWithFormat:@"Voices %d/%d  ·  %zu mods  ·  %zu FX  ·  QWERTY Oct C%d (Z/X)  ·  Right-click knobs to mod",
                _voices, _patch->polyphony, _patch->mods.size(), _patch->effects.size(), _qwertyOctave];
    }
    label(info, box(18, 681, 686, 16), 9.2, rgb(0x88998E), NSFontWeightMedium, NSTextAlignmentLeft, true);

    NSRect initR = box(712, 677, 52, 21);
    NSRect logR  = box(770, 677, 84, 21);
    NSRect libR  = box(860, 677, 126, 21);
    drawPill(@"Init", initR, false, NSPointInRect(_mouse, initR), accent(0), 9.5);
    drawPill(@"Import log", logR, false, NSPointInRect(_mouse, logR), accent(1), 9.5);
    drawPill(@"Sample library…", libR, false, NSPointInRect(_mouse, libR), accent(0), 9.5);
    [self addButton:initR action:[self] {
        [self pushUndoSnapshot];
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
    _filterGraphRect = NSZeroRect;
    _envGraphRect = NSZeroRect;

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

    // Floating badge while dragging a modulator source onto a knob
    if (_modDragSource > 0) {
        NSRect badge = box(_mouse.x + 10, _mouse.y - 12, 86, 22);
        fillRound(badge, rgb(0x16241D, 0.94), accent(1), 6, 1.5);
        label(str(modSourceName(_modDragSource)), box(NSMinX(badge) + 4, NSMinY(badge) + 4, NSWidth(badge) - 8, 14),
              9.5, accent(1), NSFontWeightBold, NSTextAlignmentCenter, true);
    }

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
                [self pushUndoSnapshot];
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
        self->_presetCat = 11;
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
            self->_activeFactoryIndex = -1; // Fixed double selection bug!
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
// MOUSE / RIGHT-CLICK / KEYBOARD (QWERTY + UNDO + SEARCH) / SCROLL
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
    const int li = std::clamp(_selLfo, 0, 7);

    if (_lfoGrid > 0) {
        // Snap step-sequencer painting!
        const int step = std::clamp(static_cast<int>(std::floor(xn * _lfoGrid)), 0, _lfoGrid - 1);
        const int lo = step * 256 / _lfoGrid;
        const int hi = std::min(255, (step + 1) * 256 / _lfoGrid - 1);
        [self mutatePatch:^(Patch& patch) {
            auto& c = patch.lfos[li].curve;
            for (int k = lo; k <= hi; ++k) c[k] = yn;
        }];
        return;
    }

    const int idx = std::clamp(static_cast<int>(std::lround(xn * 255.f)), 0, 255);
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

- (void)dragFilterXYAt:(NSPoint)p
{
    if (NSIsEmptyRect(_filterGraphRect)) return;
    const CGFloat pad = 6;
    const float cut = unit(static_cast<float>((p.x - (NSMinX(_filterGraphRect) + pad)) / (NSWidth(_filterGraphRect) - pad * 2)));
    const float reso = unit(static_cast<float>((NSMaxY(_filterGraphRect) - pad - p.y) / (NSHeight(_filterGraphRect) - pad * 2)));
    const int fi = std::clamp(_selFilter, 0, 1);
    if (fi == 0) {
        [self syncTrimParam:Cutoff];
        [self syncTrimParam:Resonance];
    }
    [self mutatePatch:^(Patch& patch) {
        patch.filters[fi].cut = cut;
        patch.filters[fi].resonance = reso;
        patch.filters[fi].enabled = true;
    }];
}

- (void)rightMouseDown:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    for (int i = static_cast<int>(_buttons.size()) - 1; i >= 0; --i) {
        if (NSPointInRect(p, _buttons[i].rect) && _buttons[i].onRightClick) {
            auto fn = _buttons[i].onRightClick;
            fn();
            return;
        }
    }
    for (int i = static_cast<int>(_drags.size()) - 1; i >= 0; --i) {
        if (NSPointInRect(p, _drags[i].rect)) {
            [self showKnobContextMenu:_drags[i] at:p];
            return;
        }
    }
}

- (void)mouseDown:(NSEvent*)event
{
    [self.window makeFirstResponder:self];
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    _searchFocused = false;
    _scrollAccum = 0;

    // Interactive LFO freehand / step-grid drawing
    if (_tab == 0 && !NSIsEmptyRect(_lfoCanvasRect) && NSPointInRect(p, _lfoCanvasRect)) {
        [self pushUndoSnapshot];
        _undoBatchActive = true;
        _drawingLfo = true;
        _lastLfoIdx = -1;
        [self paintLfoAt:p];
        return;
    }

    // Interactive Filter XY Graph
    if (_tab == 0 && !NSIsEmptyRect(_filterGraphRect) && NSPointInRect(p, _filterGraphRect)) {
        [self pushUndoSnapshot];
        _undoBatchActive = true;
        _draggingFilterXY = true;
        [self dragFilterXYAt:p];
        return;
    }

    // Interactive Envelope Curve Tension Graph
    if (_tab == 0 && !NSIsEmptyRect(_envGraphRect) && NSPointInRect(p, _envGraphRect)) {
        const float relX = static_cast<float>((p.x - NSMinX(_envGraphRect)) / std::max<CGFloat>(1.0, NSWidth(_envGraphRect)));
        const int seg = relX < 0.30f ? 1 : relX < 0.72f ? 2 : 3;
        const int ei = std::clamp(_selEnv, 0, 3);
        if (event.clickCount > 1) {
            [self mutatePatch:^(Patch& patch) {
                if (seg == 1) patch.env[ei].attackCurve = 1.f;
                else if (seg == 2) patch.env[ei].decayCurve = 2.f;
                else patch.env[ei].releaseCurve = 2.f;
            }];
            return;
        }
        [self pushUndoSnapshot];
        _undoBatchActive = true;
        _draggingEnvCurve = seg;
        _dragOrigin = p;
        const auto& e = _patch->env[ei];
        _envCurveStart = seg == 1 ? e.attackCurve : seg == 2 ? e.decayCurve : e.releaseCurve;
        return;
    }

    // Playable keyboard
    if (auto key = [self keyAt:p]; key >= 0) {
        [self playKey:key];
        return;
    }

    // Buttons (reverse order for top-most hit; supports drag-to-mod pills!)
    for (int i = static_cast<int>(_buttons.size()) - 1; i >= 0; --i) {
        if (NSPointInRect(p, _buttons[i].rect)) {
            if (_buttons[i].modDragSource > 0) {
                _pendingModSource = _buttons[i].modDragSource;
                _modDragStart = p;
                _pendingModClick = _buttons[i].onClick;
                return;
            }
            auto fn = _buttons[i].onClick;
            if (fn) fn();
            return;
        }
    }

    // Knobs / Sliders / Numeric Drags (stores a safe copy of DragHit!)
    for (int i = static_cast<int>(_drags.size()) - 1; i >= 0; --i) {
        if (!NSPointInRect(p, _drags[i].rect)) continue;
        const DragHit d = _drags[i];
        if (d.vstParam < ParamCount) _plugin->beginParam(d.vstParam);
        if (event.clickCount > 1) {
            if (d.onChange) d.onChange(d.resetValue);
            if (d.vstParam < ParamCount) _plugin->endParam(d.vstParam);
            return;
        }
        if (d.vstParam >= ParamCount) {
            [self pushUndoSnapshot];
            _undoBatchActive = true;
        }
        _activeDragHit = d;
        _dragOrigin = p;
        const bool fine = (event.modifierFlags & NSEventModifierFlagShift) != 0;
        if (d.horizontal && !fine) {
            const float next = unit(static_cast<float>((p.x - NSMinX(d.rect)) / std::max<CGFloat>(1.0, NSWidth(d.rect))));
            _dragStartVal = next;
            if (d.onChange) d.onChange(next);
        } else {
            _dragStartVal = d.initialValue;
        }
        return;
    }
}

- (void)mouseDragged:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    _mouse = p;

    if (_pendingModSource > 0) {
        const CGFloat dist = std::hypot(p.x - _modDragStart.x, p.y - _modDragStart.y);
        if (dist > 8.0) {
            _modDragSource = _pendingModSource;
            _pendingModSource = 0;
            _pendingModClick = nullptr;
            [self setNeedsDisplay:YES];
        }
        return;
    }
    if (_modDragSource > 0) {
        [self setNeedsDisplay:YES];
        return;
    }
    if (_drawingLfo) {
        [self paintLfoAt:p];
        return;
    }
    if (_draggingFilterXY) {
        [self dragFilterXYAt:p];
        return;
    }
    if (_draggingEnvCurve > 0) {
        const int ei = std::clamp(_selEnv, 0, 3);
        const int seg = _draggingEnvCurve;
        const float delta = static_cast<float>((p.y - _dragOrigin.y) / 45.0);
        const float nextCurve = std::clamp(_envCurveStart * std::exp2(delta), 0.15f, 8.f);
        [self mutatePatch:^(Patch& patch) {
            if (seg == 1) patch.env[ei].attackCurve = nextCurve;
            else if (seg == 2) patch.env[ei].decayCurve = nextCurve;
            else patch.env[ei].releaseCurve = nextCurve;
        }];
        return;
    }
    if (_playing >= 0) {
        if (auto key = [self keyAt:p]; key >= 0) [self playKey:key];
        return;
    }
    if (_activeDragHit) {
        const DragHit d = *_activeDragHit;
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
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    _undoBatchActive = false;
    _drawingLfo = false;
    _draggingFilterXY = false;
    _draggingEnvCurve = 0;
    _lastLfoIdx = -1;

    if (_pendingModSource > 0) {
        auto fn = _pendingModClick;
        _pendingModSource = 0;
        _pendingModClick = nullptr;
        if (fn) fn();
    }
    if (_modDragSource > 0) {
        const int src = _modDragSource;
        _modDragSource = 0;
        for (int i = static_cast<int>(_drags.size()) - 1; i >= 0; --i) {
            if (_drags[i].hasModTarget && NSPointInRect(p, _drags[i].rect)) {
                [self assignModSource:src toTarget:_drags[i].modTarget index:_drags[i].modIndex];
                break;
            }
        }
        [self setNeedsDisplay:YES];
    }
    if (_playing >= 0) [self playKey:-1];
    if (_activeDragHit) {
        const DragHit d = *_activeDragHit;
        _activeDragHit.reset();
        if (d.vstParam == PitchBend && d.onChange) d.onChange(0.5f);
        if (d.vstParam < ParamCount) _plugin->endParam(d.vstParam);
    }
}

- (void)scrollWheel:(NSEvent*)event
{
    const auto p = [self convertPoint:event.locationInWindow fromView:nil];
    const CGFloat dy = event.scrollingDeltaY;
    if (std::abs(dy) < 0.001) return;

    auto listScrollStep = [&]() -> int {
        if (!event.hasPreciseScrollingDeltas) return dy < 0 ? 1 : -1;
        _scrollAccum += dy;
        int steps = 0;
        while (_scrollAccum <= -18.0) { _scrollAccum += 18.0; ++steps; }
        while (_scrollAccum >=  18.0) { _scrollAccum -= 18.0; --steps; }
        return steps;
    };

    if (_tab == 3 && NSPointInRect(p, box(214, 72, 830, 476))) {
        const int s = listScrollStep();
        if (s != 0) { _presetScroll += s; [self setNeedsDisplay:YES]; }
        return;
    }
    if (_tab == 2 && NSPointInRect(p, box(16, 72, 1028, 476))) {
        const int s = listScrollStep();
        if (s != 0) { _matrixScroll += s; [self setNeedsDisplay:YES]; }
        return;
    }
    if (_tab == 1 && NSPointInRect(p, box(16, 118, 1028, 430))) {
        const int s = listScrollStep();
        if (s != 0) { _fxScroll += s; [self setNeedsDisplay:YES]; }
        return;
    }

    const bool fine = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    const float delta = event.hasPreciseScrollingDeltas
        ? static_cast<float>(dy * (fine ? 0.0005 : 0.0022))
        : static_cast<float>((dy > 0 ? 1 : -1) * (fine ? 0.003 : 0.015));

    for (int i = static_cast<int>(_drags.size()) - 1; i >= 0; --i) {
        if (!NSPointInRect(p, _drags[i].rect)) continue;
        const DragHit d = _drags[i];
        const float next = unit(d.initialValue + delta);
        if (d.vstParam < ParamCount) _plugin->beginParam(d.vstParam);
        if (d.onChange) d.onChange(next);
        if (d.vstParam < ParamCount) _plugin->endParam(d.vstParam);
        return;
    }
}

// QWERTY polyphonic keyboard + Cmd+Z Undo/Redo + Live Preset Search typing!
- (int)qwertyNoteForChars:(NSString*)chars
{
    if (chars.length == 0) return -1;
    unichar c = std::tolower([chars characterAtIndex:0]);
    static const std::unordered_map<unichar, int> map{
        {'a', 0}, {'w', 1}, {'s', 2}, {'e', 3}, {'d', 4}, {'f', 5}, {'t', 6},
        {'g', 7}, {'y', 8}, {'h', 9}, {'u', 10}, {'j', 11}, {'k', 12},
        {'o', 13}, {'l', 14}, {'p', 15}, {';', 16}
    };
    auto it = map.find(c);
    if (it == map.end()) return -1;
    return std::clamp((_qwertyOctave + 1) * 12 + it->second, 0, 127);
}

- (void)keyDown:(NSEvent*)event
{
    const bool cmd = (event.modifierFlags & NSEventModifierFlagCommand) != 0;
    const bool shift = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    NSString* chars = event.charactersIgnoringModifiers;
    if (cmd && chars.length > 0 && std::tolower([chars characterAtIndex:0]) == 'z') {
        if (shift) [self redoPatch]; else [self undoPatch];
        return;
    }
    if (_tab == 3 && _searchFocused) {
        if (event.keyCode == 51) { // Backspace
            if (!_searchQuery.empty()) { _searchQuery.pop_back(); _presetScroll = 0; [self setNeedsDisplay:YES]; }
            return;
        }
        if (event.keyCode == 53 || event.keyCode == 36) { // Esc / Enter
            _searchFocused = false;
            [self setNeedsDisplay:YES];
            return;
        }
        if (event.characters.length > 0) {
            unichar ch = [event.characters characterAtIndex:0];
            if (ch >= 32 && ch < 127 && _searchQuery.size() < 40) {
                _searchQuery.push_back(static_cast<char>(ch));
                _presetScroll = 0;
                [self setNeedsDisplay:YES];
                return;
            }
        }
        return;
    }
    if (event.isARepeat || cmd) return;
    if (chars.length > 0) {
        const unichar c = std::tolower([chars characterAtIndex:0]);
        if (c == 'z') { _qwertyOctave = std::max(1, _qwertyOctave - 1); [self setNeedsDisplay:YES]; return; }
        if (c == 'x') { _qwertyOctave = std::min(6, _qwertyOctave + 1); [self setNeedsDisplay:YES]; return; }
        const int note = [self qwertyNoteForChars:chars];
        if (note >= 0 && !_qwertyKeyMap.count(c)) {
            _qwertyKeyMap[c] = note;
            if (_qwertyNotes.insert(note).second) _plugin->preview(note, true);
            [self setNeedsDisplay:YES];
        }
    }
}

- (void)keyUp:(NSEvent*)event
{
    NSString* chars = event.charactersIgnoringModifiers;
    if (chars.length == 0) return;
    const unichar c = std::tolower([chars characterAtIndex:0]);
    auto it = _qwertyKeyMap.find(c);
    if (it != _qwertyKeyMap.end()) {
        const int note = it->second;
        _qwertyKeyMap.erase(it);
        bool stillHeld = false;
        for (const auto& kv : _qwertyKeyMap) if (kv.second == note) { stillHeld = true; break; }
        if (!stillHeld && _qwertyNotes.erase(note)) {
            _plugin->preview(note, false);
            [self setNeedsDisplay:YES];
        }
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
