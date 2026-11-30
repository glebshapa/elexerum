#include "Model.hpp"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <zlib.h>
#include <zstd.h>
#include <dr_flac.h>
#include <bit>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <variant>

namespace elexerum {
std::string presetAuthor(std::span<const std::uint8_t> json);

namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;
using SV = std::string_view;

std::uint64_t integer(View b, std::size_t pos, unsigned size = 4, bool big = false)
{
    if (pos > b.size() || size > b.size() - pos) return 0;
    std::uint64_t v{};
    for (unsigned i = 0; i < size; ++i)
        v = (v << 8) | b[pos + (big ? i : size - i - 1)];
    return v;
}

double finite(double v, double fallback = 0)
{
    return std::isfinite(v) ? v : fallback;
}

float f32(View b, size_t pos)
{
    return static_cast<float>(finite(std::bit_cast<float>(static_cast<std::uint32_t>(integer(b, pos)))));
}

double f64(View b, size_t pos) { return finite(std::bit_cast<double>(integer(b, pos, 8))); }

std::string trim(SV str)
{
    const auto f = str.find_first_not_of(" \n\r\t");
    if (f == SV::npos) return {};
    return std::string(str.substr(f, str.find_last_not_of(" \n\r\t") - f + 1));
}

std::string fixedString(View b, size_t offset, size_t size)
{
    if (offset >= b.size()) return {};
    const auto* ptr = reinterpret_cast<const char*>(b.data() + offset);
    SV v(ptr, std::min(size, b.size() - offset));
    return trim(v.substr(0, v.find('\0')));
}

bool magic(View b, std::size_t pos, SV marker)
{
    return pos <= b.size() && marker.size() <= b.size() - pos &&
           std::memcmp(b.data() + pos, marker.data(), marker.size()) == 0;
}

std::pair<Bytes, size_t> inflateOne(View input, size_t limit)
{
    if (input.empty()) throw std::runtime_error("Empty compressed FXP block");
    z_stream z{};
    if (inflateInit(&z) != Z_OK) throw std::runtime_error("Could not initialize zlib");
    struct Cleanup { z_stream& z; ~Cleanup() { inflateEnd(&z); } } cleanup{z};
    z.next_in = const_cast<Bytef*>(input.data());
    z.avail_in = static_cast<uInt>(input.size());
    Bytes b;
    std::array<std::uint8_t, 32768> block;
    int status;
    do {
        z.next_out = block.data();
        z.avail_out = static_cast<uInt>(block.size());
        status = inflate(&z, Z_NO_FLUSH);
        if (status != Z_STREAM_END && status != Z_OK)
            throw std::runtime_error("Unreadable zlib block in FXP");
        const auto count = block.size() - z.avail_out;
        if (count > limit - b.size()) throw std::runtime_error("FXP payload is too large");
        b.insert(b.end(), block.data(), block.data() + count);
    } while (status != Z_STREAM_END);
    return {std::move(b), z.total_in};
}

struct Value {
    using Array = std::vector<Value>;
    using Map = std::map<std::string, Value, std::less<>>;
    std::variant<std::monostate, double, std::string, Bytes, Array, Map> data;
    const Value& get(SV name) const {
        static const Value empty;
        if (auto* map = std::get_if<Map>(&data)) {
            auto i = map->find(name);
            if (i != map->end()) return i->second;
        }
        return empty;
    }
    const Value& params() const { return get("plainParams"); }
    const Array& array() const {
        static const Array empty;
        if (auto* a = std::get_if<Array>(&data)) return *a;
        return empty;
    }
    const Map& map() const {
        static const Map empty;
        if (auto* a = std::get_if<Map>(&data)) return *a;
        return empty;
    }
    const Bytes& bytes() const {
        static const Bytes empty;
        if (auto* a = std::get_if<Bytes>(&data)) return *a;
        return empty;
    }
    float number(float fallback = 0.f) const {
        if (const auto* v = std::get_if<double>(&data))
            return static_cast<float>(std::clamp(finite(*v, fallback), -1.e9, 1.e9));
        return fallback;
    }
    float n(SV key, float fallback = 0.f) const { return get(key).number(fallback); }
    SV str() const {
        if (auto* s = std::get_if<std::string>(&data)) return *s;
        return {};
    }
    SV s(SV key, SV fallback = {}) const {
        auto v = get(key).str();
        return v.empty() ? fallback : v;
    }
};

class Cbor {
    View b;
    size_t pos{}, nodes{};
    [[noreturn]] static void invalid() { throw std::runtime_error("Malformed or unsupported Serum 2 CBOR"); }
    View take(size_t n) {
        if (n > b.size() - pos) invalid();
        auto result = b.subspan(pos, n);
        pos += n;
        return result;
    }
    Value read(int depth) {
        if (depth > 36 || ++nodes > 3000000) invalid();
        auto h = take(1)[0];
        unsigned type = h >> 5, token = h & 31;
        if (token > 27) invalid();
        auto count = token < 24 ? token : integer(take(1u << (token - 24)), 0, 1u << (token - 24), true);
        switch (type) {
            case 0: return {static_cast<double>(count)};
            case 1: return {-1.0 - static_cast<double>(count)};
            case 2: {
                auto span = take(count);
                return {Bytes(span.begin(), span.end())};
            }
            case 3: {
                auto span = take(count);
                return {std::string(reinterpret_cast<const char*>(span.data()), span.size())};
            }
            case 4: {
                if (count > b.size() - pos || count > 2500000) invalid();
                Value::Array a;
                a.reserve(count);
                for (size_t i = 0; i < count; ++i) a.push_back(read(depth + 1));
                return {std::move(a)};
            }
            case 5: {
                if (count > (b.size() - pos) / 2 || count > 100000) invalid();
                Value::Map map;
                for (size_t i = 0; i < count; ++i) {
                    auto k = read(depth + 1);
                    if (!std::holds_alternative<std::string>(k.data)) invalid();
                    auto value = read(depth + 1);
                    map.insert_or_assign(std::move(std::get<std::string>(k.data)), std::move(value));
                }
                return {std::move(map)};
            }
            case 6: return read(depth + 1);
            case 7:
                if (token == 20 || token == 21) return {token == 21 ? 1.0 : 0.0};
                if (token == 22 || token == 23) return {};
                if (token == 25) {
                    const auto e = static_cast<int>((count >> 10) & 31);
                    const double m = static_cast<double>(count & 1023) / 1024.0;
                    const double val = e == 31 ? 0.0 : std::ldexp(m + (e != 0), std::max(e, 1) - 15);
                    return {count & 32768 ? -val : val};
                }
                if (token == 26) return {static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(count)))};
                if (token == 27) return {std::bit_cast<double>(count)};
                break;
        }
        invalid();
    }
public:
    explicit Cbor(View bytes) : b(bytes) {}
    Value parse() {
        auto root = read(0);
        if (pos != b.size() || root.map().empty()) invalid();
        return root;
    }
};

void issue(Patch& p, std::string message)
{
    if (p.issues.size() < 48 && std::find(p.issues.begin(), p.issues.end(), message) == p.issues.end())
        p.issues.emplace_back(std::move(message));
}

fs::path relativeAsset(SV name)
{
    std::string clean(name);
    std::replace(clean.begin(), clean.end(), '\\', '/');
    const auto start = clean.find_first_not_of('/');
    if (start == std::string::npos) return {};
    fs::path relative(clean.substr(start));
    for (const auto& part : relative)
        if (part == ".." || part == ".") return {};
    if (relative.has_root_path() || clean.find('\0') != std::string::npos) return {};
    return relative.lexically_normal();
}

class Assets {
    std::vector<fs::path> roots;
    std::map<fs::path, std::shared_ptr<const Audio>> cachedAudio;
    std::map<fs::path, std::shared_ptr<const Table>> cachedTables;
    std::size_t framesRead{};
public:
    explicit Assets(const Patch& patch) {
        if (!patch.library.empty()) roots.push_back(patch.library);
        if (!patch.origin.empty()) {
            roots.push_back(patch.origin.parent_path());
            roots.push_back(patch.origin.parent_path().parent_path());
        }
        if (const char* home = std::getenv("HOME")) {
            roots.emplace_back(fs::path(home) / "Library/Audio/Presets/Xfer Records/Serum 2 Presets");
            roots.emplace_back(fs::path(home) / "Library/Audio/Presets/Xfer Records/Serum Presets");
            roots.emplace_back(fs::path(home) / "Documents/Xfer/Serum 2 Presets");
            roots.emplace_back(fs::path(home) / "Documents/Xfer/Serum Presets");
        }
        roots.emplace_back("/Library/Audio/Presets/Xfer Records/Serum 2 Presets");
        roots.emplace_back("/Library/Audio/Presets/Xfer Records/Serum Presets");
    }

    fs::path find(SV name, SV category) const {
        // Serum 2 links factory samples from the nested noise directory.
        if (category == "Noises" && name.starts_with("../../Factory/"))
            return find(name.substr(6), "Samples");
        auto relative = relativeAsset(name);
        if (relative.empty()) return {};
        std::vector<fs::path> prefixes{fs::path(category), {}};
        if (category == "Noises") {
            prefixes.insert(prefixes.begin(), "Samples/Factory Non-Tonal/Noises");
            prefixes.emplace_back("Samples");
        }
        std::error_code ec;
        for (const auto& root : roots)
            for (const auto& prefix : prefixes) {
                auto candidate = root / prefix / relative;
                if (fs::is_regular_file(candidate, ec)) return candidate;
            }
        return {};
    }

    std::shared_ptr<const Audio> audio(const fs::path& path) {
        if (path.empty()) return {};
        if (auto i = cachedAudio.find(path); i != cachedAudio.end()) return i->second;
        auto result = readAudio(path);
        cachedAudio.emplace(path, result);
        return result;
    }

