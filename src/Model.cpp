#include "Model.hpp"
#include <Accelerate/Accelerate.h>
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

std::shared_ptr<Patch> initPatch()
{
    auto p = std::make_shared<Patch>();
    p->osc[0].enabled = true;
    p->osc[0].table = basicTable(4);
    p->osc[0].label = "Saw";
    p->osc[0].filter1 = 1.f;
    p->osc[3].kind = OscKind::Noise;
    p->osc[4].table = basicTable();
    for (int i = 0; i < 8; ++i) p->macroNames[i] = "Macro " + std::to_string(i + 1);
    for (auto& lfo : p->lfos)
        for (size_t i = 0; i < lfo.curve.size(); ++i)
            lfo.curve[i] = 1.f - std::abs(2.f * static_cast<float>(i) / lfo.curve.size() - 1.f);
    return p;
}

} // namespace elexerum
