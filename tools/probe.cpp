#include "Engine.hpp"
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>
#include <iomanip>

int main(int argc, char** argv)
{
    using namespace elexerum;
    namespace fs = std::filesystem;
    std::vector<fs::path> files;
    for (int i=1;i<argc;++i) {
        fs::path path(argv[i]);
        if (!fs::is_directory(path)) { files.push_back(path); continue; }
        for (const auto& entry : fs::directory_iterator(path)) {
            auto ext = entry.path().extension().string();
            if (ext == ".fxp" || ext == ".SerumPreset" || ext == ".elxp") files.push_back(entry.path());
        }
    }
    std::sort(files.begin(),files.end());
    auto engine = std::make_unique<Engine>();
    engine->prepare(48000);
    int passed=0, failed=0;
    for (const auto& file : files) {
        try {
            auto patch=importFile(file);
            engine->reset(patch.get());
            Parameters values;
            int tables{}, samples{}, regions{}, missing{};
            for (const auto& o : patch->osc) {
                if (!o.enabled) continue;
                tables += o.table != nullptr;
                samples += o.sample != nullptr;
                regions += static_cast<int>(o.regions.size());
            }
            for (const auto& x : patch->issues)
                missing += x.starts_with("Missing") || x.starts_with("SFZ sample regions");
            for (unsigned i=0;i<ParamCount;++i)
                values[i]=i>=Macro1 && i<=Macro8 ? patch->macros[i-Macro1] : paramSpec[i].initial;
            engine->noteOn(43,1,0,.9f);
            engine->noteOn(55,2,0,.7f);
            engine->noteOn(63,3,0,.65f);
            double sum=0;
            float peak=0;
            for (int i=0;i<48000;++i) {
                if (i==30000) {
                    engine->noteOff(43,1,0,0);
                    engine->noteOff(55,2,0,0);
                    engine->noteOff(63,3,0,0);
                }
                const auto frame=engine->tick(values,120);
                if (!std::isfinite(frame.l) || !std::isfinite(frame.r))
                    throw std::runtime_error("non-finite render");
                peak=std::max({peak,std::abs(frame.l),std::abs(frame.r)});
                sum+=static_cast<double>(frame.l)*frame.l + static_cast<double>(frame.r)*frame.r;
            }
            if (peak<.0001f) throw std::runtime_error("render is silent");
            ++passed;
            std::cout << file.filename().string() << "\tS" << patch->format << "\t" << tables << "\t"
                      << samples << "\t" << regions << "\t" << patch->mods.size() << "\t" << patch->effects.size()
                      << "\t" << missing << "\t" << patch->issues.size() << "\t"
                      << std::fixed << std::setprecision(5) << peak << "\t" << std::sqrt(sum / 96000) << "\n";
            for (const auto& x : patch->issues) std::cout << "\t" << x << "\n";
        } catch (const std::exception& e) {
            std::cerr << file.filename().string() << ": " << e.what() << "\n";
            ++failed;
        }
    }
    int factoryPassed = 0;
    std::set<std::string> seenNames;
    const std::set<std::string> validCats{"Bass", "Lead", "Pad", "Pluck", "Keys", "Brass", "Strings", "FX"};
    for (int f = 0; f < factoryPresetCount(); ++f) {
        auto patch = loadFactoryPreset(f);
        if (!seenNames.insert(patch->name).second)
            throw std::runtime_error("duplicate factory preset name: " + patch->name);
        if (!validCats.count(patch->category))
            throw std::runtime_error("invalid factory preset category: " + patch->name + " (" + patch->category + ")");
        // Verify all 8 macros wired and all FX mod indices are valid
        std::array<bool, 8> macroWired{};
        for (const auto& m : patch->mods) {
            if (m.source < 1 || m.source >= 39 || m.aux < 0 || m.aux >= 39)
                throw std::runtime_error("out-of-range mod source/aux in " + patch->name);
            if (m.source >= 25 && m.source <= 32) macroWired[m.source - 25] = true;
            if (m.aux >= 25 && m.aux <= 32) macroWired[m.aux - 25] = true;
            if (m.target >= ModTarget::FxWet && (m.index < 0 || static_cast<size_t>(m.index) >= patch->effects.size()))
                throw std::runtime_error("invalid FX mod index in " + patch->name);
        }
        for (int m = 0; m < 8; ++m) {
            if (!macroWired[m])
                throw std::runtime_error("unwired Macro " + std::to_string(m + 1) + " in " + patch->name);
        }
        auto roundtrip = parseElxp(serializeElxp(*patch));
        engine->reset(roundtrip.get());
        Parameters values;
        for (unsigned i = 0; i < ParamCount; ++i)
            values[i] = i >= Macro1 && i <= Macro8 ? roundtrip->macros[i - Macro1] : paramSpec[i].initial;
        engine->noteOn(48, 1, 0, .85f);
        engine->noteOn(55, 2, 0, .75f);
        engine->noteOn(60, 3, 0, .70f);
        float peak = 0;
        for (int i = 0; i < 36000; ++i) {
            if (i == 22000) {
                engine->noteOff(48, 1, 0, 0);
                engine->noteOff(55, 2, 0, 0);
                engine->noteOff(60, 3, 0, 0);
            }
            const auto frame = engine->tick(values, 120);
            if (!std::isfinite(frame.l) || !std::isfinite(frame.r))
                throw std::runtime_error("non-finite factory render: " + roundtrip->name);
            peak = std::max({peak, std::abs(frame.l), std::abs(frame.r)});
        }
        if (peak < .001f) throw std::runtime_error("silent factory render: " + roundtrip->name);
        ++factoryPassed;
    }

    // 0.3.0 & 0.4.0 DSP & Serialization regression tests
    {
        auto check = [](bool ok, const char* msg) { if (!ok) throw std::runtime_error(msg); };
        // 0. Verify all 30 built-in multi-frame wavetables are finite & normalized
        check(builtinTableCount == 30, "expected 30 built-in wavetables");
        for (int t = 0; t < builtinTableCount; ++t) {
            auto tbl = builtinTable(t);
            check(tbl != nullptr && tbl->frames >= 6, "builtin table valid frame count");
            float tPeak = 0.f;
            for (float s : tbl->bands[0]) {
                check(std::isfinite(s), "builtin table finite samples");
                tPeak = std::max(tPeak, std::abs(s));
            }
            check(tPeak > 0.5f && tPeak <= 1.05f, "builtin table peak range");
        }
        // 1. Custom wavetable .elxp lossless roundtrip (compressed PCM16 + zlib + base64)
        std::vector<float> customWave(2 * cycleSize);
        for (int i = 0; i < 2 * cycleSize; ++i)
            customWave[i] = std::sin(2.f * pi * static_cast<float>(i % cycleSize) / cycleSize * (i < cycleSize ? 1.f : 3.f));
        auto customPatch = initPatch();
        customPatch->osc[0].builtinTableIndex = -1;
        customPatch->osc[0].table = makeTable(customWave);
        customPatch->osc[0].label = "CustomTest";
        customPatch->serialFilters = true;
        customPatch->glideAlways = true;
        auto rtCustom = parseElxp(serializeElxp(*customPatch, true));
        check(rtCustom->osc[0].table != nullptr && rtCustom->osc[0].table->frames == 2, "custom table roundtrip frames");
        check(rtCustom->serialFilters && rtCustom->glideAlways, "patch flags roundtrip");
        float maxErr = 0.f;
        for (int i = 0; i < 2 * cycleSize; ++i)
            maxErr = std::max(maxErr, std::abs(rtCustom->osc[0].table->bands[0][i] - customPatch->osc[0].table->bands[0][i]));
        check(maxErr < 0.002f, "custom table roundtrip precision");

        // 2. Polyphony reduction releases voices cleanly (no frozen ghost voices!)
        auto polyPatch = initPatch();
        polyPatch->polyphony = 4;
        polyPatch->env[0].release = 0.02f;
        engine->reset(polyPatch.get());
        Parameters vals;
        for (unsigned i = 0; i < ParamCount; ++i) vals[i] = paramSpec[i].initial;
        engine->noteOn(48, 1, 0, .8f);
        engine->noteOn(52, 2, 0, .8f);
        engine->noteOn(55, 3, 0, .8f);
        engine->noteOn(60, 4, 0, .8f);
        for (int i = 0; i < 256; ++i) engine->tick(vals, 120);
        check(engine->activeVoiceCount() == 4, "4 voices active");
        auto monoPatch = std::make_shared<Patch>(*polyPatch);
        monoPatch->polyphony = 1;
        engine->updatePatch(monoPatch.get());
        for (int i = 0; i < 4000; ++i) engine->tick(vals, 120);
        check(engine->activeVoiceCount() == 1, "shrunk polyphony released extra voices");

        // 3. Ladder 24 (high cutoff + high reso ZDF fix), Formant, Biquad EQ, Hadamard FDN Reverb stability
        auto fxPatch = initPatch();
        fxPatch->filters[0] = {true, FilterMode::Ladder, 2, 0.85f, 0.94f, 0.6f, 1.f, 0.3f};
        fxPatch->filters[1] = {true, FilterMode::Formant, 1, 0.5f, 0.8f, 0.2f, 1.f, 0.f};
        fxPatch->serialFilters = true;
        Effect eq; eq.kind = FxKind::EQ; eq.variant = 1 + 3 * 1; eq.frequency = 120.f; eq.gain = -24.f; eq.frequency2 = 6000.f; eq.gain2 = -24.f;
        Effect rev; rev.kind = FxKind::Reverb; rev.time = 6.f; rev.preDelay = 0.04f; rev.damp = 0.4f; rev.wet = 0.5f;
        fxPatch->effects = {eq, rev};
        engine->reset(fxPatch.get());
        engine->noteOn(48, 1, 0, .9f);
        float fxPeak = 0.f;
        for (int i = 0; i < 16000; ++i) {
            const auto fr = engine->tick(vals, 120);
            check(std::isfinite(fr.l) && std::isfinite(fr.r), "ladder/formant/biquad/fdn finite");
            fxPeak = std::max({fxPeak, std::abs(fr.l), std::abs(fr.r)});
        }
        check(fxPeak > 0.01f && fxPeak <= 1.05f, "ladder/formant/biquad/fdn signal range");

        // 4. Bipolar LFO delay neutrality: during delay, bipolar LFO -> Tuning must NOT detune pitch!
        auto vibRef = initPatch();
        vibRef->osc[0].table = basicTable(0); vibRef->osc[0].randomPhase = 0.f; vibRef->osc[0].phase = 0.f;
        auto vibTest = std::make_shared<Patch>(*vibRef);
        vibTest->lfos[0].synced = false; vibTest->lfos[0].rate = 5.f; vibTest->lfos[0].delay = 0.5f; vibTest->lfos[0].rise = 0.5f;
        vibTest->mods.push_back({6, 0, 0, ModTarget::Tuning, 12.f, true});
        engine->reset(vibRef.get()); engine->noteOn(60, 1, 0, 0.8f);
        std::vector<float> refOut(4000);
        for (int i = 0; i < 4000; ++i) refOut[i] = engine->tick(vals, 120).l;
        engine->reset(vibTest.get()); engine->noteOn(60, 1, 0, 0.8f);
        float vibDiff = 0.f;
        for (int i = 0; i < 4000; ++i) vibDiff = std::max(vibDiff, std::abs(engine->tick(vals, 120).l - refOut[i]));
        check(vibDiff < 1.e-5f, "bipolar LFO stays neutral during delay window");

        // 5. Downsample at drive=0 on 48kHz must be bit-transparent
        auto dsRef = initPatch();
        dsRef->osc[0].randomPhase = 0.f; dsRef->osc[0].phase = 0.f;
        auto dsTest = std::make_shared<Patch>(*dsRef);
        Effect ds; ds.kind = FxKind::Distortion; ds.variant = 1; ds.drive = 0.f; ds.wet = 1.f;
        dsTest->effects = {ds};
        engine->reset(dsRef.get()); engine->noteOn(60, 1, 0, 0.8f);
        std::vector<float> dsRefOut(2048);
        for (int i = 0; i < 2048; ++i) dsRefOut[i] = engine->tick(vals, 120).l;
        engine->reset(dsTest.get()); engine->noteOn(60, 1, 0, 0.8f);
        float dsDiff = 0.f;
        for (int i = 0; i < 2048; ++i) dsDiff = std::max(dsDiff, std::abs(engine->tick(vals, 120).l - dsRefOut[i]));
        check(dsDiff < 1.e-5f, "downsample drive=0 transparent at 48kHz");

        std::cout << "DSP & 0.4.0 regression suite: 6/6 passed (30 wavetables verified).\n";
    }
    std::cout << "Factory bank (.elxp roundtrip + audio): " << factoryPassed << "/" << factoryPresetCount() << " passed.\n";
    std::cout << passed << " external presets passed, " << failed << " failed.\n";
    return failed ? 1 : 0;
}