    std::shared_ptr<const Table> tableFromFile(const fs::path& file) {
        if (file.empty()) return {};
        if (auto i = cachedTables.find(file); i != cachedTables.end()) return i->second;
        auto raw = audio(file);
        if (!raw || raw->left.empty()) return {};
        size_t frameSize = cycleSize;
        if (raw->left.size() % cycleSize || raw->left.size() > 256 * cycleSize) {
            frameSize = readWaveClmFrameSize(file, frameSize);
        }
        size_t frames = 0;
        if (frameSize >= 16 && frameSize <= 65536 && raw->left.size() % frameSize == 0 &&
            raw->left.size() / frameSize <= 256) {
            frames = raw->left.size() / frameSize;
        } else {
            // Flexible user WAV import: split into up to 64 frames or treat short file as single cycle
            frames = raw->left.size() <= 4096 ? 1 : std::clamp<size_t>(raw->left.size() / cycleSize, 1, 64);
            frameSize = std::max<size_t>(16, raw->left.size() / frames);
        }
        std::vector<float> data(frames * cycleSize);
        for (size_t f = 0; f < frames; ++f)
            for (int i = 0; i < cycleSize; ++i) {
                const double pos = i * static_cast<double>(frameSize) / cycleSize;
                const auto j = static_cast<size_t>(pos);
                const size_t base = f * frameSize;
                const size_t i0 = std::min(base + j, raw->left.size() - 1);
                const size_t i1 = std::min(base + (j + 1) % frameSize, raw->left.size() - 1);
                data[f * cycleSize + i] = mix(raw->left[i0], raw->left[i1], static_cast<float>(pos - j));
            }
        auto table = makeTable(std::move(data));
        cachedTables.emplace(file, table);
        return table;
    }

    std::shared_ptr<const Table> table(SV path) {
        return tableFromFile(find(path, "Tables"));
    }

private:
    std::shared_ptr<const Audio> readFlac(const fs::path& path) {
        auto* file = drflac_open_file(path.c_str(), nullptr);
        if (!file) return {};
        struct Cleanup { drflac* file; ~Cleanup() { drflac_close(file); } } cleanup{file};
        if (file->channels < 1 || file->channels > 2 || file->totalPCMFrameCount == 0 ||
            file->totalPCMFrameCount > 12000000) return {};
        const auto cap = static_cast<size_t>(file->totalPCMFrameCount);
        if (cap * file->channels > 100000000 - framesRead) return {};
        auto a = std::make_shared<Audio>();
        a->rate = std::clamp(file->sampleRate, 1000u, 384000u);
        a->left.reserve(cap);
        if (file->channels == 2) a->right.reserve(cap);
        std::array<float, 16384> samples;
        while (a->left.size() < cap) {
            const auto n = drflac_read_pcm_frames_f32(file,
                std::min(cap - a->left.size(), samples.size() / file->channels), samples.data());
            if (!n) break;
            for (size_t i = 0; i < n; ++i) {
                a->left.push_back(samples[i * file->channels]);
                if (file->channels == 2) a->right.push_back(samples[i * 2 + 1]);
            }
        }
        if (a->left.empty()) return {};
        framesRead += a->left.size() * file->channels;
        return a;
    }

    std::shared_ptr<const Audio> readAudio(const fs::path& path) {
        if (path.extension() == ".flac" || path.extension() == ".FLAC") return readFlac(path);
        const auto s = path.string();
        auto url = CFURLCreateFromFileSystemRepresentation(nullptr,
            reinterpret_cast<const UInt8*>(s.data()), s.size(), false);
        if (!url) return {};
        ExtAudioFileRef file{};
        const auto opened = ExtAudioFileOpenURL(url, &file);
        CFRelease(url);
        if (opened || !file) return {};
        struct Cleanup { ExtAudioFileRef ref; ~Cleanup() { ExtAudioFileDispose(ref); } } cleanup{file};
        AudioStreamBasicDescription native{};
        UInt32 size = sizeof(native);
        if (ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileDataFormat, &size, &native) ||
            native.mChannelsPerFrame == 0 || native.mChannelsPerFrame > 2) return {};
        SInt64 frames{};
        size = sizeof(frames);
        if (ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileLengthFrames, &size, &frames) ||
            frames <= 0 || frames > 12000000) return {};
        const std::size_t count = static_cast<std::size_t>(frames) * native.mChannelsPerFrame;
        if (count > 100000000 - framesRead) return {};
        AudioStreamBasicDescription dest{};
        dest.mSampleRate = native.mSampleRate;
        dest.mFormatID = kAudioFormatLinearPCM;
        dest.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | static_cast<UInt32>(kAudioFormatFlagIsNonInterleaved);
        dest.mFramesPerPacket = 1;
        dest.mBytesPerPacket = dest.mBytesPerFrame = sizeof(float);
        dest.mChannelsPerFrame = native.mChannelsPerFrame;
        dest.mBitsPerChannel = 32;
        if (ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(dest), &dest)) return {};
        auto audio = std::make_shared<Audio>();
        audio->rate = std::clamp(native.mSampleRate, 1000.0, 384000.0);
        audio->left.resize(static_cast<size_t>(frames));
        if (dest.mChannelsPerFrame == 2) audio->right.resize(audio->left.size());
        struct BufferList { UInt32 count; AudioBuffer buffers[2]; };
        size_t offset{};
        while (offset < audio->left.size()) {
            UInt32 request = static_cast<UInt32>(std::min<size_t>(32768, audio->left.size() - offset));
            BufferList list{dest.mChannelsPerFrame, {{1, request * 4, audio->left.data() + offset}, {}}};
            if (!audio->right.empty()) list.buffers[1] = {1, request * 4, audio->right.data() + offset};
            if (ExtAudioFileRead(file, &request, reinterpret_cast<AudioBufferList*>(&list))) return {};
            if (!request) break;
            offset += request;
        }
        if (!offset) return {};
        audio->left.resize(offset);
        if (!audio->right.empty()) audio->right.resize(offset);
        framesRead += count;
        for (auto* values : {&audio->left, &audio->right})
            for (float& v : *values) v = static_cast<float>(std::clamp(finite(v), -8.0, 8.0));
        readWaveLoop(path, *audio);
        return audio;
    }

    static size_t readWaveClmFrameSize(const fs::path& path, size_t fallback) {
        std::ifstream stream(path, std::ios::binary);
        std::array<std::uint8_t, 12> header{};
        if (!stream.read(reinterpret_cast<char*>(header.data()), header.size()) ||
            !magic(header, 0, "RIFF") || !magic(header, 8, "WAVE")) return fallback;
        for (int n = 0; n < 64; ++n) {
            std::array<std::uint8_t, 8> chunk{};
            if (!stream.read(reinterpret_cast<char*>(chunk.data()), chunk.size())) break;
            const auto length = integer(chunk, 4);
            if (magic(chunk, 0, "clm ") && length >= 7) {
                std::array<char, 64> info{};
                const auto todo = std::min<std::uint64_t>(info.size() - 1, length);
                if (!stream.read(info.data(), static_cast<std::streamsize>(todo))) break;
                SV payload(info.data(), static_cast<size_t>(todo));
                if (payload.starts_with("<!>") && payload.size() >= 7) {
                    size_t end = 3;
                    while (end < std::min<size_t>(payload.size(), 9) &&
                           std::isdigit(static_cast<unsigned char>(payload[end]))) ++end;
                    if (end > 3) {
                        const auto parsed = std::strtoul(std::string(payload.substr(3, end - 3)).c_str(), nullptr, 10);
                        if (parsed >= 16 && parsed <= 65536) return parsed;
                    }
                }
                break;
            }
            stream.seekg(static_cast<std::streamoff>(length + (length & 1)), std::ios::cur);
            if (!stream) break;
        }
        return fallback;
    }

    static void readWaveLoop(const fs::path& path, Audio& audio) {
        if (path.extension() != ".wav" && path.extension() != ".WAV") return;
        std::ifstream stream(path, std::ios::binary);
        std::array<std::uint8_t, 12> header{};
        if (!stream.read(reinterpret_cast<char*>(header.data()), header.size()) ||
            !magic(header, 0, "RIFF") || !magic(header, 8, "WAVE")) return;
        for (int n = 0; n < 64; ++n) {
            std::array<std::uint8_t, 8> chunk{};
            if (!stream.read(reinterpret_cast<char*>(chunk.data()), chunk.size())) break;
            const auto length = integer(chunk, 4);
            if (magic(chunk, 0, "smpl") && length >= 36) {
                std::array<std::uint8_t, 60> info{};
                const auto todo = std::min<std::uint64_t>(info.size(), length);
                if (!stream.read(reinterpret_cast<char*>(info.data()), todo)) break;
                audio.root = static_cast<int>(std::min<std::uint64_t>(127, integer(info, 12)));
                if (todo == 60 && integer(info, 28)) {
                    const auto first = integer(info, 44);
                    const auto last = integer(info, 48) + 1;
                    if (first + 2 < last && last <= audio.left.size()) {
                        audio.loopStart = first;
                        audio.loopEnd = last;
                    }
                }
                break;
            }
            stream.seekg(static_cast<std::streamoff>(length + (length & 1)), std::ios::cur);
        }
    }
};

std::shared_ptr<const Table> tableFor(Patch& p, Assets& assets, SV name, bool serum2)
{
    if (name.empty() || name == "Default" || name == "Init") {
        if (serum2)
            if (auto table = assets.table("S2 Tables/Default Shapes.wav")) return table;
        return basicTable(4);
    }
    if (auto t = assets.table(name)) return t;
    auto base = fs::path(name).stem().string();
    std::transform(base.begin(), base.end(), base.begin(), [](unsigned char c) { return std::tolower(c); });
    if (base == "sine" || base == "sin") return basicTable();
    if (base == "roundrect") return basicTable(1);
    if (base == "triangle" || base == "tri") return basicTable(2);
    if (base == "square" || base == "sqr") return basicTable(3);
    if (base == "saw" || base == "analog saw" || base == "default shapes") return basicTable(4);
    if (base == "pulse") return basicTable(5);
    if (base == "basic shapes") {
        static const auto basics = [] {
            std::vector<float> data;
            for (int s : {0, 2, 4, 3, 5, 1}) {
                const auto& frame = basicTable(s)->bands[0];
                data.insert(data.end(), frame.begin(), frame.end());
            }
            return makeTable(std::move(data));
        }();
        return basics;
    }
    issue(p, "Missing wavetable: " + std::string(name) + " (saw substituted)");
    return basicTable(4);
}

