#include "Model.hpp"
#include <Accelerate/Accelerate.h>
#include <cctype>
#include <stdexcept>

namespace elexerum {

float Table::at(float phase, float position, int band) const noexcept
{
    if (frames <= 0) return 0.f;
    const auto& data = bands[std::clamp(band, 0, tableBands - 1)];
    if (data.size() < static_cast<std::size_t>(frames) * cycleSize) return 0.f;
    const float x = wrap(phase) * cycleSize;
    const int index = static_cast<int>(x) & (cycleSize - 1);
    const int next = (index + 1) & (cycleSize - 1);
    const float frame = std::clamp(position, 0.f, static_cast<float>(frames - 1));
    const auto offset = static_cast<std::size_t>(frame) * cycleSize;
    const auto nextOffset = std::min(offset + cycleSize, static_cast<std::size_t>(frames - 1) * cycleSize);
    const float frac = x - std::floor(x);
    const float a = mix(data[offset + index], data[offset + next], frac);
    const float b = mix(data[nextOffset + index], data[nextOffset + next], frac);
    return mix(a, b, frame - std::floor(frame));
}

std::shared_ptr<const Table> makeTable(std::vector<float> samples)
{
    if (samples.empty() || samples.size() % cycleSize || samples.size() > 256 * cycleSize)
        throw std::runtime_error("Invalid wavetable frame count");
    auto table = std::make_shared<Table>();
    table->frames = static_cast<int>(samples.size() / cycleSize);
    table->bands[0] = std::move(samples);
    for (int band = 1; band < tableBands; ++band) table->bands[band].resize(table->bands[0].size());

    constexpr vDSP_Length exponent = 11;
    auto setup = vDSP_create_fftsetup(exponent, kFFTRadix2);
    if (!setup) throw std::runtime_error("Could not prepare wavetable FFT");
    struct Cleanup { FFTSetup setup; ~Cleanup() { vDSP_destroy_fftsetup(setup); } } cleanup{setup};
    std::array<float, cycleSize> real{}, imag{}, filteredReal{}, filteredImag{};
    DSPSplitComplex source{real.data(), imag.data()}, filtered{filteredReal.data(), filteredImag.data()};
    for (int frame = 0; frame < table->frames; ++frame) {
        const std::size_t offset = static_cast<std::size_t>(frame) * cycleSize;
        auto first = table->bands[0].begin() + static_cast<std::ptrdiff_t>(offset);
        for (int i = 0; i < cycleSize; ++i) {
            const float sample = first[i];
            real[i] = std::isfinite(sample) ? std::clamp(sample, -4.f, 4.f) : 0.f;
            first[i] = real[i];
        }
        imag.fill(0.f);
        vDSP_fft_zip(setup, &source, 1, exponent, FFT_FORWARD);
        for (int band = 1; band < tableBands; ++band) {
            const int maxHarmonic = 512 >> (band - 1);
            filteredReal.fill(0.f);
            filteredImag.fill(0.f);
            for (int i = 0; i <= maxHarmonic; ++i) {
                filteredReal[i] = real[i];
                filteredImag[i] = imag[i];
                if (!i) continue;
                filteredReal[cycleSize - i] = real[cycleSize - i];
                filteredImag[cycleSize - i] = imag[cycleSize - i];
            }
            vDSP_fft_zip(setup, &filtered, 1, exponent, FFT_INVERSE);
            auto target = table->bands[band].begin() + static_cast<std::ptrdiff_t>(offset);
            for (int i = 0; i < cycleSize; ++i) target[i] = filteredReal[i] / cycleSize;
        }
    }
    return table;
}

std::shared_ptr<const Table> basicTable(int shape)
{
    static const auto shapes = [] {
        std::array<std::shared_ptr<const Table>, 6> result;
        for (int s = 0; s < 6; ++s) {
            std::vector<float> samples(cycleSize);
            for (int i = 0; i < cycleSize; ++i) {
                const float p = static_cast<float>(i) / cycleSize;
                const float a = std::sin(2.f * pi * p);
                switch (s) {
                    case 0: samples[i] = a; break;
                    case 1: samples[i] = std::tanh(3.f * a); break;
                    case 2: samples[i] = 1.f - 4.f * std::abs(wrap(p + .25f) - .5f); break;
                    case 3: samples[i] = p < .5f ? 1.f : -1.f; break;
                    case 4: samples[i] = 2.f * wrap(p + .5f) - 1.f; break;
                    case 5: samples[i] = p < .25f ? 1.f : -.33333f; break;
                }
            }
            result[s] = makeTable(std::move(samples));
        }
        return result;
    }();
    return shapes[std::clamp(shape, 0, 5)];
}

namespace {
constexpr std::array<BuiltinTableInfo, builtinTableCount> kBuiltinTables{{
    {"basic_shapes",     "Basic Shapes",     "Classic"},
    {"analog_saw",       "Analog Saw",       "Classic"},
    {"pwm_pulse",        "PWM Pulse",        "Classic"},
    {"fm_bell",          "FM Bell",          "FM & Bells"},
    {"neuro_growl",      "Neuro Growl",      "Bass & Growl"},
    {"formant_choir",    "Formant Choir",    "Vocal & Pad"},
    {"acid_303",         "Acid 303",         "Bass & Growl"},
    {"metallic_ring",    "Metallic Ring",    "FM & Bells"},
    {"organ_drawbars",   "Organ Drawbars",   "Keys & Organ"},
    {"reese_stack",      "Reese Stack",      "Bass & Growl"},
    {"glass_harmonics",  "Glass Harmonics",  "Vocal & Pad"},
    {"digital_grit",     "Digital Grit",     "Digital"},
    {"supersaw_cluster", "Supersaw Cluster", "Classic"},
    {"vocal_monster",    "Vocal Monster",    "Bass & Growl"},
    {"spectral_chords",  "Spectral Chords",  "Vocal & Pad"},
    {"brass_ensemble",   "Brass Ensemble",   "Keys & Organ"},
    {"sync_lead",        "Sync Lead",        "Classic"},
    {"sub_harmonics",    "Sub Harmonics",    "Bass & Growl"},
}};

void normalizeFrame(float* frame)
{
    float mean = 0.f;
    for (int i = 0; i < cycleSize; ++i) mean += frame[i];
    mean /= static_cast<float>(cycleSize);
    float peak = 0.f;
    for (int i = 0; i < cycleSize; ++i) {
        frame[i] -= mean;
        peak = std::max(peak, std::abs(frame[i]));
    }
    if (peak > 1.e-5f) {
        const float inv = 0.96f / peak;
        for (int i = 0; i < cycleSize; ++i) frame[i] *= inv;
    }
}

std::shared_ptr<const Table> buildBuiltinTable(int index)
{
    auto synthFrames = [&](int numFrames, auto&& fn) {
        std::vector<float> data(static_cast<size_t>(numFrames) * cycleSize, 0.f);
        for (int f = 0; f < numFrames; ++f) {
            const float m = numFrames > 1 ? static_cast<float>(f) / static_cast<float>(numFrames - 1) : 0.f;
            float* dst = data.data() + static_cast<size_t>(f) * cycleSize;
            fn(f, m, dst);
            normalizeFrame(dst);
        }
        return makeTable(std::move(data));
    };

    switch (index) {
        case 0: { // Basic Shapes (6 classic frames: Sine, Triangle, Saw, Square, Pulse, Rounded)
            std::vector<float> data;
            for (int s : {0, 2, 4, 3, 5, 1}) {
                const auto& frame = basicTable(s)->bands[0];
                data.insert(data.end(), frame.begin(), frame.end());
            }
            return makeTable(std::move(data));
        }
        case 1: // Analog Saw (16 frames: warm soft saw -> resonant bright analog -> jagged harmonic boost)
            return synthFrames(16, [](int, float m, float* dst) {
                const int maxH = 6 + static_cast<int>(m * 58.f);
                const float resCenter = 3.f + m * 22.f;
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = 0.f;
                    for (int h = 1; h <= maxH; ++h) {
                        const float dist = (h - resCenter) / (2.5f + m * 4.f);
                        const float bump = 1.f + m * 1.4f * std::exp(-dist * dist);
                        y += (bump / static_cast<float>(h)) * std::sin(ph * h);
                    }
                    dst[i] = std::tanh(y * (1.1f + 1.2f * m));
                }
            });
        case 2: // PWM Pulse (32 frames: continuous pulse width 50% -> 4%)
            return synthFrames(32, [](int, float m, float* dst) {
                const float pw = mix(0.50f, 0.04f, m);
                for (int i = 0; i < cycleSize; ++i) {
                    const float p = static_cast<float>(i) / cycleSize;
                    const float edge = std::tanh(48.f * (p - pw));
                    const float start = std::tanh(48.f * p);
                    const float end = std::tanh(48.f * (1.f - p));
                    dst[i] = (p < pw ? 1.f : -1.f) * 0.7f + 0.3f * (start * end - edge);
                }
            });
        case 3: // FM Bell (32 frames: evolving FM index & modulator harmonic ratio)
            return synthFrames(32, [](int, float m, float* dst) {
                const float idx1 = 0.2f + 4.8f * m;
                const float idx2 = 2.5f * m * m;
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    const float mod = idx1 * std::sin(3.f * ph) + idx2 * std::sin(7.f * ph);
                    dst[i] = std::sin(ph + mod) + 0.35f * m * std::sin(2.f * ph + 0.5f * mod);
                }
            });
        case 4: // Neuro Growl (32 frames: aggressive formant & phase-folded sub/mid growl)
            return synthFrames(32, [](int, float m, float* dst) {
                const float f1 = 3.f + 11.f * m;
                const float f2 = 9.f + 19.f * (1.f - std::abs(2.f * m - 1.f));
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = 0.85f * std::sin(ph);
                    for (int h = 2; h <= 36; ++h) {
                        const float g1 = std::exp(-0.22f * (h - f1) * (h - f1));
                        const float g2 = std::exp(-0.15f * (h - f2) * (h - f2));
                        const float amp = (0.25f / h) + (0.65f * g1 + 0.5f * g2) / std::sqrt(static_cast<float>(h));
                        y += amp * std::sin(ph * h + m * 2.5f * std::cos(ph * (h % 5 + 1)));
                    }
                    dst[i] = std::tanh(y * (1.6f + 2.2f * m));
                }
            });
        case 5: // Formant Choir (32 frames: vowel morph A -> E -> I -> O -> U)
            return synthFrames(32, [](int, float m, float* dst) {
                constexpr float f1v[5]{6.f, 4.f, 2.5f, 4.5f, 2.8f};
                constexpr float f2v[5]{11.f, 18.f, 22.f, 8.f, 6.5f};
                constexpr float f3v[5]{24.f, 26.f, 29.f, 22.f, 20.f};
                const float seg = m * 4.f;
                const int k = std::clamp(static_cast<int>(seg), 0, 3);
                const float t = seg - k;
                const float c1 = mix(f1v[k], f1v[k + 1], t);
                const float c2 = mix(f2v[k], f2v[k + 1], t);
                const float c3 = mix(f3v[k], f3v[k + 1], t);
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = 0.45f * std::sin(ph);
                    for (int h = 2; h <= 34; ++h) {
                        const float e1 = std::exp(-0.28f * (h - c1) * (h - c1));
                        const float e2 = 0.75f * std::exp(-0.18f * (h - c2) * (h - c2));
                        const float e3 = 0.40f * std::exp(-0.12f * (h - c3) * (h - c3));
                        y += (e1 + e2 + e3) * std::sin(ph * h);
                    }
                    dst[i] = y;
                }
            });
        case 6: // Acid 303 (16 frames: saw -> squelchy resonant diode square)
            return synthFrames(16, [](int, float m, float* dst) {
                for (int i = 0; i < cycleSize; ++i) {
                    const float p = static_cast<float>(i) / cycleSize;
                    const float saw = 2.f * wrap(p + 0.5f) - 1.f;
                    const float sqr = p < mix(0.5f, 0.28f, m) ? 1.f : -1.f;
                    const float res = std::sin(2.f * pi * p * (4.f + 12.f * m)) * std::exp(-3.5f * p);
                    dst[i] = std::tanh((mix(saw, sqr, m * 0.75f) + 0.85f * m * res) * (1.2f + 1.8f * m));
                }
            });
        case 7: // Metallic Ring (32 frames: dense FM + harmonic ring modulation)
            return synthFrames(32, [](int, float m, float* dst) {
                const float k1 = 2.f + std::floor(m * 6.f);
                const float frac = m * 6.f - std::floor(m * 6.f);
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    const float a = std::sin(ph + (1.f + 5.f * m) * std::sin(k1 * ph));
                    const float b = std::sin(ph + (1.f + 5.f * m) * std::sin((k1 + 1.f) * ph));
                    const float carrier = mix(a, b, frac);
                    const float ring = std::cos((3.f + 8.f * m) * ph);
                    dst[i] = mix(carrier, carrier * ring, 0.55f * m);
                }
            });
        case 8: // Organ Drawbars (16 frames: classic additive drawbar registrations)
            return synthFrames(16, [](int, float m, float* dst) {
                constexpr int bars[8]{1, 2, 3, 4, 6, 8, 10, 12};
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = 0.f;
                    for (int b = 0; b < 8; ++b) {
                        const float gate = unit(m * 8.f - static_cast<float>(b) + 1.5f);
                        y += (gate / std::sqrt(static_cast<float>(bars[b]))) * std::sin(ph * bars[b]);
                    }
                    dst[i] = y;
                }
            });
        case 9: // Reese Stack (16 frames: sub + saw + octave + fifth dense bass wave)
            return synthFrames(16, [](int, float m, float* dst) {
                for (int i = 0; i < cycleSize; ++i) {
                    const float p = static_cast<float>(i) / cycleSize;
                    const float ph = 2.f * pi * p;
                    const float saw1 = 2.f * wrap(p + 0.5f) - 1.f;
                    const float saw2 = 2.f * wrap(2.f * p + 0.25f * m) - 1.f;
                    const float fifth = 2.f * wrap(3.f * p + 0.5f * m) - 1.f;
                    const float sub = std::sin(ph);
                    dst[i] = std::tanh(0.8f * sub + 0.7f * saw1 + m * (0.55f * saw2 + 0.35f * fifth));
                }
            });
        case 10: // Glass Harmonics (32 frames: crystalline high partials + pure fundamental)
            return synthFrames(32, [](int, float m, float* dst) {
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = std::sin(ph);
                    constexpr int partials[9]{2, 3, 5, 7, 9, 11, 13, 17, 19};
                    for (int k = 0; k < 9; ++k) {
                        const float env = std::exp(-std::abs(m * 9.f - static_cast<float>(k)) * 0.75f);
                        y += (0.55f * env / std::sqrt(static_cast<float>(partials[k]))) *
                             std::sin(ph * partials[k] + m * pi * 0.5f * k);
                    }
                    dst[i] = y;
                }
            });
        case 11: // Digital Grit (32 frames: progressive wavefolding + quantization)
            return synthFrames(32, [](int, float m, float* dst) {
                const float steps = mix(64.f, 5.f, m);
                const float fold = 1.f + 5.5f * m;
                for (int i = 0; i < cycleSize; ++i) {
                    const float p = static_cast<float>(i) / cycleSize;
                    const float raw = std::sin(2.f * pi * p) + 0.45f * (2.f * wrap(p + 0.5f) - 1.f);
                    const float folded = std::sin(raw * fold);
                    dst[i] = std::round(folded * steps) / steps;
                }
            });
        case 12: // Supersaw Cluster (32 frames: phase-shifted JP-8000 saw swarm -> hyper bright stack)
            return synthFrames(32, [](int, float m, float* dst) {
                constexpr float offsets[7]{0.f, 0.13f, -0.17f, 0.31f, -0.37f, 0.53f, -0.61f};
                constexpr float amps[7]{1.0f, 0.72f, 0.72f, 0.55f, 0.55f, 0.42f, 0.42f};
                for (int i = 0; i < cycleSize; ++i) {
                    const float p = static_cast<float>(i) / cycleSize;
                    float y = 0.f;
                    for (int k = 0; k < 7; ++k) {
                        const float mult = (k >= 5 && m > 0.5f) ? 2.f : 1.f;
                        const float ph = wrap(p * mult + offsets[k] * (0.15f + 1.8f * m));
                        y += amps[k] * (2.f * wrap(ph + 0.5f) - 1.f);
                    }
                    dst[i] = std::tanh(y * (0.55f + 0.45f * m));
                }
            });
        case 13: // Vocal Monster (32 frames: aggressive dubstep/riddim talking formant + sub fundamental)
            return synthFrames(32, [](int, float m, float* dst) {
                const float f1 = 2.5f + 8.5f * std::sin(pi * m);
                const float f2 = 7.f + 22.f * m;
                const float f3 = 18.f + 16.f * (1.f - m);
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = 0.75f * std::sin(ph) + 0.25f * std::sin(2.f * ph);
                    for (int h = 3; h <= 42; ++h) {
                        const float g1 = std::exp(-0.30f * (h - f1) * (h - f1));
                        const float g2 = std::exp(-0.18f * (h - f2) * (h - f2));
                        const float g3 = std::exp(-0.14f * (h - f3) * (h - f3));
                        const float env = 0.9f * g1 + 0.85f * g2 + 0.45f * g3;
                        y += env * std::sin(ph * h + 1.4f * m * std::sin(2.f * ph));
                    }
                    dst[i] = std::tanh(y * (1.3f + 1.8f * m));
                }
            });
        case 14: // Spectral Chords (32 frames: morphing minor 7 -> sus4 -> major 9 harmonic partials)
            return synthFrames(32, [](int, float m, float* dst) {
                // Integer harmonic ratios approximating lush voicings (root, oct, 5th, min3/maj3, 7th, 9th)
                constexpr int partials[10]{1, 2, 3, 4, 5, 6, 7, 9, 10, 12};
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = 0.9f * std::sin(ph);
                    for (int k = 1; k < 10; ++k) {
                        const float center = static_cast<float>(k) / 9.f;
                        const float bell = std::exp(-5.5f * (m - center) * (m - center));
                        const float base = k <= 3 ? 0.35f : 0.12f * m;
                        y += (base + 0.65f * bell) / std::sqrt(static_cast<float>(partials[k])) *
                             std::sin(ph * partials[k] + m * pi * 0.35f * k);
                    }
                    dst[i] = y;
                }
            });
        case 15: // Brass Ensemble (16 frames: mellow horn -> bright triumphant brass blare)
            return synthFrames(16, [](int, float m, float* dst) {
                const int maxH = 5 + static_cast<int>(m * 35.f);
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    float y = 0.f;
                    for (int h = 1; h <= maxH; ++h) {
                        const float slope = std::pow(static_cast<float>(h), -(1.45f - 0.65f * m));
                        const float oddBoost = (h % 2 == 1) ? 1.15f : 0.85f;
                        const float bell = 1.f + 0.8f * m * std::exp(-0.08f * (h - 7.f) * (h - 7.f));
                        y += slope * oddBoost * bell * std::sin(ph * h + 0.12f * h);
                    }
                    dst[i] = std::tanh(y * (1.1f + 0.9f * m));
                }
            });
        case 16: // Sync Lead (32 frames: classic swept hard-sync oscillator baked band-limited)
            return synthFrames(32, [](int, float m, float* dst) {
                const float ratio = 1.f + 7.f * m;
                for (int i = 0; i < cycleSize; ++i) {
                    const float p = static_cast<float>(i) / cycleSize;
                    const float win = std::sin(pi * p);
                    const float sp = wrap(p * ratio);
                    const float saw = 2.f * sp - 1.f;
                    dst[i] = mix(saw, saw * (0.35f + 0.65f * win), 0.45f);
                }
            });
        case 17: // Sub Harmonics (16 frames: pure sub -> warm tape 2nd/3rd harmonics -> gritty neuro sub)
        default:
            return synthFrames(16, [](int, float m, float* dst) {
                for (int i = 0; i < cycleSize; ++i) {
                    const float ph = 2.f * pi * static_cast<float>(i) / cycleSize;
                    const float y = std::sin(ph)
                                  + 0.42f * m * std::sin(2.f * ph + 0.3f)
                                  + 0.35f * m * m * std::sin(3.f * ph)
                                  + 0.18f * m * m * std::sin(5.f * ph);
                    dst[i] = std::tanh(y * (1.f + 1.6f * m));
                }
            });
    }
}
} // namespace

