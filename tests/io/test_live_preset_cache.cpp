// Converting each preset once for the live web preview (io/LivePresetCache.hpp).

#include "io/LivePresetCache.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <fstream>

TEST_CASE("A preset is converted again only after its file changes")
{
    const auto file = std::filesystem::temp_directory_path() / "gv-live-preset-cache.milk";
    std::ofstream(file) << "first";

    int conversions = 0;
    gv::io::LivePresetCache cache([&](const std::string& milkText) {
        ++conversions;
        return gv::model::PresetConversion{milkText, ""};
    });

    CHECK(cache.Convert(file).json == "first");
    CHECK(cache.Convert(file).json == "first");
    CHECK(conversions == 1);

    const auto savedAt = std::filesystem::last_write_time(file);
    std::ofstream(file) << "second";
    std::filesystem::last_write_time(file, savedAt + std::chrono::seconds(2));
    CHECK(cache.Convert(file).json == "second");
    CHECK(conversions == 2);

    std::filesystem::remove(file);
    CHECK_FALSE(cache.Convert(file).failure.empty());
}

TEST_CASE("Presets waiting to be converted are given up when the preview stops")
{
    const auto file = std::filesystem::temp_directory_path() / "gv-live-preset-cache-stop.milk";
    std::ofstream(file) << "waiting";

    int conversions = 0;
    gv::io::LivePresetCache cache([&](const std::string& milkText) {
        ++conversions;
        return gv::model::PresetConversion{milkText, ""};
    });
    cache.Stop();
    CHECK_FALSE(cache.Convert(file).failure.empty());
    CHECK(conversions == 0);
    std::filesystem::remove(file);
}