std::vector<float> sampleValues(const Value& data, size_t limit)
{
    std::vector<float> out;
    const auto& list = data.array();
    if (!list.empty() && list.size() <= limit) {
        out.reserve(list.size());
        for (const auto& v : list) out.push_back(std::clamp(v.number(), -8.f, 8.f));
    }
    const auto& bytes = data.bytes();
    if (!bytes.empty() && bytes.size() % 4 == 0 && bytes.size() / 4 <= limit) {
        out.resize(bytes.size() / 4);
        for (size_t i = 0; i < out.size(); ++i) out[i] = std::clamp(f32(bytes, 4 * i), -8.f, 8.f);
    }
    return out;
}

float envCurve(float normalized) { return std::exp2(5.f * (unit(normalized) - .5f)); }

void shapeLfo(LFO& lfo, std::vector<float> x, const std::vector<float>& y, const std::vector<float>& tension)
{
    if (x.size() < 2 || x.size() > 480 || x.size() != y.size() ||
        x.front() < -.01f || x.back() < .99f || !std::is_sorted(x.begin(), x.end())) return;
    x.front() = 0;
    x.back() = 1;
    size_t j = 1;
    for (size_t i = 0; i < lfo.curve.size(); ++i) {
        const float t = static_cast<float>(i) / (lfo.curve.size() - 1);
        while (j < x.size() - 1 && t > x[j]) ++j;
        const float fraction = unit((t - x[j-1]) / std::max(.00001f, x[j] - x[j-1]));
        const float end = j == x.size() - 1 && !lfo.oneShot ? y.front() : y[j];
        const float bend = j <= tension.size() ? envCurve(tension[j - 1]) : 1.f;
        lfo.curve[i] = 1.f - unit(mix(y[j-1], end, std::pow(fraction, bend)));
    }
}

Filter getFilter(SV name)
{
    Filter f;
    if (name.starts_with("Ladder") || name.starts_with("Acid") || name == "MgL24" || name == "MgL18") {
        f.mode = FilterMode::Ladder;
        f.stages = 2;
        return f;
    }
    if (name.find("Formant") != SV::npos || name.find("Vowel") != SV::npos || name.starts_with("Fmnt")) {
        f.mode = FilterMode::Formant;
        f.stages = 1;
        return f;
    }
    if (name.starts_with("MgL") || name.starts_with("Low") ||
        name.starts_with("L")) f.mode = FilterMode::Low;
    else if (name.starts_with("H")) f.mode = FilterMode::High;
    else if (name.starts_with("Notch") || name == "BandReject" || name.starts_with("N")) f.mode = FilterMode::Notch;
    else if (name.starts_with("B")) f.mode = FilterMode::Band;
    else if (name.starts_with("P")) f.mode = FilterMode::Peak;
    else if (name.starts_with("Comb") || name.starts_with("Flange")) f.mode = FilterMode::Comb;
    if (name.find("24") != SV::npos || name.find("18") != SV::npos)
        f.stages = 2;
    return f;
}

WarpSlot warpFor(Patch& p, SV name, float amount, int oscillator)
{
    WarpSlot w{Warp::Off, -1, amount};
    if (name.empty() || name == "Off" || name == "kOff" || name == "kNone") return w;
    if (name.starts_with("kSync")) w.mode = Warp::Sync;
    else if (name == "kBendPos") w.mode = Warp::BendUp;
    else if (name == "kBendNeg") w.mode = Warp::BendDown;
    else if (name.starts_with("kBend")) w.mode = Warp::BendBoth;
    else if (name == "kPWM") w.mode = Warp::Pulse;
    else if (name.starts_with("kAsym")) w.mode = Warp::Asym;
    else if (name == "kMirror" || name == "kFlip") w.mode = Warp::Mirror;
    else if (name == "kQuantize") w.mode = Warp::Quantize;
    else if (name == "kEvenOdd") w.mode = Warp::EvenOdd;
    else if (name == "kFilterLPF") w.mode = Warp::Lowpass;
    else if (name == "kDistTube" || name == "kDistSineShaper") w.mode = Warp::Tube;
    else if (name == "kDistSinFold") w.mode = Warp::Fold;
    else if (name.starts_with("kFM_")) w.mode = Warp::FM;
    else if (name.starts_with("kPD_")) w.mode = Warp::PD;
    else if (name.starts_with("kAM_")) w.mode = Warp::AM;
    else if (name.starts_with("kRM_")) w.mode = Warp::Ring;
    else issue(p, "Unmapped warp: " + std::string(name));
    if (w.mode == Warp::FM || w.mode == Warp::PD || w.mode == Warp::AM || w.mode == Warp::Ring) {
        if (name.ends_with("_SUB")) w.source = 4;
        else if (name.ends_with("_NOISE")) w.source = 3;
        else if (name.ends_with("_OSC2")) w.source = (oscillator + 2) % 3;
        else w.source = (oscillator + 1) % 3;
    }
    return w;
}

int numberIn(SV value, int fallback, int lo, int hi)
{
    if (value.empty()) return fallback;
    std::string s(value);
    char* end{};
    auto n = std::strtol(s.c_str(), &end, 10);
    return end != s.c_str() ? static_cast<int>(std::clamp<long>(n, lo, hi)) : fallback;
}

int noteIn(SV value, int fallback)
{
    if (value.empty()) return fallback;
    const unsigned char first = static_cast<unsigned char>(value.front());
    if (std::isdigit(first) || first == '-' || first == '+') return numberIn(value, fallback, 0, 127);
    int semi = -1;
    switch (std::tolower(first)) {
        case 'c': semi = 0; break;
        case 'd': semi = 2; break;
        case 'e': semi = 4; break;
        case 'f': semi = 5; break;
        case 'g': semi = 7; break;
        case 'a': semi = 9; break;
        case 'b': semi = 11; break;
        default: return fallback;
    }
    size_t pos = 1;
    if (pos < value.size() && (value[pos] == '#' || value[pos] == 'b' || value[pos] == 'B')) {
        semi += value[pos] == '#' ? 1 : -1;
        ++pos;
    }
    if (pos >= value.size()) return fallback;
    std::string octStr(value.substr(pos));
    char* end{};
    const long oct = std::strtol(octStr.c_str(), &end, 10);
    if (end == octStr.c_str()) return fallback;
    return static_cast<int>(std::clamp<long>((oct + 1) * 12 + semi, 0, 127));
}

void readMultisample(Patch& p, Assets& assets, Osc& osc, const Value& m)
{
    const auto reference = m.s("sfzPathRelative");
    const auto path = assets.find(reference, "Multisamples");
    osc.label = fs::path(reference).stem().string();
    std::string text(m.s("embedded_sfz"));
    if (text.empty() && !path.empty()) {
        std::ifstream stream(path);
        std::error_code ec;
        if (fs::file_size(path, ec) < 512 * 1024)
            text.assign(std::istreambuf_iterator<char>(stream), {});
    }
    if (text.empty() || text.size() > 512 * 1024) {
        issue(p, "Missing or unsupported SFZ: " + std::string(reference));
        return;
    }
    using Options = std::map<std::string, std::string, std::less<>>;
    Options control, global, group, region;
    enum Section { None, Control, Global, Group, RegionHeader };
    Section section = None;
    int missing{};
    auto finish = [&] {
        auto s = region.find("sample");
        if (section != RegionHeader || s == region.end() || osc.regions.size() >= 512) return;
        std::string sampleSpec = s->second;
        if (auto dp = control.find("default_path"); dp != control.end() && !dp->second.empty())
            sampleSpec = dp->second + sampleSpec;
        auto samplePath = relativeAsset(sampleSpec);
        if (samplePath.empty()) { ++missing; return; }
        auto sample = assets.audio(path.empty()
            ? assets.find((fs::path(reference).parent_path() / samplePath).generic_string(), "Multisamples")
            : path.parent_path() / samplePath);
        if (!sample) { ++missing; return; }
        auto value = [&](const char* key) -> SV {
            auto it = region.find(key);
            return it != region.end() ? SV(it->second) : SV{};
        };
        auto floatValue = [&](const char* key, float fallback) {
            std::string v(value(key));
            char* end{};
            const auto n = std::strtof(v.c_str(), &end);
            return end != v.c_str() && std::isfinite(n) ? n : fallback;
        };
        Region r;
        const int key = noteIn(value("key"), -1);
        r.lowKey = noteIn(value("lokey"), key < 0 ? 0 : key);
        r.highKey = noteIn(value("hikey"), key < 0 ? 127 : key);
        r.lowVelocity = numberIn(value("lovel"), 0, 0, 127);
        r.highVelocity = numberIn(value("hivel"), 127, 0, 127);
        r.root = noteIn(value("pitch_keycenter"), key < 0 ? 60 : key);
        r.tune = std::clamp(floatValue("tune", 0) * .01f, -12.f, 12.f);
        r.gain = std::pow(10.f, std::clamp(floatValue("volume", 0), -48.f, 18.f) / 20.f);
        r.velocity = unit(floatValue("amp_veltrack", 100) * .01f);
        const auto loopMode = value("loop_mode");
        if (loopMode == "loop_continuous" || loopMode == "loop_sustain") {
            r.loop = true;
            const auto ls = numberIn(value("loop_start"), 0, 0, static_cast<int>(sample->left.size()));
            const auto le = numberIn(value("loop_end"), static_cast<int>(sample->left.size()), 0, static_cast<int>(sample->left.size()));
            if (le > ls + 2) { r.loopStart = static_cast<size_t>(ls); r.loopEnd = static_cast<size_t>(le); }
        }
        r.audio = std::move(sample);
        osc.regions.emplace_back(std::move(r));
    };
    // SFZ values can contain spaces. An opcode starts only at a word followed by '='.
    size_t pos{};
    auto space = [&](size_t i) { return std::isspace(static_cast<unsigned char>(text[i])); };
    auto alpha = [&](size_t i) {
        const unsigned char c = text[i];
        return std::isalnum(c) || c == '_';
    };
    while (pos < text.size()) {
        while (pos < text.size() && space(pos)) ++pos;
        if (pos >= text.size()) break;
        if (SV(text).substr(pos).starts_with("//")) {
            auto end = text.find('\n', pos);
            pos = end == SV::npos ? text.size() : end + 1;
            continue;
        }
        if (text[pos] == '<') {
            auto end = text.find('>', pos);
            if (end == SV::npos) break;
            finish();
            auto type = SV(text).substr(pos + 1, end - pos - 1);
            if (type == "control") { section = Control; }
            else if (type == "global") { global.clear(); group.clear(); section = Global; }
            else if (type == "group") { group = global; section = Group; }
            else if (type == "region") { region = group.empty() ? global : group; section = RegionHeader; }
            else section = None;
            pos = end + 1;
            continue;
        }
        size_t key = pos;
        while (pos < text.size() && alpha(pos)) ++pos;
        if (pos == key || pos == text.size() || text[pos] != '=') {
            if (pos == key) ++pos;
            continue;
        }
        const auto name = text.substr(key, pos - key);
        const auto start = ++pos;
        while (pos < text.size()) {
            if (text[pos] == '<' || text[pos] == '\n' || text[pos] == '\r') break;
            if (space(pos)) {
                size_t probe = pos;
                while (probe < text.size() && space(probe)) ++probe;
                size_t end = probe;
                while (end < text.size() && alpha(end)) ++end;
                if (end > probe && end < text.size() && text[end] == '=') break;
            }
            ++pos;
        }
        auto value = trim(SV(text).substr(start, pos - start));
        if (section == Control) control[name] = std::move(value);
        if (section == Global) global[name] = std::move(value);
        if (section == Group) group[name] = std::move(value);
        if (section == RegionHeader) region[name] = std::move(value);
    }
    finish();
    if (missing || osc.regions.empty())
        issue(p, "SFZ sample regions unavailable (" + std::to_string(missing) + "): " + std::string(reference));
}