const BuiltinTableInfo& builtinTableInfo(int index)
{
    return kBuiltinTables[std::clamp(index, 0, builtinTableCount - 1)];
}

int findBuiltinTable(std::string_view idOrName)
{
    auto lower = [](std::string_view s) {
        std::string r(s);
        std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return std::tolower(c); });
        return r;
    };
    const auto q = lower(idOrName);
    for (int i = 0; i < builtinTableCount; ++i) {
        if (q == lower(kBuiltinTables[i].id) || q == lower(kBuiltinTables[i].name))
            return i;
    }
    return -1;
}

std::shared_ptr<const Table> builtinTable(int index)
{
    static const auto cache = [] {
        std::array<std::shared_ptr<const Table>, builtinTableCount> arr;
        for (int i = 0; i < builtinTableCount; ++i) arr[i] = buildBuiltinTable(i);
        return arr;
    }();
    return cache[std::clamp(index, 0, builtinTableCount - 1)];
}

std::shared_ptr<Patch> initPatch()
{
    auto p = std::make_shared<Patch>();
    p->osc[0].enabled = true;
    p->osc[0].table = builtinTable(1); // Analog Saw
    p->osc[0].builtinTableIndex = 1;
    p->osc[0].label = builtinTableInfo(1).name;
    p->osc[0].filter1 = 1.f;
    p->osc[1].table = builtinTable(0);
    p->osc[1].builtinTableIndex = 0;
    p->osc[1].label = builtinTableInfo(0).name;
    p->osc[1].filter1 = 1.f;
    p->osc[2].table = builtinTable(3);
    p->osc[2].builtinTableIndex = 3;
    p->osc[2].label = builtinTableInfo(3).name;
    p->osc[2].filter1 = 1.f;
    p->osc[3].kind = OscKind::Noise;
    p->osc[3].label = "White";
    p->osc[3].level = 0.25f;
    p->osc[3].filter1 = 1.f;
    p->osc[4].table = basicTable(0);
    p->osc[4].label = "Sine";
    p->osc[4].pitch = -12.f;
    p->osc[4].filter1 = 1.f;
    p->filters[0].cut = 0.85f;
    p->filters[0].resonance = 0.1f;
    for (int i = 0; i < 8; ++i) p->macroNames[i] = "Macro " + std::to_string(i + 1);
    for (auto& lfo : p->lfos)
        for (size_t i = 0; i < lfo.curve.size(); ++i)
            lfo.curve[i] = 1.f - std::abs(2.f * static_cast<float>(i) / lfo.curve.size() - 1.f);
    return p;
}

} // namespace elexerum
