#include "Engine.hpp"
#include <filesystem>
#include <iostream>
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
    for (int f = 0; f < factoryPresetCount(); ++f) {
        auto patch = loadFactoryPreset(f);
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
    std::cout << "Factory bank (.elxp roundtrip + audio): " << factoryPassed << "/" << factoryPresetCount() << " passed.\n";
    std::cout << passed << " external presets passed, " << failed << " failed.\n";
    return failed ? 1 : 0;
}