std::shared_ptr<const Audio> embeddedAudio(const Value& module, SV key)
{
    auto data = sampleValues(module.get(key), 6000000);
    if (data.empty()) return {};
    const int channels = std::clamp(static_cast<int>(module.n("numChannels", 1)), 1, 2);
    auto a = std::make_shared<Audio>();
    a->rate = std::clamp(module.n("sampleRate", 44100), 1000.f, 384000.f);
    if (channels == 1) a->left = std::move(data);
    else {
        a->left.reserve(data.size() / 2);
        a->right.reserve(data.size() / 2);
        for (size_t i = 0; i + 1 < data.size(); i += 2) {
            a->left.push_back(data[i]);
            a->right.push_back(data[i+1]);
        }
    }
    return a->left.empty() ? nullptr : a;
}

void noiseType(Osc& o, SV name)
{
    o.pink = name == "Pink" || name == "Brown" || name == "Vinyl";
}

Effect fx2(Patch& p, SV key, const Value& q)
{
    Effect e;
    e.wet = unit(.01f * q.n("kParamWet", 100));
    e.drive = unit(.01f * q.n("kParamDrive", 25));
    e.frequency = q.n("kParamFreq", .5f);
    e.resonance = unit(.01f * q.n("kParamReso", 10));
    e.rate = std::clamp(q.n("kParamRate", .3f), .01f, 30.f);
    e.feedback = std::clamp(.01f * q.n("kParamFeedback", 35), -.9f, .9f);
    e.depth = unit(.01f * q.n("kParamDepth", 35));
    e.sync = q.n("kParamBeatSync", q.n("kParamSync", 0)) > .5f;
    if (key == "FXDistortion") {
        e.kind = FxKind::Distortion;
        SV mode = q.s("kParamMode");
        if (mode == "kDownsample") e.variant = 1;
        else if (mode.find("Diode") != SV::npos) e.variant = 2;
        else if (mode.find("Hard") != SV::npos) e.variant = 3;
        else if (mode.find("Fold") != SV::npos) e.variant = 4;
        if (q.n("kParamPrePost") > 0) e.filter.enabled = true;
    } else if (key == "FXDelay") {
        e.kind = FxKind::Delay;
        e.time = q.n("kParamTime", q.n("kParamTimeL", .25f));
        e.timeR = q.n("kParamTimeR", e.time);
        e.variant = q.s("kParamMode").find("Ping") != SV::npos;
        e.wet = unit(q.n("kParamWet", 30) * .01f);
    } else if (key == "FXReverb" || key == "FXConv") {
        e.kind = FxKind::Reverb;
        e.time = std::clamp(q.n("kParamDecay", q.n("kParamDelay", 30) * .1f), .2f, 10.f);
        e.width = unit(q.n("kParamWidth", 75) * .01f);
        e.wet = unit(q.n("kParamWet", 30) * .01f);
        e.damp = unit(q.n("kParamDamp", q.n("kParamHighCut", 35)) * .01f);
        e.preDelay = std::clamp(q.n("kParamPreDelay", 0.f) * .001f, 0.f, 0.25f);
        if (key == "FXConv") issue(p, "Convolution approximated with algorithmic reverb");
    } else if (key == "FXChorus" || key == "FXFlanger" || key == "FXPhaser" || key == "FXHyperD") {
        e.kind = key == "FXPhaser" ? FxKind::Phaser : key == "FXFlanger" ? FxKind::Flanger : FxKind::Chorus;
        e.variant = key == "FXHyperD" ? 1 : 0;
        e.wet = unit(q.n("kParamWet", key == "FXHyperD" ? q.n("kParamDimEWet", 30) : 50) * .01f);
        e.time = (key == "FXFlanger" ? .003f : key == "FXHyperD" ? .014f : .018f);
        e.depth = unit(.01f * q.n("kParamDepth", q.n("kParamDetune", 45)));
    } else if (key == "FXComp") {
        e.kind = FxKind::Compressor;
        e.frequency = q.n("kParamThreshold", -18);
        e.depth = std::clamp(q.n("kParamRatio", 4), 1.f, 20.f);
        e.time = .001f * std::clamp(q.n("kParamRelease", 120), 10.f, 1500.f);
        e.gain = q.n("kParamMakeup");
        e.variant = q.n("kParamMultiband") > .5f;
    } else if (key == "FXEQ") {
        e.kind = FxKind::EQ;
        e.frequency = q.n("kParamFreq1", 200.f);
        e.frequency2 = q.n("kParamFreq2", 5000.f);
        e.resonance = unit(q.n("kParamReso1", 50) * .01f);
        e.gain = q.n("kParamGain1");
        e.gain2 = q.n("kParamGain2");
        e.variant = std::clamp(static_cast<int>(q.n("kParamType1")), 0, 2)
                  + 3 * std::clamp(static_cast<int>(q.n("kParamType2")), 0, 2);
    } else if (key == "FXFilter") {
        e.kind = FxKind::Filter;
        e.filter = getFilter(q.s("kParamType", "MgL12"));
        e.filter.enabled = true;
    } else if (key == "FXUtils") {
        e.kind = FxKind::Width;
        e.width = std::clamp(q.n("kParamWidth", 100) * .01f, 0.f, 2.f);
        e.gain = q.n("kParamGain");
    } else if (key == "FXBode") {
        e.kind = FxKind::Shift;
        e.rate = q.n("kParamShift", 30);
        issue(p, "Bode frequency shifter approximated with ring modulation");
    }
    return e;
}

std::optional<ModTarget> target2(SV module, SV key)
{
    using M = ModTarget;
    if (module == "Oscillator") {
        if (key == "kParamVolume") return M::Level;
        if (key == "kParamPan") return M::Pan;
        if (key == "kParamPitch" || key == "kParamFine" || key == "kParamCoarsePit" || key == "kParamOctave") return M::Pitch;
        if (key == "kParamDetune") return M::Detune;
        if (key == "kParamDetuneWid" || key == "kParamUnisonStereo") return M::Width;
    }
    if (module == "WTOsc" || module == "SampleOsc" || module == "GranularOsc" || module == "MultiSampleOsc") {
        if (key == "kParamTablePos") return M::Position;
        if (key == "kParamWarp") return M::Warp1;
        if (key == "kParamWarp2") return M::Warp2;
    }
    if (module == "VoiceFilter") {
        if (key == "kParamFreq") return M::Cutoff;
        if (key == "kParamReso") return M::Resonance;
        if (key == "kParamDrive") return M::Drive;
        if (key == "kParamWet") return M::FilterMix;
    }
    if (module == "Global") {
        if (key == "kParamMasterTuning") return M::Tuning;
        if (key == "kParamMasterVolume") return M::Master;
        if (key == "kParamVoiceAmp") return M::Amp;
    }
    if (module == "Env") {
        if (key == "kParamAttack") return M::Attack;
        if (key == "kParamDecay") return M::Decay;
        if (key == "kParamSustain") return M::Sustain;
        if (key == "kParamRelease") return M::Release;
    }
    if (module == "LFO" && key == "kParamRate") return M::LfoRate;
    if (module.starts_with("FX")) {
        if (key == "kParamWet" || key == "kParamDimEWet") return M::FxWet;
        if (key == "kParamDrive") return M::FxDrive;
        if (key == "kParamRate" || key == "kParamShift") return M::FxRate;
        if (key.starts_with("kParamFreq")) return M::FxFrequency;
        if (key.starts_with("kParamReso")) return M::FxResonance;
        if (key.starts_with("kParamTime") || key == "kParamDecay") return M::FxTime;
        if (key == "kParamFeedback") return M::FxFeedback;
        if (key.starts_with("kParamGain") || key == "kParamLevelOut") return M::FxGain;
        if (key == "kParamWidth") return M::FxWidth;
    }
    return {};
}

