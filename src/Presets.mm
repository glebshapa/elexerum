#import <Foundation/Foundation.h>
#include "Model.hpp"
#include <zlib.h>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace elexerum {
namespace {

NSString* ns(const std::string& s) {
    return [NSString stringWithUTF8String:s.c_str()] ?: @"";
}
std::string cpp(id value, const std::string& fallback = {}) {
    if (![value isKindOfClass:[NSString class]]) return fallback;
    const char* raw = [(NSString*)value UTF8String];
    return raw ? std::string(raw) : fallback;
}
float num(NSDictionary* d, NSString* key, float fallback = 0.f) {
    id v = d[key];
    if (![v isKindOfClass:[NSNumber class]]) return fallback;
    const float f = [(NSNumber*)v floatValue];
    return std::isfinite(f) ? f : fallback;
}
int integer(NSDictionary* d, NSString* key, int fallback = 0) {
    id v = d[key];
    return [v isKindOfClass:[NSNumber class]] ? [(NSNumber*)v intValue] : fallback;
}
bool flag(NSDictionary* d, NSString* key, bool fallback = false) {
    id v = d[key];
    return [v isKindOfClass:[NSNumber class]] ? [(NSNumber*)v boolValue] : fallback;
}

NSDictionary* filterToDict(const Filter& f) {
    return @{
        @"enabled": @(f.enabled),
        @"mode": @(static_cast<int>(f.mode)),
        @"stages": @(f.stages),
        @"cut": @(f.cut),
        @"resonance": @(f.resonance),
        @"drive": @(f.drive),
        @"wet": @(f.wet),
        @"keytrack": @(f.keytrack),
    };
}

Filter filterFromDict(NSDictionary* d) {
    Filter f;
    if (![d isKindOfClass:[NSDictionary class]]) return f;
    f.enabled = flag(d, @"enabled", false);
    f.mode = static_cast<FilterMode>(std::clamp(integer(d, @"mode", 0), 0, 7));
    f.stages = std::clamp(integer(d, @"stages", 1), 1, 2);
    f.cut = unit(num(d, @"cut", 0.65f));
    f.resonance = unit(num(d, @"resonance", 0.1f));
    f.drive = unit(num(d, @"drive", 0.f));
    f.wet = unit(num(d, @"wet", 1.f));
    f.keytrack = unit(num(d, @"keytrack", 0.f));
    return f;
}

NSString* encodeCustomTable(const Table& table) {
    if (table.frames <= 0 || table.frames > 256) return nil;
    const auto& raw = table.bands[0];
    const size_t expected = static_cast<size_t>(table.frames) * cycleSize;
    if (raw.size() < expected) return nil;
    // Quantize to signed 16-bit normalized [-4..+4] -> compact & high precision (~90dB SNR), then zlib compress
    std::vector<std::int16_t> pcm(expected);
    for (size_t i = 0; i < expected; ++i) {
        const float clamped = std::clamp(raw[i], -4.f, 4.f) * 0.25f;
        pcm[i] = static_cast<std::int16_t>(std::lround(clamped * 32767.f));
    }
    const uLongf srcBytes = static_cast<uLongf>(pcm.size() * sizeof(std::int16_t));
    uLongf dstBytes = compressBound(srcBytes);
    std::vector<std::uint8_t> compressed(dstBytes);
    if (compress2(compressed.data(), &dstBytes,
                  reinterpret_cast<const Bytef*>(pcm.data()), srcBytes, 6) != Z_OK)
        return nil;
    NSData* data = [NSData dataWithBytes:compressed.data() length:dstBytes];
    return [data base64EncodedStringWithOptions:0];
}

std::shared_ptr<const Table> decodeCustomTable(NSString* b64, int frames) {
    if (![b64 isKindOfClass:[NSString class]] || b64.length == 0 || frames <= 0 || frames > 256) return {};
    NSData* compressed = [[NSData alloc] initWithBase64EncodedString:b64 options:NSDataBase64DecodingIgnoreUnknownCharacters];
    if (!compressed || compressed.length == 0) return {};
    const size_t expected = static_cast<size_t>(frames) * cycleSize;
    uLongf dstBytes = static_cast<uLongf>(expected * sizeof(std::int16_t));
    std::vector<std::int16_t> pcm(expected);
    if (uncompress(reinterpret_cast<Bytef*>(pcm.data()), &dstBytes,
                   static_cast<const Bytef*>(compressed.bytes), static_cast<uLong>(compressed.length)) != Z_OK ||
        dstBytes != expected * sizeof(std::int16_t))
        return {};
    std::vector<float> samples(expected);
    constexpr float scale = 4.f / 32767.f;
    for (size_t i = 0; i < expected; ++i) samples[i] = static_cast<float>(pcm[i]) * scale;
    return makeTable(std::move(samples));
}

} // namespace

