// The preset converter Export Scene for Web runs in JavaScriptCore (io/WebPresetConverter.hpp):
// it applies the web player's own fixes, and fails in words when its bundle is missing or a
// preset can't be read. Skips if the build had no Node.js to make the bundle.

#include "io/WebPresetConverter.hpp"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <future>
#include <sstream>

namespace {

const std::filesystem::path kBundle =
    std::filesystem::path(GV_WEB_BUNDLE_DIR) / gv::io::kWebPresetConverterName;

const std::filesystem::path kChainsPreset =
    std::filesystem::path(GV_TEST_FIXTURES_DIR) /
    "../../web/test/fixtures/shader-preset-scene/media/presets/chains.milk";

auto ReadText(const std::filesystem::path& file) -> std::string
{
    std::ifstream stream(file);
    std::ostringstream text;
    text << stream.rdbuf();
    return text.str();
}

} // namespace

TEST_CASE("The preset converter brackets operator chains and declares textures uniform")
{
    if (!std::filesystem::exists(kBundle))
        SKIP("No converter bundle: this build had no Node.js.");

    const auto convert = gv::io::MakeWebPresetConverter(kBundle);
    const auto conversion = convert(ReadText(kChainsPreset));
    INFO(conversion.failure);
    REQUIRE(conversion.failure.empty());

    const auto preset = nlohmann::json::parse(conversion.json);
    const std::string warp = preset["warp"];
    CHECK(warp.find("&&") == std::string::npos);
    CHECK(warp.find("uniform sampler2D sampler_clouds2;") != std::string::npos);
    CHECK(preset["baseVals"]["mv_a"] == 0);

    // The second preset reuses the loaded bundle.
    const auto again = convert(ReadText(kChainsPreset));
    CHECK(again.json == conversion.json);
}

TEST_CASE("Presets convert for any thread that asks")
{
    if (!std::filesystem::exists(kBundle))
        SKIP("No converter bundle: this build had no Node.js.");

    const auto convert = gv::io::MakePresetConverterForAnyThread(kBundle);
    for (int i = 0; i < 3; ++i)
    {
        const auto conversion =
            std::async(std::launch::async, convert, ReadText(kChainsPreset)).get();
        INFO(conversion.failure);
        CHECK_FALSE(conversion.json.empty());
    }
}

TEST_CASE("The preset converter says why when its bundle is missing")
{
    const auto convert = gv::io::MakeWebPresetConverter("/nowhere/zebra-converter.js");
    const auto conversion = convert("[preset00]\n");

    CHECK(conversion.json.empty());
    CHECK(conversion.failure.find("/nowhere/zebra-converter.js") != std::string::npos);
}