void readSerum2(Patch& p, Assets& assets, View b)
{
    if (b.size() < 26) throw std::runtime_error("Truncated Serum 2 header");
    auto jsonLength = integer(b, 9, 8);
    if (jsonLength > 2 * 1024 * 1024 || jsonLength > b.size() - 25)
        throw std::runtime_error("Invalid Serum 2 metadata size");
    const size_t offset = 17 + jsonLength;
    const auto length = integer(b, offset);
    if (!length || length > maxPresetBytes || integer(b, offset + 4) != 2)
        throw std::runtime_error("Unsupported Serum 2 payload encoding");
    Bytes buffer(length);
    const auto decoded = ZSTD_decompress(buffer.data(), buffer.size(),
        b.data() + offset + 8, b.size() - offset - 8);
    if (ZSTD_isError(decoded) || decoded != length)
        throw std::runtime_error("Serum 2 Zstandard payload is invalid");
    auto state = Cbor(buffer).parse();
    if (!state.map().contains("Oscillator0") || !state.map().contains("Env0"))
        throw std::runtime_error("Serum 2 oscillator or amplitude envelope state is absent");
    p.format = 2;
    p.author = presetAuthor(b.subspan(17, jsonLength));

    const auto& global = state.get("Global0").params();
    p.master = unit(global.n("kParamMasterVolume", .7f));
    p.tuning = std::clamp(global.n("kParamMasterTuning"), -64.f, 64.f);
    p.polyphony = std::clamp(static_cast<int>(global.n("kParamPolyCount", 16)), 1, 32);
    if (global.n("kParamMonoToggle") > .5f) p.polyphony = 1;
    p.legato = p.polyphony == 1 && global.n("kParamLegato") > .5f;
    p.glideAlways = global.n("kParamPortamentoAlways", global.n("kParamAlways")) > .5f;
    p.glide = std::clamp(global.n("kParamPortamentoTime"), 0.f, 3.f);
    p.bendUp = std::clamp(std::abs(global.n("kParamBendRangeUp", 2)), 0.f, 48.f);
    p.bendDown = std::clamp(std::abs(global.n("kParamBendRangeDown", 2)), 0.f, 48.f);

    std::array<bool, 5> usedAsWarp{};
    for (int i = 0; i < 3; ++i) {
        const auto suffix = std::to_string(i);
        const auto& module = state.get("Oscillator" + suffix);
        const auto& q = module.params();
        if (q.n("kParamEnable", i == 0 ? 1.f : 0.f) <= .5f) continue;
        SV type = q.s("kParamType", "kOsc_WT");
        auto bodyName = std::string(type.starts_with("kOsc_") ? type.substr(5) : type) + "Osc" + suffix;
        const auto& settings = module.get(bodyName).params();
        for (SV key : {SV("kParamWarpMenu"), SV("kParamWarpMenu2")}) {
            SV wn = settings.s(key);
            if (!(wn.starts_with("kFM_") || wn.starts_with("kPD_") || wn.starts_with("kAM_") || wn.starts_with("kRM_")))
                continue;
            int src = wn.ends_with("_SUB") ? 4 : wn.ends_with("_NOISE") ? 3 :
                      wn.ends_with("_OSC2") ? (i + 2) % 3 : (i + 1) % 3;
            usedAsWarp[src] = true;
        }
    }

    for (int i = 0; i < 5; ++i) {
        auto& o = p.osc[i];
        const auto suffix = std::to_string(i);
        const auto& module = state.get("Oscillator" + suffix);
        const auto& q = module.params();
        const auto& route = state.get("RoutingSlot" + suffix).params();
        o.enabled = q.n("kParamEnable", i == 0 ? 1.f : 0.f) > .5f;
        o.builtinTableIndex = -1;
        if (!o.enabled && !usedAsWarp[i]) { o.table.reset(); continue; }
        const auto dest = route.s("kParamRoutingDest", i == 0 ? "kRoutingDestFilter" : "kRoutingDestDirect");
        const auto toFx = unit(.01f * std::max(route.n("kParamFXBus1Level"), route.n("kParamFXBus2Level")));
        o.level = unit(q.n("kParamVolume", i == 3 ? .25f : .75f));
        if (o.level < .001f && toFx > 0.f) o.level = toFx;
        if (dest == "kRoutingDestNone" && toFx == 0.f) o.level = 0.f;
        const float balance = unit(route.n("kParamFilterBalance", 0.f) * .01f);
        o.filter1 = dest == "kRoutingDestFilter" ? 1.f - balance : 0.f;
        o.filter2 = dest == "kRoutingDestFilter" ? balance : 0.f;
        o.direct = dest == "kRoutingDestMaster" ? 1.f : 0.f;
        o.pan = std::clamp(q.n("kParamPan") / 50.f, -1.f, 1.f);
        o.pitch = std::clamp(q.n("kParamOctave") * 12.f + q.n("kParamPitch") +
                            q.n("kParamFine") * .01f + q.n("kParamCoarsePit"), -96.f, 96.f);
        o.unison = std::clamp(static_cast<int>(std::lround(q.n("kParamUnison", 1.f))), 1, 16);
        o.detune = unit(q.n("kParamDetune", .2f));
        o.width = unit(q.n("kParamDetuneWid", 100.f) * .01f);
        o.blend = unit(q.n("kParamUnisonBlend", 75.f) * .01f);
        const auto stack = q.s("kParamUnisonStack");
        if (stack.find("Oct") != SV::npos) o.stack = 12;
        else if (stack.find("Fifth") != SV::npos) o.stack = 7;

        SV type = q.s("kParamType", "kOsc_WT");
        if (i == 3) type = "kOsc_Noise";
        if (i == 4) type = "kOsc_Sub";
        auto bodyName = std::string(type.starts_with("kOsc_") ? type.substr(5) : type) + "Osc" + suffix;
        const auto& body = module.get(bodyName);
        const auto& settings = body.params();
        o.phase = unit(settings.n("kParamInitialPhase", 180.f) / 360.f);
        o.randomPhase = unit(settings.n("kParamRandomPhase", i < 3 ? 100.f : 0.f) / 100.f);
        auto warpAmount = [&](SV key) {
            const float raw = settings.n(key);
            return std::clamp(std::abs(raw) > 1.f ? raw * .01f : raw, -1.f, 1.f);
        };
        o.warps[0] = warpFor(p, settings.s("kParamWarpMenu"), warpAmount("kParamWarp"), i);
        o.warps[1] = warpFor(p, settings.s("kParamWarpMenu2"), warpAmount("kParamWarp2"), i);
        o.table.reset();
        if (type == "kOsc_WT" || type == "kOsc_Wavetable") {
            const SV ref = body.s("relativePathToWT");
            auto values = sampleValues(body.get("embeddedWTData"), 256 * cycleSize);
            if (!values.empty() && values.size() % cycleSize == 0) o.table = makeTable(std::move(values));
            else o.table = tableFor(p, assets, ref, true);
            o.label = ref.empty() ? "Default Shapes" : fs::path(ref).stem().string();
            o.position = unit((settings.n("kParamTablePos", 1.f) - 1.f) / 255.f);
        } else if (type == "kOsc_Sub") {
            const SV shape = settings.s("kParamShape", "kSine");
            const std::array<SV, 6> shapes{"kSine", "kRoundRect", "kTriangle", "kSquare", "kSaw", "kPulse"};
            auto it = std::find(shapes.begin(), shapes.end(), shape);
            int s = it == shapes.end() ? 0 : static_cast<int>(it - shapes.begin());
            o.table = basicTable(s);
            o.label = std::string(shapes[s].substr(1));
        } else if (type == "kOsc_Noise") {
            o.kind = OscKind::Noise;
            o.tracking = q.n("kParamPitchTrack",settings.n("kParamPitchTrack")) > .5f;
            o.loop = settings.n("kParamOneShot") < .5f;
            const auto ref = body.s("relativePathToNoiseSample");
            o.sample = embeddedAudio(body, "embeddedNoiseData");
            if (!o.sample && !ref.empty()) o.sample = assets.audio(assets.find(ref, "Noises"));
            if (!o.sample && !ref.empty()) issue(p, "Missing noise sample: " + std::string(ref));
            o.label = ref.empty() ? std::string(settings.s("kParamNoiseType", "White")) : fs::path(ref).stem().string();
            noiseType(o, settings.s("kParamNoiseType"));
        } else if (type == "kOsc_Sample" || type == "kOsc_Granular" || type == "kOsc_Spectral") {
            o.kind = type == "kOsc_Granular" ? OscKind::Granular : OscKind::Sample;
            auto ref = body.s("samplePathRelative");
            o.label = fs::path(ref).stem().string();
            o.sample = embeddedAudio(body, "embeddedSampleData");
            if (!o.sample) o.sample = assets.audio(assets.find(ref, "Samples"));
            o.root = std::clamp(static_cast<int>(body.n("baseNote", o.sample && o.sample->root >= 0 ? o.sample->root : 60)), 0, 127);
            o.start = unit(q.n("kParamStart") * .01f);
            o.loopStart = unit(q.n("kParamLoopStart") * .01f);
            o.loopEnd = unit(q.n("kParamLoopEnd",100) * .01f);
            o.pingPong = q.s("kParamLoopMode") == "kPingPong";
            o.loop = q.n("kParamLoopEnable",settings.n("kParamLoopEnable",settings.n("kParamLoop"))) > .5f ||
                (o.loopEnd > o.loopStart && (o.loopEnd < 1.f || o.pingPong));
            o.scan = std::clamp(q.n("kParamScanRate",1.f),-4.f,4.f);
            o.density = std::clamp(settings.n("kParamDensity", 4), .2f, 32.f);
            o.grainLength = std::clamp(settings.n("kParamGrainLength", .25f), .02f, 1.8f);
            o.grainJitter = unit(settings.n("kParamRandomOffset") * .01f);
            o.grainPan = unit(settings.n("kParamRandomPan") * .01f);
            if (!o.sample) issue(p, "Missing sample: " + std::string(ref));
            if (type == "kOsc_Granular") issue(p, "Granular oscillator uses Elexerum's grain engine");
            if (type == "kOsc_Spectral") issue(p, "Spectral oscillator plays its sample without resynthesis");
        } else if (type == "kOsc_MultiSample") {
            o.kind = OscKind::Multisample;
            readMultisample(p, assets, o, body);
        } else {
            o.enabled = false;
            issue(p, "Unknown oscillator type: " + std::string(type));
        }
    }

    for (int i = 0; i < 2; ++i) {
        const auto& q = state.get("VoiceFilter" + std::to_string(i)).params();
        auto& f = p.filters[i];
        auto type = q.s("kParamType", "MgL12");
        f = getFilter(type);
        f.enabled = q.n("kParamEnable") > .5f;
        f.cut = unit(q.n("kParamFreq", 1.f));
        f.resonance = unit(q.n("kParamReso", 10.f) * .01f);
        f.drive = unit(q.n("kParamDrive") * .01f);
        f.wet = unit(q.n("kParamWet", 100.f) * .01f);
        f.keytrack = unit(q.n("kParamKeyTrack") * .01f);
        if (f.enabled && !(type.starts_with("MgL") || type == "L18" || type == "B12" ||
            type == "B24" || type == "H18" || type == "H24"))
            issue(p, "Filter approximation: " + std::string(type));
    }

    for (int i = 0; i < 4; ++i) {
        const auto& q = state.get("Env" + std::to_string(i)).params();
        auto& e = p.env[i];
        e.attack = std::clamp(q.n("kParamAttack", .005f), 0.f, 20.f);
        e.hold = std::clamp(q.n("kParamHold"), 0.f, 20.f);
        e.decay = std::clamp(q.n("kParamDecay", 2.f), 0.f, 20.f);
        e.sustain = unit(q.n("kParamSustain", 1.f));
        e.release = std::clamp(q.n("kParamRelease", .075f), 0.f, 20.f);
        e.attackCurve = envCurve(q.n("kParamCurve1", 50.f) * .01f);
        e.decayCurve = envCurve(q.n("kParamCurve2", 66.6f) * .01f);
        e.releaseCurve = envCurve(q.n("kParamCurve3", 66.6f) * .01f);
    }
    for (int i = 0; i < 10; ++i) {
        const auto& l = state.get("LFO" + std::to_string(i));
        const auto& q = l.params();
        auto& f = p.lfos[i];
        f.synced = q.n("kParamBeatSync", 1.f) > .5f;
        f.rate = std::clamp(q.n("kParamRate", 6.25f), .0001f, 100.f);
        if (f.synced) {
            const float norm = std::pow(f.rate * .01f, .25f);
            f.rate = std::exp2(static_cast<float>(std::lround(norm * 14)) - 7.f);
            if (q.n("kParamDotted") > .5f) f.rate *= 2.f / 3.f;
            if (q.n("kParamTriplets") > .5f) f.rate *= 1.5f;
        }
        f.oneShot = q.s("kParamMode") == "Envelope";
        f.free = q.s("kParamMode") == "Free";
        f.phase = unit(q.n("kParamPhase") / 360.f);
        f.delay = std::clamp(q.n("kParamDelay"), 0.f, 20.f);
        f.rise = std::clamp(q.n("kParamRise"), 0.f, 20.f);
        const auto& curve = l.get("curveData");
        auto x = sampleValues(curve.get("xVals"), 480);
        auto y = sampleValues(curve.get("yVals"), 480);
        auto t = sampleValues(curve.get("curveVals"), 480);
        auto end = std::find_if(x.begin(), x.end(), [](float a) { return a >= .99999f; });
        if (end != x.end() && y.size() >= static_cast<size_t>(end - x.begin() + 1)) {
            y.resize(end - x.begin() + 1);
            x.resize(y.size());
            shapeLfo(f, std::move(x), y, t);
        }
    }
    for (int i = 0; i < 8; ++i) {
        const auto& m = state.get("Macro" + std::to_string(i));
        p.macros[i] = unit(m.params().n("kParamValue") * .01f);
        if (auto name = m.s("name"); !name.empty()) p.macroNames[i] = name;
    }

    std::map<std::pair<std::string,int>, int> fxIndices;
    int physicalIndex{};
    for (int r = 0; r < 3; ++r) {
        const auto& rack = state.get("FXRack" + std::to_string(r)).get("FX").array();
        if (!rack.empty() && r > 0) issue(p, "Parallel Serum FX buses folded into the main insert chain");
        for (const auto& row : rack) {
            const int rackIndex = physicalIndex++;
            for (const auto& [key, value] : row.map()) {
                if (!SV(key).starts_with("FX")) continue;
                if (key == "FXSplit" || key == "FXSplit3") {
                    issue(p, "FX crossover routing is flattened");
                    continue;
                }
                constexpr std::array<SV, 13> supported{"FXDistortion","FXDelay","FXReverb","FXConv",
                    "FXChorus","FXFlanger","FXPhaser","FXHyperD","FXComp","FXEQ","FXFilter","FXUtils","FXBode"};
                if (std::find(supported.begin(), supported.end(), key) == supported.end()) {
                    issue(p, "Unsupported effect: " + key);
                    continue;
                }
                if (p.effects.size() >= 24) break;
                const int i = static_cast<int>(p.effects.size());
                const auto id = static_cast<int>(row.n("id", row.n("ID", value.n("moduleID", rackIndex))));
                fxIndices[{key, id}] = i;
                auto e = fx2(p, key, value.params());
                if (row.n("bypass", row.n("bypassed")) > .5f) e.wet = 0.f;
                p.effects.push_back(e);
            }
        }
    }
    int skipped{};
    for (int i = 0; i < 64; ++i) {
        const auto& m = state.get("ModSlot" + std::to_string(i));
        const auto& source = m.get("source").array();
        if (source.empty()) continue;
        const auto& q = m.params();
        float amount = q.n("kParamAmount") * .01f;
        if (std::abs(amount) < .00001f || q.n("kParamBypass") > .5f) continue;
        const auto module = m.s("destModuleTypeString");
        const auto name = m.s("destModuleParamName");
        const auto target = target2(module, name);
        int id = static_cast<int>(m.n("destModuleID"));
        auto sourceId = [](float id) {
            const int n = static_cast<int>(id);
            return n == 59 ? 22 : (n > 0 && n <= 38) ? n : 0;
        };
        const int src = sourceId(source[0].number());
        const int aux = source.size() > 1 ? sourceId(source[1].number()) : 0;
        if (!target || !src || id < 0 || (source.size() > 1 && source[1].number() && !aux)) {
            ++skipped;
            continue;
        }
        amount *= unit(q.n("kParamOut",100) * .01f);
        if (module.starts_with("FX")) {
            auto it = fxIndices.find({std::string(module), id});
            if (it == fxIndices.end()) { ++skipped; continue; }
            id = it->second;
        }
        if (*target == ModTarget::Pan) amount *= 2.f;
        if (*target == ModTarget::Pitch || *target == ModTarget::Tuning) {
            amount *= name == "kParamFine" ? 2.f : name == "kParamPitch" ? 24.f :
                      name == "kParamOctave" ? 96.f : 128.f;
        }
        p.mods.push_back({src, aux, id, *target, amount, q.n("kParamBipolar") > .5f});
    }
    if (skipped) issue(p, "Unmapped modulation routes: " + std::to_string(skipped));
}