std::vector<std::uint8_t> serializeElxp(const Patch& p, bool embedCustomTables)
{
    @autoreleasepool {
        NSMutableArray* oscs = [NSMutableArray arrayWithCapacity:5];
        for (int i = 0; i < 5; ++i) {
            const auto& o = p.osc[i];
            NSMutableArray* warps = [NSMutableArray arrayWithCapacity:2];
            for (int w = 0; w < 2; ++w) {
                [warps addObject:@{
                    @"mode": @(static_cast<int>(o.warps[w].mode)),
                    @"source": @(o.warps[w].source),
                    @"amount": @(o.warps[w].amount),
                }];
            }
            NSString* wtId = o.builtinTableIndex >= 0 && o.builtinTableIndex < builtinTableCount
                ? [NSString stringWithUTF8String:builtinTableInfo(o.builtinTableIndex).id]
                : @"";
            NSMutableDictionary* oscDict = [NSMutableDictionary dictionaryWithDictionary:@{
                @"enabled": @(o.enabled),
                @"tracking": @(o.tracking),
                @"loop": @(o.loop),
                @"pingPong": @(o.pingPong),
                @"pink": @(o.pink),
                @"kind": @(static_cast<int>(o.kind)),
                @"level": @(o.level),
                @"pan": @(o.pan),
                @"pitch": @(o.pitch),
                @"phase": @(o.phase),
                @"randomPhase": @(o.randomPhase),
                @"position": @(o.position),
                @"detune": @(o.detune),
                @"width": @(o.width),
                @"blend": @(o.blend),
                @"range": @(o.range),
                @"filter1": @(o.filter1),
                @"filter2": @(o.filter2),
                @"direct": @(o.direct),
                @"start": @(o.start),
                @"loopStart": @(o.loopStart),
                @"loopEnd": @(o.loopEnd),
                @"scan": @(o.scan),
                @"density": @(o.density),
                @"grainLength": @(o.grainLength),
                @"grainJitter": @(o.grainJitter),
                @"grainPan": @(o.grainPan),
                @"unison": @(o.unison),
                @"root": @(o.root),
                @"stack": @(o.stack),
                @"builtinTable": wtId,
                @"label": ns(o.label),
                @"warps": warps,
            }];
            if (embedCustomTables && i < 3 && o.builtinTableIndex < 0 && o.table && o.table->frames > 0) {
                if (NSString* encoded = encodeCustomTable(*o.table)) {
                    oscDict[@"customTableFrames"] = @(o.table->frames);
                    oscDict[@"customTableData"] = encoded;
                }
            }
            [oscs addObject:oscDict];
        }

        NSMutableArray* envs = [NSMutableArray arrayWithCapacity:4];
        for (int i = 0; i < 4; ++i) {
            const auto& e = p.env[i];
            [envs addObject:@{
                @"attack": @(e.attack),
                @"hold": @(e.hold),
                @"decay": @(e.decay),
                @"sustain": @(e.sustain),
                @"release": @(e.release),
                @"attackCurve": @(e.attackCurve),
                @"decayCurve": @(e.decayCurve),
                @"releaseCurve": @(e.releaseCurve),
            }];
        }

        NSMutableArray* filters = [NSMutableArray arrayWithCapacity:2];
        for (int i = 0; i < 2; ++i) [filters addObject:filterToDict(p.filters[i])];

        NSMutableArray* lfos = [NSMutableArray arrayWithCapacity:10];
        for (int i = 0; i < 10; ++i) {
            const auto& l = p.lfos[i];
            // Store full 256 samples for lossless sharp step sequences
            NSMutableArray* curve = [NSMutableArray arrayWithCapacity:l.curve.size()];
            for (size_t k = 0; k < l.curve.size(); ++k) {
                [curve addObject:@(std::round(l.curve[k] * 10000.f) / 10000.f)];
            }
            [lfos addObject:@{
                @"synced": @(l.synced),
                @"oneShot": @(l.oneShot),
                @"free": @(l.free),
                @"rate": @(l.rate),
                @"phase": @(l.phase),
                @"delay": @(l.delay),
                @"rise": @(l.rise),
                @"curve": curve,
            }];
        }

        NSMutableArray* macros = [NSMutableArray arrayWithCapacity:8];
        for (int i = 0; i < 8; ++i) {
            [macros addObject:@{
                @"value": @(p.macros[i]),
                @"name": ns(p.macroNames[i]),
            }];
        }

        NSMutableArray* mods = [NSMutableArray arrayWithCapacity:p.mods.size()];
        for (const auto& m : p.mods) {
            [mods addObject:@{
                @"source": @(m.source),
                @"aux": @(m.aux),
                @"index": @(m.index),
                @"target": @(static_cast<int>(m.target)),
                @"amount": @(m.amount),
                @"bipolar": @(m.bipolar),
            }];
        }

        NSMutableArray* effects = [NSMutableArray arrayWithCapacity:p.effects.size()];
        for (const auto& fx : p.effects) {
            [effects addObject:@{
                @"kind": @(static_cast<int>(fx.kind)),
                @"variant": @(fx.variant),
                @"enabled": @(fx.enabled),
                @"wet": @(fx.wet),
                @"drive": @(fx.drive),
                @"time": @(fx.time),
                @"timeR": @(fx.timeR),
                @"rate": @(fx.rate),
                @"feedback": @(fx.feedback),
                @"depth": @(fx.depth),
                @"frequency": @(fx.frequency),
                @"resonance": @(fx.resonance),
                @"gain": @(fx.gain),
                @"frequency2": @(fx.frequency2),
                @"gain2": @(fx.gain2),
                @"width": @(fx.width),
                @"damp": @(fx.damp),
                @"preDelay": @(fx.preDelay),
                @"sync": @(fx.sync),
                @"filter": filterToDict(fx.filter),
            }];
        }

        NSDictionary* root = @{
            @"format": @"ElexerumPreset",
            @"version": @2,
            @"name": ns(p.name),
            @"author": ns(p.author),
            @"category": ns(p.category),
            @"master": @(p.master),
            @"tuning": @(p.tuning),
            @"polyphony": @(p.polyphony),
            @"legato": @(p.legato),
            @"serialFilters": @(p.serialFilters),
            @"glideAlways": @(p.glideAlways),
            @"glide": @(p.glide),
            @"bendUp": @(p.bendUp),
            @"bendDown": @(p.bendDown),
            @"osc": oscs,
            @"env": envs,
            @"filters": filters,
            @"lfos": lfos,
            @"macros": macros,
            @"mods": mods,
            @"effects": effects,
        };

        NSError* error = nil;
        NSData* data = [NSJSONSerialization dataWithJSONObject:root
                                                       options:NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys
                                                         error:&error];
        if (!data || error) throw std::runtime_error("Failed to serialize .elxp preset");
        const auto* ptr = static_cast<const std::uint8_t*>(data.bytes);
        return std::vector<std::uint8_t>(ptr, ptr + data.length);
    }
}

