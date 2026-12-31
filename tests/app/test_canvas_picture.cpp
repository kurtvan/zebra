// The picture behind the node graph: the clean-view key's hold and tap (CleanViewKey.hpp), and how
// dark the picture is, as remembered in settings.json (Settings::pictureDim).

#include "app/CleanViewKey.hpp"
#include "app/Graph3DBackdrop.hpp"
#include "app/Settings.hpp"
#include "app/Theme.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>

using gv::app::CleanViewKey;

namespace {

/// A settings.json in the temp folder, one per test run.
auto SettingsPath() -> std::filesystem::path
{
    const auto name = "gv-picture-settings-" + std::to_string(getpid()) + ".json";
    return std::filesystem::temp_directory_path() / name;
}

/// Writes `json` as the settings file, and loads it.
auto LoadSettings(const std::string& json) -> gv::app::Settings
{
    std::ofstream(SettingsPath()) << json;
    return gv::app::Settings::Load(SettingsPath());
}

} // namespace

TEST_CASE("The clean-view key starts with the graph showing")
{
    const CleanViewKey key;

    CHECK_FALSE(key.IsClean());
    CHECK_FALSE(key.IsHeld());
}

TEST_CASE("Holding the clean-view key peeks: the graph comes back on release")
{
    CleanViewKey key;

    key.Press(10.0);
    CHECK(key.IsClean());

    key.Press(10.5); // the key's repeat changes nothing
    CHECK(key.IsClean());

    key.Release(11.0);
    CHECK_FALSE(key.IsClean());
}

TEST_CASE(
    "Tapping the clean-view key keeps the clean view, and tapping again brings the graph back")
{
    CleanViewKey key;

    key.Press(10.0);
    key.Release(10.1);
    CHECK(key.IsClean());
    CHECK_FALSE(key.IsHeld());

    key.Press(12.0);
    CHECK(key.IsClean());

    key.Release(12.1);
    CHECK_FALSE(key.IsClean());
}

TEST_CASE("A peek while the clean view is kept leaves it kept")
{
    CleanViewKey key;
    key.Press(1.0);
    key.Release(1.1);

    key.Press(5.0);
    key.Release(6.0);

    CHECK(key.IsClean());
}

TEST_CASE("A release without a press, and the toolbar's toggle")
{
    CleanViewKey key;

    key.Release(3.0);
    CHECK_FALSE(key.IsClean());

    key.Toggle();
    CHECK(key.IsClean());

    key.Toggle();
    CHECK_FALSE(key.IsClean());
}

TEST_CASE("The tap's length is the boundary between a tap and a peek")
{
    CleanViewKey key;

    key.Press(0.0);
    key.Release(CleanViewKey::kTapSeconds);

    CHECK_FALSE(key.IsClean()); // held exactly that long: a peek
}

TEST_CASE("The picture behind the graph is dimmed 40% unless the settings say otherwise")
{
    CHECK(gv::app::Settings{}.pictureDim == Catch::Approx(0.4f));

    CHECK(LoadSettings("{}").pictureDim == Catch::Approx(0.4f));
    CHECK(LoadSettings(R"({"pictureDim": "dark"})").pictureDim == Catch::Approx(0.4f));

    // The old opt-in preview's setting isn't carried over: the new default applies.
    CHECK(LoadSettings(R"({"graphPreview": true, "graphPreviewDim": 0.7})").pictureDim ==
          Catch::Approx(0.4f));

    std::filesystem::remove(SettingsPath());
}

TEST_CASE("Behind the 3D graph the picture fits in the pane, and the Dim slider darkens it")
{
    const gv::app::Theme& theme = gv::app::CurrentTheme();
    const auto wide = gv::app::MakeBackdrop({7, 1600, 800}, {800.f, 600.f}, 0.4f);
    CHECK(wide.picture == 7);
    CHECK((wide.place.left == 0.f && wide.place.right == 1.f));
    CHECK(wide.place.bottom == Catch::Approx(100.f / 600.f)); // bars above and below
    CHECK(wide.place.top == Catch::Approx(500.f / 600.f));
    CHECK(wide.ground[0] == theme.letterbox.x);
    CHECK((wide.over[0] == theme.pictureDim.x && wide.over[3] == 0.4f));
    CHECK(gv::app::MakeBackdrop({7, 1600, 800}, {800.f, 600.f}, 0.f).over[3] == 0.f);

    const auto nothingLive = gv::app::MakeBackdrop({}, {800.f, 600.f}, 0.4f);
    CHECK(nothingLive.picture == 0);
    CHECK(nothingLive.ground[0] == theme.canvasBackground.x);
    CHECK(nothingLive.over[3] == 0.f);
}

TEST_CASE("The picture's dim is remembered, and out-of-range values are brought into range")
{
    gv::app::Settings settings;
    settings.pictureDim = 0.65f;
    REQUIRE(settings.Save(SettingsPath()).empty());
    CHECK(gv::app::Settings::Load(SettingsPath()).pictureDim == Catch::Approx(0.65f));

    CHECK(LoadSettings(R"({"pictureDim": -0.5})").pictureDim == Catch::Approx(0.f));
    CHECK(LoadSettings(R"({"pictureDim": 3})").pictureDim ==
          Catch::Approx(gv::app::kMaxPictureDim));

    std::filesystem::remove(SettingsPath());
}