int stepped(float n, std::initializer_list<int> divisors)
{
    for (int d : divisors) {
        const float v = n * d;
        if (std::abs(v - std::round(v)) < .001f) return static_cast<int>(std::round(v));
    }
    return static_cast<int>(std::round(n * *divisors.begin()));
}

Filter filter1(Patch& p, float mode)
{
    const int index = stepped(mode, {95, 89, 88});
    Filter f;
    if (index >= 8 && index < 12) f.mode = FilterMode::High;
    else if (index >= 12 && index < 14) f.mode = FilterMode::Band;
    else if (index >= 14 && index < 16) f.mode = FilterMode::Peak;
    else if (index >= 16 && index < 18) f.mode = FilterMode::Notch;
    if (index == 2 || index == 3 || index == 6 || index == 7 ||
        index == 10 || index == 11 || index == 13 || index == 15 || index == 17) f.stages = 2;
    if (index >= 18) issue(p, "Serum 1 specialty filter approximated (index " + std::to_string(index) + ")");
    return f;
}

float s1EnvelopeTime(float n) { return 32.f * n * n * n * n; }

int source1(unsigned src)
{
    if (src >= 1 && src <= 4) return static_cast<int>(src);
    if (src >= 5 && src <= 12) return static_cast<int>(src) + 1;
    if (src >= 13 && src <= 16) return static_cast<int>(src) + 3;
    if (src == 19) return 20;
    if (src >= 20 && src <= 23) return static_cast<int>(src) + 1;
    if (src >= 24 && src <= 27) return static_cast<int>(src) + 1;
    if (src == 28) return 33;
    if (src == 32) return 37;
    if (src == 33) return 38;
    return 0;
}