std::shared_ptr<Patch> parseElxp(std::span<const std::uint8_t> bytes,
                                 const std::filesystem::path& origin,
                                 const std::filesystem::path& library,
                                 const Patch* assetFallback)
{
    @autoreleasepool {
        NSData* data = [NSData dataWithBytes:bytes.data() length:bytes.size()];
        NSError* error = nil;
        id obj = [NSJSONSerialization JSONObjectWithData:data options:0 error:&error];
        if (![obj isKindOfClass:[NSDictionary class]] || error)
            throw std::runtime_error("Malformed .elxp JSON preset");
        NSDictionary* root = obj;
        if (cpp(root[@"format"]) != "ElexerumPreset")
            throw std::runtime_error("Not a valid Elexerum .elxp preset");

        auto p = assetFallback ? std::make_shared<Patch>(*assetFallback) : initPatch();
        p->origin = origin;
        p->library = library;
        p->format = assetFallback && assetFallback->format ? assetFallback->format : 3;
        p->name = cpp(root[@"name"], origin.stem().string().empty() ? "Elexerum Patch" : origin.stem().string());
        p->author = cpp(root[@"author"], "User");
        p->category = cpp(root[@"category"], "User");
        p->master = unit(num(root, @"master", 0.7f));
        p->tuning = std::clamp(num(root, @"tuning", 0.f), -64.f, 64.f);
        p->polyphony = std::clamp(integer(root, @"polyphony", 16), 1, 32);
        p->legato = flag(root, @"legato", false);
        p->serialFilters = flag(root, @"serialFilters", false);
        p->glideAlways = flag(root, @"glideAlways", false);
        p->glide = std::clamp(num(root, @"glide", 0.f), 0.f, 3.f);
        p->bendUp = std::clamp(num(root, @"bendUp", 2.f), 0.f, 48.f);
        p->bendDown = std::clamp(num(root, @"bendDown", 2.f), 0.f, 48.f);

        if ([root[@"osc"] isKindOfClass:[NSArray class]]) {
            NSArray* oscs = root[@"osc"];
            for (NSUInteger i = 0; i < std::min<NSUInteger>(oscs.count, 5); ++i) {
                if (![oscs[i] isKindOfClass:[NSDictionary class]]) continue;
                NSDictionary* d = oscs[i];
                auto& o = p->osc[i];
                o.enabled = flag(d, @"enabled", i == 0);
                o.tracking = flag(d, @"tracking", true);
                o.loop = flag(d, @"loop", false);
                o.pingPong = flag(d, @"pingPong", false);
                o.pink = flag(d, @"pink", false);
                o.kind = static_cast<OscKind>(std::clamp(integer(d, @"kind", 0), 0, 4));
                o.level = unit(num(d, @"level", 0.75f));
                o.pan = std::clamp(num(d, @"pan", 0.f), -1.f, 1.f);
                o.pitch = std::clamp(num(d, @"pitch", 0.f), -96.f, 96.f);
                o.phase = unit(num(d, @"phase", 0.5f));
                o.randomPhase = unit(num(d, @"randomPhase", 1.f));
                o.position = unit(num(d, @"position", 0.f));
                o.detune = unit(num(d, @"detune", 0.2f));
                o.width = unit(num(d, @"width", 1.f));
                o.blend = unit(num(d, @"blend", 0.75f));
                o.range = std::clamp(num(d, @"range", 2.f), 0.1f, 48.f);
                o.filter1 = unit(num(d, @"filter1", 1.f));
                o.filter2 = unit(num(d, @"filter2", 0.f));
                o.direct = unit(num(d, @"direct", 0.f));
                o.start = unit(num(d, @"start", o.start));
                o.loopStart = unit(num(d, @"loopStart", o.loopStart));
                o.loopEnd = unit(num(d, @"loopEnd", o.loopEnd));
                o.scan = std::clamp(num(d, @"scan", o.scan), -4.f, 4.f);
                o.density = std::clamp(num(d, @"density", o.density), 0.2f, 32.f);
                o.grainLength = std::clamp(num(d, @"grainLength", o.grainLength), 0.02f, 1.8f);
                o.grainJitter = unit(num(d, @"grainJitter", o.grainJitter));
                o.grainPan = unit(num(d, @"grainPan", o.grainPan));
                o.unison = std::clamp(integer(d, @"unison", 1), 1, 16);
                o.root = std::clamp(integer(d, @"root", 60), 0, 127);
                o.stack = std::clamp(integer(d, @"stack", 0), -24, 24);
                o.label = cpp(d[@"label"], o.label);

                const std::string wtId = cpp(d[@"builtinTable"]);
                if (i < 3) {
                    const int wtIdx = wtId.empty() ? -1 : findBuiltinTable(wtId);
                    if (wtIdx >= 0) {
                        o.builtinTableIndex = wtIdx;
                        o.table = builtinTable(wtIdx);
                        if (o.label.empty()) o.label = builtinTableInfo(wtIdx).name;
                    } else if (d[@"customTableData"] && d[@"customTableFrames"]) {
                        if (auto custom = decodeCustomTable(d[@"customTableData"], integer(d, @"customTableFrames", 0))) {
                            o.builtinTableIndex = -1;
                            o.table = std::move(custom);
                        }
                    } else if (!o.table && o.kind == OscKind::Table && (!assetFallback || o.enabled)) {
                        o.builtinTableIndex = 1;
                        o.table = builtinTable(1);
                    }
                } else if (i == 4) {
                    // Sub basic shape lookup by label
                    constexpr std::array<const char*, 6> subNames{"Sine","Rounded","Triangle","Square","Saw","Pulse"};
                    int s = 0;
                    for (int k = 0; k < 6; ++k) if (o.label == subNames[k]) { s = k; break; }
                    o.table = basicTable(s);
                }

                if ([d[@"warps"] isKindOfClass:[NSArray class]]) {
                    NSArray* ws = d[@"warps"];
                    for (NSUInteger w = 0; w < std::min<NSUInteger>(ws.count, 2); ++w) {
                        if (![ws[w] isKindOfClass:[NSDictionary class]]) continue;
                        NSDictionary* wd = ws[w];
                        o.warps[w].mode = static_cast<Warp>(std::clamp(integer(wd, @"mode", 0), 0, 16));
                        o.warps[w].source = std::clamp(integer(wd, @"source", -1), -1, 4);
                        o.warps[w].amount = std::clamp(num(wd, @"amount", 0.f), -1.f, 1.f);
                    }
                }
            }
        }

        if ([root[@"env"] isKindOfClass:[NSArray class]]) {
            NSArray* envs = root[@"env"];
            for (NSUInteger i = 0; i < std::min<NSUInteger>(envs.count, 4); ++i) {
                if (![envs[i] isKindOfClass:[NSDictionary class]]) continue;
                NSDictionary* d = envs[i];
                auto& e = p->env[i];
                e.attack = std::clamp(num(d, @"attack", 0.005f), 0.f, 20.f);
                e.hold = std::clamp(num(d, @"hold", 0.f), 0.f, 20.f);
                e.decay = std::clamp(num(d, @"decay", 2.f), 0.f, 20.f);
                e.sustain = unit(num(d, @"sustain", 1.f));
                e.release = std::clamp(num(d, @"release", 0.075f), 0.f, 20.f);
                e.attackCurve = std::clamp(num(d, @"attackCurve", 1.f), 0.1f, 8.f);
                e.decayCurve = std::clamp(num(d, @"decayCurve", 2.f), 0.1f, 8.f);
                e.releaseCurve = std::clamp(num(d, @"releaseCurve", 2.f), 0.1f, 8.f);
            }
        }

        if ([root[@"filters"] isKindOfClass:[NSArray class]]) {
            NSArray* filters = root[@"filters"];
            for (NSUInteger i = 0; i < std::min<NSUInteger>(filters.count, 2); ++i)
                p->filters[i] = filterFromDict(filters[i]);
        }

        if ([root[@"lfos"] isKindOfClass:[NSArray class]]) {
            NSArray* lfos = root[@"lfos"];
            for (NSUInteger i = 0; i < std::min<NSUInteger>(lfos.count, 10); ++i) {
                if (![lfos[i] isKindOfClass:[NSDictionary class]]) continue;
                NSDictionary* d = lfos[i];
                auto& l = p->lfos[i];
                l.synced = flag(d, @"synced", true);
                l.oneShot = flag(d, @"oneShot", false);
                l.free = flag(d, @"free", false);
                l.rate = std::clamp(num(d, @"rate", 1.f), 0.001f, 100.f);
                l.phase = unit(num(d, @"phase", 0.f));
                l.delay = std::clamp(num(d, @"delay", 0.f), 0.f, 20.f);
                l.rise = std::clamp(num(d, @"rise", 0.f), 0.f, 20.f);
                if ([d[@"curve"] isKindOfClass:[NSArray class]]) {
                    NSArray* curve = d[@"curve"];
                    if (curve.count >= 2) {
                        for (size_t k = 0; k < l.curve.size(); ++k) {
                            const float pos = static_cast<float>(k) * (curve.count - 1) / (l.curve.size() - 1);
                            const NSUInteger a = static_cast<NSUInteger>(pos);
                            const NSUInteger b = std::min<NSUInteger>(a + 1, curve.count - 1);
                            const float va = [curve[a] isKindOfClass:[NSNumber class]] ? [(NSNumber*)curve[a] floatValue] : 0.f;
                            const float vb = [curve[b] isKindOfClass:[NSNumber class]] ? [(NSNumber*)curve[b] floatValue] : 0.f;
                            l.curve[k] = unit(mix(va, vb, pos - static_cast<float>(a)));
                        }
                    }
                }
            }
        }

        if ([root[@"macros"] isKindOfClass:[NSArray class]]) {
            NSArray* macros = root[@"macros"];
            for (NSUInteger i = 0; i < std::min<NSUInteger>(macros.count, 8); ++i) {
                if (![macros[i] isKindOfClass:[NSDictionary class]]) continue;
                NSDictionary* d = macros[i];
                p->macros[i] = unit(num(d, @"value", 0.f));
                p->macroNames[i] = cpp(d[@"name"], "Macro " + std::to_string(i + 1));
            }
        }

        if ([root[@"mods"] isKindOfClass:[NSArray class]]) {
            p->mods.clear();
            NSArray* mods = root[@"mods"];
            for (id item in mods) {
                if (![item isKindOfClass:[NSDictionary class]] || p->mods.size() >= 64) continue;
                NSDictionary* d = item;
                Mod m;
                m.source = std::clamp(integer(d, @"source", 0), 0, 38);
                m.aux = std::clamp(integer(d, @"aux", 0), 0, 38);
                m.index = std::clamp(integer(d, @"index", 0), 0, 23);
                m.target = static_cast<ModTarget>(std::clamp(integer(d, @"target", 0), 0, static_cast<int>(ModTarget::FxWidth)));
                m.amount = std::clamp(num(d, @"amount", 0.f), -128.f, 128.f);
                m.bipolar = flag(d, @"bipolar", false);
                if (m.source > 0) p->mods.push_back(m);
            }
        }

        if ([root[@"effects"] isKindOfClass:[NSArray class]]) {
            p->effects.clear();
            NSArray* effects = root[@"effects"];
            for (id item in effects) {
                if (![item isKindOfClass:[NSDictionary class]] || p->effects.size() >= 24) continue;
                NSDictionary* d = item;
                Effect fx;
                fx.kind = static_cast<FxKind>(std::clamp(integer(d, @"kind", 0), 0, 10));
                fx.variant = integer(d, @"variant", 0);
                fx.enabled = flag(d, @"enabled", true);
                fx.wet = unit(num(d, @"wet", 0.5f));
                fx.drive = unit(num(d, @"drive", 0.25f));
                fx.time = std::clamp(num(d, @"time", 0.25f), 0.001f, 10.f);
                fx.timeR = std::clamp(num(d, @"timeR", fx.time), 0.001f, 10.f);
                fx.rate = std::clamp(num(d, @"rate", 0.3f), -1200.f, 1200.f);
                fx.feedback = std::clamp(num(d, @"feedback", 0.35f), -0.95f, 0.95f);
                fx.depth = std::clamp(num(d, @"depth", 0.35f), 0.f, 20.f);
                fx.frequency = num(d, @"frequency", 0.5f);
                fx.resonance = unit(num(d, @"resonance", 0.1f));
                fx.gain = std::clamp(num(d, @"gain", 0.f), -36.f, 36.f);
                fx.frequency2 = num(d, @"frequency2", 5000.f);
                fx.gain2 = std::clamp(num(d, @"gain2", 0.f), -36.f, 36.f);
                fx.width = std::clamp(num(d, @"width", 1.f), 0.f, 2.f);
                fx.damp = unit(num(d, @"damp", 0.2f));
                fx.preDelay = std::clamp(num(d, @"preDelay", 0.f), 0.f, 0.25f);
                fx.sync = flag(d, @"sync", false);
                fx.filter = filterFromDict(d[@"filter"]);
                p->effects.push_back(fx);
            }
        }

        if (!assetFallback) {
            p->original.assign(bytes.begin(), bytes.end());
        }
        return p;
    }
}

bool saveElxpFile(const Patch& patch, const std::filesystem::path& path)
{
    try {
        const auto data = serializeElxp(patch);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        return static_cast<bool>(out);
    } catch (...) {
        return false;
    }
}

} // namespace elexerum