std::optional<Mod> mod1(int dest, Mod m)
{
    using M = ModTarget;
    for (int i = 0; i < 2; ++i) {
        if (dest < 1 + 13 * i || dest > 13 + 13 * i) continue;
        m.index = i;
        switch (dest - 13 * i) {
            case 1: m.target = M::Level; break;
            case 2: m.target = M::Pan; m.amount *= 2; break;
            case 3: m.target = M::Pitch; m.amount *= 96; break;
            case 4: m.target = M::Pitch; m.amount *= 24; break;
            case 5: m.target = M::Pitch; m.amount *= 2; break;
            case 7: m.target = M::Detune; break;
            case 9: m.target = M::Warp1; break;
            case 10: m.target = M::Pitch; m.amount *= 128; break;
            case 11: m.target = M::Position; break;
            default: return {};
        }
        return m;
    }
    m.index = 0;
    switch (dest) {
        case 0: m.target = M::Master; return m;
        case 27: m.index = 3; m.target = M::Level; return m;
        case 28: m.index = 3; m.target = M::Pitch; m.amount *= 96; return m;
        case 30: m.index = 3; m.target = M::Pan; m.amount *= 2; return m;
        case 33: m.index = 4; m.target = M::Level; return m;
        case 34: m.index = 4; m.target = M::Pan; m.amount *= 2; return m;
        case 45: m.target = M::Cutoff; return m;
        case 46: m.target = M::Resonance; return m;
        case 47: m.target = M::Drive; return m;
        case 49: m.target = M::FilterMix; return m;
        case 80: m.target = M::Tuning; m.amount *= 128; return m;
        case 222: m.target = M::Amp; return m;
        default: break;
    }
    if (dest >= 61 && dest <= 64) {
        m.index = dest - 61;
        m.target = M::LfoRate;
        return m;
    }
    for (int i = 0; i < 3; ++i) {
        const int start = i == 0 ? 35 : i == 1 ? 51 : 56;
        const int delta = dest - start;
        if (delta >= 0 && delta < 5 && delta != 1) {
            constexpr M targets[]{M::Attack, M::Attack, M::Decay, M::Sustain, M::Release};
            m.index = i;
            m.target = targets[delta];
            return m;
        }
    }
    return {};
}

void readSerum1(Patch& p, Assets& assets, View b)
{
    if (b.size() < 62 || !magic(b, 8, "FPCh") || !magic(b, 16, "XfsX"))
        throw std::runtime_error("This FXP does not contain a Serum 1 program");
    const size_t length = integer(b, 56, 4, true);
    if (length > b.size() - 60) throw std::runtime_error("Truncated FXP");
    const auto payload = b.subspan(60, length);
    auto [contents, consumed] = inflateOne(payload, 4 * 1024 * 1024);
    const View state(contents);
    if (contents.size() < 0x4208) throw std::runtime_error("Unsupported Serum 1 state layout");
    Bytes sampleData;
    const auto aBytes = integer(state, 0x4968);
    const auto bBytes = integer(state, 0x496c);
    const int noiseInfo = static_cast<int>(integer(state, 0x4970, 1));
    const int noiseChannels = static_cast<int>(integer(state, 0x4971, 1));
    // Some releases write a four- or eight-byte trailer after the two streams.
    if ((aBytes || bBytes || noiseChannels || noiseInfo) && payload.size() - consumed > 8) {
        try { sampleData = inflateOne(payload.subspan(consumed), maxPresetBytes).first; }
        catch (const std::runtime_error&) { issue(p, "Could not decode embedded Serum 1 audio"); }
    }

    p.format = 1;
    auto name = fixedString(b, 28, 28);
    if (p.name.empty() && !name.empty()) p.name = std::move(name);
    if (p.name.empty()) p.name = "Serum 1 Program";
    p.author = fixedString(state, 0x49a0, 48);
    auto param = [&](int id) {
        auto pos = id < 228 ? 0x3460 + 4 * id : 0x4ae0 + 4 * (id - 228);
        return unit(f32(state, pos));
    };

    size_t global{};
    for (auto offset : {0x4c48, 0x4c44, 0x4b9c}) {
        if (state.size() >= static_cast<size_t>(offset + 0x64) && f32(state, offset) == .5f &&
            f32(state, offset + 0x20) == .5f && f32(state, offset + 0x30) == 1.f) {
            global = offset;
            break;
        }
    }
    auto setting = [&](size_t offset, float fallback) { return global ? f32(state, global + offset) : fallback; };
    p.master = param(0);
    p.tuning = (param(80) - .5f) * 128.f;
    p.polyphony = setting(0x10, 0) > .5f ? 1 :
        std::clamp(static_cast<int>(std::lround(setting(0x2c, 15.f/31.f) * 31.f)) + 1, 1, 32);
    p.legato = p.polyphony == 1 && setting(0x14, 0) > .5f;
    p.glide = std::min(2.f, s1EnvelopeTime(param(65)));
    p.bendUp = std::abs(48 * param(166) - 24);
    p.bendDown = std::abs(48 * param(167) - 24);

    const std::array<SV,24> warps{"","kSync","kSync","kSync","kBendPos","kBendNeg",
        "kBendBoth","kPWM","kAsym","kAsym","kAsym","kFlip","kMirror","Remap 1","Remap 2","Remap 3",
        "Remap 4","kQuantize","kFM_OSC","kAM_OSC","kRM_OSC","kFM_NOISE","kFM_SUB",""};
    for (int i = 0; i < 2; ++i) {
        auto& o = p.osc[i];
        const auto base = 1 + 13 * i;
        const bool usedAsWarp = std::abs(param(168 + (1-i)) * 23.f - 19.f) <= 1.01f;
        o.enabled = param(212 + i) > .5f;
        o.tracking = param(164 + i) > .5f;
        o.level = param(base);
        o.pan = param(base + 1) * 2.f - 1.f;
        o.pitch = std::round(param(base + 2) * 8.f - 4.f) * 12.f +
            std::round(param(base + 3) * 24.f - 12.f) + 2.f * param(base + 4) - 1.f +
            (param(base + 9) - .5f) * 128.f;
        o.unison = std::clamp(static_cast<int>(std::lround(param(base + 5) * 16)), 1, 16);
        o.detune = param(base + 6);
        o.blend = param(base + 7);
        o.position = param(base + 10);
        o.randomPhase = param(base + 11);
        o.phase = param(base + 12);
        o.width = param(172 + i);
        o.range = std::clamp(48.f * setting(0x38 + 4 * i, 2.f/48.f), .1f, 48.f);
        o.filter1 = param(40 + i);
        o.warps[0] = warpFor(p, warps[stepped(param(168 + i), {23})], param(base + 8), i);
        if (o.warps[0].source >= 0 && o.warps[0].source < 3) o.warps[0].source = 1 - i;
        auto ref = fixedString(state, 0x3c08 + i * 512, 512);
        o.label = ref.empty() ? "Saw" : std::filesystem::path(ref).stem().string();
        o.builtinTableIndex = -1;
        o.table.reset();
        if (!o.enabled && !usedAsWarp) continue;
        const auto start = i == 0 ? 0 : aBytes;
        const auto count = i == 0 ? aBytes : bBytes;
        if (count && count % (cycleSize * 4) == 0 && count <= 256 * cycleSize * 4 &&
            start <= sampleData.size() && count <= sampleData.size() - start) {
            std::vector<float> wave(count / 4);
            for (size_t j = 0; j < wave.size(); ++j) wave[j] = f32(sampleData, start + 4 * j);
            o.table = makeTable(std::move(wave));
        } else {
            o.table = tableFor(p, assets, ref, false);
            if (count) issue(p, "Embedded wavetable data is incomplete");
        }
    }
    auto& n = p.osc[3];
    n.enabled = param(214) > .5f;
    n.filter1 = param(42);
    n.level = param(27);
    n.pitch = (param(28) - .5f) * 96.f;
    n.pan = 2.f * param(30) - 1.f;
    n.randomPhase = param(31);
    n.phase = param(32);
    n.tracking = setting(0x28, 0) > .5f;
    n.loop = setting(0x24, 0) < .5f;
    auto noisePath = fixedString(state, 0x4008, 512);
    n.label = noisePath.empty() ? "White" : fs::path(noisePath).stem().string();
    const bool noiseUsedAsWarp = stepped(param(168), {23}) == 21 || stepped(param(169), {23}) == 21;
    if (n.enabled || noiseUsedAsWarp) {
        const auto start = aBytes + bBytes;
        const int channels = noiseChannels == 1 || noiseChannels == 2 ? noiseChannels : noiseInfo == 2 ? 2 : 1;
        if (start < sampleData.size() && (sampleData.size() - start) % (4 * channels) == 0) {
            auto a = std::make_shared<Audio>();
            const size_t count = (sampleData.size() - start) / (4 * channels);
            a->left.resize(count);
            if (channels == 2) a->right.resize(count);
            for (size_t j = 0; j < count; ++j) {
                a->left[j] = std::clamp(f32(sampleData, start + j * channels * 4), -8.f, 8.f);
                if (channels == 2) a->right[j] = std::clamp(f32(sampleData, start + j * 8 + 4), -8.f, 8.f);
            }
            n.sample = std::move(a);
        } else if (!noisePath.empty()) {
            n.sample = assets.audio(assets.find(noisePath, "Noises"));
            if (!n.sample) issue(p, "Missing noise sample: " + noisePath + " (white noise substituted)");
        }
    }

    auto& sub = p.osc[4];
    sub.enabled = param(215) > .5f;
    sub.level = param(33);
    sub.pan = 2.f * param(34) - 1.f;
    sub.filter1 = param(43);
    sub.pitch = 12.f * std::round(param(171) * 8.f - 4.f);
    const auto shape = std::clamp(stepped(param(170), {5,4}), 0, 5);
    sub.table = basicTable(shape);
    sub.randomPhase = 0.f;
    const std::array<const char*,6> names{"Sine","Rounded","Triangle","Square","Saw","Pulse"};
    sub.label = names[shape];

    auto& filter = p.filters[0];
    filter = filter1(p, param(44));
    filter.enabled = param(216) > .5f;
    filter.cut = param(45);
    filter.resonance = param(46);
    filter.drive = param(47);
    filter.wet = param(49);
    filter.keytrack = unit(setting(0x34, 0));
    for (int i = 0; i < 3; ++i) {
        const int idx = i == 0 ? 35 : i == 1 ? 51 : 56;
        const int curve = 71 + 3 * i;
        auto& e = p.env[i];
        e.attack = s1EnvelopeTime(param(idx));
        e.hold = s1EnvelopeTime(param(idx + 1));
        e.decay = s1EnvelopeTime(param(idx + 2));
        e.sustain = param(idx + 3);
        e.release = s1EnvelopeTime(param(idx + 4));
        e.attackCurve = envCurve(param(curve));
        e.decayCurve = envCurve(param(curve + 1));
        e.releaseCurve = envCurve(param(curve + 2));
    }
    for (int i = 0; i < 4; ++i) {
        p.macros[i] = param(218 + i);
        auto m = fixedString(state, 0x4a60 + 32 * i, 32);
        if (!m.empty()) p.macroNames[i] = std::move(m);
    }
    for (int i = 0; i < 8; ++i) {
        auto& l = p.lfos[i];
        const size_t base = 0x84d8 + i * 0x2d28;
        const bool modern = state.size() >= base + 0x2d28;
        const size_t old = (i < 4 ? 0x280 : 0x1b70) + (i % 4) * 520;
        const size_t flags = (i < 4 ? 0x1ae0 : 0x6db8) + (i % 4);
        auto flag = [&](int n) {
            return integer(state, modern ? base + 0x2d08 + n : flags + 0x14 + 4 * n, 1) != 0;
        };
        l.synced = !flag(1);
        l.oneShot = flag(4) && flag(5);
        l.free = !flag(4);
        const float rate = i < 4 ? param(61 + i) : state.size() >= 28000 ? param(256 + i) : .5f;
        l.rate = l.synced ? std::exp2((std::round(rate * 228) - 114.f) / 16.f) :
            std::max(.01f, 100.f * std::pow(rate, 4.f));
        if (l.synced && flag(2)) l.rate *= 2.f/3.f;
        if (l.synced && flag(3)) l.rate *= 1.5f;
        std::vector<float> x, y, t;
        for (int j = 0; j < (modern ? 480 : 65); ++j) {
            auto v = [&](size_t mod, size_t classic) {
                return static_cast<float>(f64(state, (modern ? base + mod : old + classic) + 8 * j));
            };
            x.push_back(v(0x0f08, 2080));
            y.push_back(v(0x1e08, 4160));
            t.push_back(v(0x0008, 0));
            if (x.back() >= .99999f) break;
        }
        shapeLfo(l, std::move(x), y, t);
    }

    std::vector<std::pair<int, Effect>> rack;
    std::array<int,10> fxSlots;
    fxSlots.fill(-1);
    for (int i = 0; i < 10; ++i) {
        if (param(154 + i) < .5f) continue;
        Effect e;
        switch (i) {
            case 0: e.kind = FxKind::Distortion; e.wet = param(96); e.drive = param(97); break;
            case 1: e.kind = FxKind::Flanger; e.wet = param(103); e.rate = .03f + 9.f * std::pow(param(105),4.f);
                    e.time = .003f; e.depth = param(106); e.feedback = .8f * param(107); break;
            case 2: e.kind = FxKind::Phaser; e.wet = param(109); e.rate = .03f + 9.f * std::pow(param(111),4.f);
                    e.depth = param(112); e.frequency = param(113); e.feedback = .8f * param(114); break;
            case 3: e.kind = FxKind::Chorus; e.wet = param(116); e.rate = .03f + 9.f * std::pow(param(118),4.f);
                    e.time = .006f + .03f * param(119); e.depth = param(121); e.feedback = param(122); break;
            case 4: e.kind = FxKind::Delay; e.wet = param(124); e.feedback = param(132); e.sync = param(127) > .5f;
                    e.time = e.sync ? .5f * std::exp2(8.f * param(129) - 5.f) : .005f + .995f * param(129);
                    e.timeR = e.sync ? .5f * std::exp2(8.f * param(130) - 5.f) : .005f + .995f * param(130);
                    e.variant = param(131) > .24f; break;
            case 5: e.kind = FxKind::Compressor; e.wet = .75f; e.frequency = -60.f + 60.f * param(135);
                    e.depth = 1.f + 9.f * param(136); e.time = .02f + .6f * param(138);
                    e.gain = 18.f * param(139); e.variant = param(140) > .5f; break;
            case 6: e.kind = FxKind::Reverb; e.wet = param(81); e.time = .8f + 11.2f * param(83); break;
            case 7: e.kind = FxKind::EQ; e.frequency = cutoffHz(param(88));
                    e.frequency2 = cutoffHz(param(89)); e.gain = 48.f * param(92) - 24.f;
                    e.gain2 = 48.f * param(93) - 24.f; break;
            case 8: e.kind = FxKind::Filter; e.filter = filter1(p, param(142)); e.filter.enabled = true;
                    e.wet = param(141); e.frequency = param(143); e.resonance = param(144); e.drive = param(145); break;
            case 9: e.kind = FxKind::Chorus; e.variant = 1; e.wet = std::max(param(147), param(153));
                    e.depth = param(149); e.rate = .12f + 3.f * param(148); e.time = .014f; break;
        }
        const auto order = std::min<unsigned>(9, static_cast<unsigned>(integer(state, 0x3be0 + 4 * i)));
        rack.emplace_back(static_cast<int>(order * 10) + i, e);
    }
    std::sort(rack.begin(), rack.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [i, fx] : rack) {
        fxSlots[i % 10] = static_cast<int>(p.effects.size());
        p.effects.push_back(fx);
    }
    int skipped{};
    for (int i = 0; i < 32; ++i) {
        size_t pos = i * 40;
        auto marker = [&](size_t at) {
            return integer(state, at + 33, 1) == 128 && integer(state, at + 34, 1) == static_cast<unsigned>(i) &&
                   integer(state, at + 35, 1) == 255;
        };
        if (i >= 16) {
            pos = 0;
            for (size_t j = 0x4d00; j + 40 <= state.size(); ++j)
                if (marker(j)) { pos = j; break; }
            if (!pos) continue;
        } else if (!marker(pos)) continue;
        const auto src = integer(state, pos + 0x14, 2);
        const auto aux = integer(state, pos + 0x16, 2);
        const int dest = static_cast<int>(integer(state, pos + 0x1a, 2));
        float amount = std::clamp(f32(state, pos + 4), -1.f, 1.f) * unit(f32(state, pos + 8));
        if (!src || std::abs(amount) < .00001f) continue;
        Mod m{source1(static_cast<unsigned>(src)), source1(static_cast<unsigned>(aux)), 0,
            ModTarget::Level, amount, integer(state, pos + 0x0c, 1) == 1};
        if (!m.source || (aux && !m.aux)) { ++skipped; continue; }
        if (auto entry = mod1(dest, m)) { p.mods.push_back(*entry); continue; }
        const std::array<std::array<int,4>, 10> targets{{
            {{96,97,-1,-1}},{{103,-1,105,-1}},{{109,-1,111,113}},{{116,-1,118,123}},
            {{124,-1,-1,125}},{{-1,-1,-1,-1}},{{81,-1,-1,-1}},{{-1,-1,-1,88}},
            {{141,145,-1,143}},{{147,-1,148,-1}}
        }};
        bool found{};
        for (int fx = 0; fx < 10 && !found; ++fx) {
            if (fxSlots[fx] < 0) continue;
            for (int k = 0; k < 4; ++k) {
                if (dest != targets[fx][k]) continue;
                constexpr std::array mods{ModTarget::FxWet,ModTarget::FxDrive,ModTarget::FxRate,ModTarget::FxFrequency};
                m.target = mods[k];
                m.index = fxSlots[fx];
                p.mods.push_back(m);
                found = true;
                break;
            }
        }
        if (!found) ++skipped;
    }
    if (skipped) issue(p, "Unmapped modulation routes: " + std::to_string(skipped));
}

} // namespace

std::shared_ptr<Patch> importPreset(Bytes bytes, const fs::path& origin, const fs::path& library)
{
    if (bytes.empty() || bytes.size() > maxPresetBytes) throw std::runtime_error("Preset is empty or too large");
    auto patch = initPatch();
    patch->origin = origin;
    patch->library = library;
    patch->name = origin.stem().string();
    Assets assets(*patch);
    const View input(bytes);
    size_t firstNonWs = 0;
    while (firstNonWs < input.size() && std::isspace(static_cast<unsigned char>(input[firstNonWs]))) ++firstNonWs;
    if (firstNonWs < input.size() && input[firstNonWs] == '{') {
        return parseElxp(input, origin, library);
    }
    if (magic(input, 0, SV("XferJson\0", 9))) {
        readSerum2(*patch, assets, input);
        if (patch->name.empty()) patch->name = "Serum 2 Program";
    } else if (magic(input, 0, "CcnK")) readSerum1(*patch, assets, input);
    else throw std::runtime_error("Expected a Serum (.fxp, .SerumPreset) or Elexerum (.elxp) file");
    patch->original = std::move(bytes);
    return patch;
}

std::shared_ptr<Patch> importFile(const std::filesystem::path& path,
                                 const std::filesystem::path& library)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Could not open the preset");
    const auto size = file.tellg();
    if (size <= 0 || static_cast<std::uint64_t>(size) > maxPresetBytes)
        throw std::runtime_error("Preset is empty or too large");
    Bytes bytes(static_cast<size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size))
        throw std::runtime_error("Could not read the preset");
    return importPreset(std::move(bytes), path, library);
}

std::shared_ptr<const Table> loadWavetableFile(const std::filesystem::path& path)
{
    Patch dummy;
    Assets assets(dummy);
    return assets.tableFromFile(path);
}

} // namespace elexerum
