// The help box (app/Help.hpp): when Option and ? show it (HelpKey.hpp), where it goes
// (HelpPlacement.hpp), that what's under the pointer explains itself, and that every tooltip in src/app
// goes through it.

#include "app/Help.hpp"
#include "app/HelpKey.hpp"
#include "app/HelpPlacement.hpp"
#include "app/Settings.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>
#include <imgui_internal.h>

#include <filesystem>
#include <fstream>

using namespace gv;
using namespace gv::app;

namespace {

constexpr double kFrame = 1.0 / 60.0;

/// Holds Option from `from` to `to` seconds, with `more` pressed too.
void HoldOption(HelpKey& key, double from, double to, HelpInput more = {})
{
    for (double now = from; now < to; now += kFrame)
    {
        more.seconds = now;
        more.optionHeld = true;
        key.Step(more);
    }
}

auto Overlap(const HelpRect& a, const HelpRect& b) -> bool
{
    return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
}

const HelpRect kWindow{{0.f, 0.f}, {1600.f, 1000.f}};
const ImVec2 kBox(400.f, 120.f);

/// The box's place for `thing`, pointed at in its middle.
auto PlaceFor(const HelpRect& thing) -> HelpRect
{
    const ImVec2 pointer((thing.min.x + thing.max.x) * 0.5f, (thing.min.y + thing.max.y) * 0.5f);
    const ImVec2 at = PlaceHelpBox(thing, pointer, kBox, kWindow);
    return {at, ImVec2(at.x + kBox.x, at.y + kBox.y)};
}

auto InsideWindow(const HelpRect& box) -> bool
{
    return box.min.x >= 0.f && box.min.y >= 0.f && box.max.x <= kWindow.max.x &&
           box.max.y <= kWindow.max.y;
}

bool explainOnHover = true; //!< The button has a tooltip on a plain hover too.

/// A frame with one button, "Go", which explains itself; `disabled` greys it, and `why` says why.
void DrawExplainedButton(bool disabled = false, const char* why = "")
{
    ImGui::GetIO().DeltaTime = 0.2f; // longer than the wait for Option
    ImGui::NewFrame();
    StartHelp();
    ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
    ImGui::SetNextWindowSize(ImVec2(400.f, 300.f));
    ImGui::Begin("window", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::BeginDisabled(disabled);
    ImGui::Button("Go", ImVec2(100.f, 40.f));
    const HelpText help{.name = "Go", .what = "Starts the show.", .shortcut = "Return", .now = why};
    if (explainOnHover)
        ExplainItem(help);
    else
        ExplainItemWithOption(help);
    ImGui::EndDisabled();
    ImGui::End();
    DrawHelp();
    ImGui::Render();
}

/// The pointer over the button, with nothing held.
void PointAtButton()
{
    ImGui::GetIO().AddMousePosEvent(40.f, 25.f);
    DrawExplainedButton();
    DrawExplainedButton();
}

void PressOption(bool down)
{
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Alt, down);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_LeftAlt, down);
}

auto TooltipIsOpen() -> bool
{
    for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    {
        if ((window->Flags & ImGuiWindowFlags_Tooltip) != 0 && window->Active)
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("help: Option held on its own shows it, and letting go hides it")
{
    HelpKey key;
    HoldOption(key, 1.0, 1.05);
    CHECK_FALSE(key.IsShowing()); // on its way to a shortcut, perhaps

    HoldOption(key, 1.05, 1.3);
    CHECK(key.IsShowing());

    key.Step({.seconds = 1.31});
    CHECK_FALSE(key.IsShowing());
}

TEST_CASE("help: Option in a shortcut, a click or a drag never shows it until Option is let go")
{
    for (const HelpInput& more : {HelpInput{.otherKeyPressed = true}, HelpInput{.mouseHeld = true}})
    {
        HelpKey key;
        HoldOption(key, 0.0, 0.05, more);
        HoldOption(key, 0.05, 2.0);
        CHECK_FALSE(key.IsShowing());

        key.Step({.seconds = 2.0});
        HoldOption(key, 2.1, 2.5);
        CHECK(key.IsShowing());
    }
}

TEST_CASE("help: in a text field Option waits longer")
{
    HelpKey key;
    HoldOption(key, 0.0, 0.4, {.typing = true});
    CHECK_FALSE(key.IsShowing());

    HoldOption(key, 0.4, 0.7, {.typing = true});
    CHECK(key.IsShowing());
}

TEST_CASE("help: ? keeps it on until ? again, but not while typing, and it hides during a click")
{
    HelpKey key;
    key.Step({.questionPressed = true, .typing = true});
    CHECK_FALSE(key.IsShowing());

    key.Step({.questionPressed = true});
    CHECK(key.StaysOn());
    key.Step({});
    CHECK(key.IsShowing());

    key.Step({.mouseHeld = true});
    CHECK_FALSE(key.IsShowing());
    key.Step({});
    CHECK(key.IsShowing());

    key.Step({.questionPressed = true});
    CHECK_FALSE(key.IsShowing());
}

TEST_CASE("help: the box never covers what it explains, nor leaves the window")
{
    const HelpRect button{{700.f, 400.f}, {780.f, 428.f}};
    const HelpRect cornerButton{{1540.f, 970.f}, {1598.f, 998.f}};
    const HelpRect leftPane{{0.f, 0.f}, {280.f, 700.f}};
    const HelpRect rightPane{{1300.f, 0.f}, {1600.f, 700.f}};
    const HelpRect bottomPane{{0.f, 720.f}, {1600.f, 970.f}};

    for (const HelpRect& thing : {button, cornerButton, leftPane, rightPane, bottomPane})
    {
        const HelpRect box = PlaceFor(thing);
        CAPTURE(thing.min.x, thing.min.y, box.min.x, box.min.y);
        CHECK(InsideWindow(box));
        CHECK_FALSE(Overlap(box, thing));
    }

    CHECK(PlaceFor(button).min.y > button.max.y); // under a button, as a tooltip would be
    CHECK(PlaceFor(leftPane).min.x > leftPane.max.x);
}

TEST_CASE("help: something as big as the window gets the box beside the pointer")
{
    const ImVec2 corner(1580.f, 980.f);
    const ImVec2 at = PlaceHelpBox(kWindow, corner, kBox, kWindow);
    const HelpRect box{at, ImVec2(at.x + kBox.x, at.y + kBox.y)};

    CHECK(InsideWindow(box));
    CHECK_FALSE(Overlap(box, {corner, ImVec2(corner.x + 1.f, corner.y + 1.f)}));
}

TEST_CASE("help: Option explains the item under the pointer in place of its tooltip")
{
    test::HeadlessUi ui;
    PointAtButton();
    CHECK(TooltipIsOpen());
    CHECK(ExplainedNow().empty());

    PressOption(true);
    DrawExplainedButton();
    DrawExplainedButton();
    DrawExplainedButton();
    CHECK(ExplainedNow() == "Go\nStarts the show.\nReturn");
    CHECK_FALSE(TooltipIsOpen());

    PressOption(false);
    DrawExplainedButton();
    DrawExplainedButton();
    CHECK(ExplainedNow().empty());
}

TEST_CASE("help: something explained with Option only has no tooltip")
{
    test::HeadlessUi ui;
    explainOnHover = false;
    PointAtButton();
    CHECK_FALSE(TooltipIsOpen());

    PressOption(true);
    for (int frame = 0; frame < 3; ++frame)
        DrawExplainedButton();
    CHECK(ExplainedNow().starts_with("Go"));

    PressOption(false);
    DrawExplainedButton();
    DrawExplainedButton();
    explainOnHover = true;
}

TEST_CASE("help: something that can't be used is still explained")
{
    test::HeadlessUi ui;
    PointAtButton();
    PressOption(true);

    for (int frame = 0; frame < 4; ++frame)
        DrawExplainedButton(true);

    CHECK(ExplainedNow().starts_with("Go"));
    PressOption(false);
    DrawExplainedButton();
    DrawExplainedButton();
}

TEST_CASE("help: a greyed-out thing has a tooltip only when it says why")
{
    test::HeadlessUi ui;
    PointAtButton();

    for (int frame = 0; frame < 3; ++frame)
        DrawExplainedButton(true);
    CHECK_FALSE(TooltipIsOpen());

    for (int frame = 0; frame < 3; ++frame)
        DrawExplainedButton(true, "There are no scenes yet.");
    CHECK(TooltipIsOpen());
}

TEST_CASE("help: tapping Option doesn't move the keyboard's focus")
{
    test::HeadlessUi ui;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    PointAtButton();
    PressOption(true);
    DrawExplainedButton();
    CHECK_FALSE(ImGui::GetCurrentContext()->NavWindowingToggleLayer);

    PressOption(false);
    DrawExplainedButton();
    CHECK(ImGui::GetCurrentContext()->NavLayer == ImGuiNavLayer_Main);
}

TEST_CASE("help: that help was opened once is remembered")
{
    const auto file = std::filesystem::temp_directory_path() / "zebra-test-knows-help.json";
    std::ofstream(file) << "{}";
    CHECK_FALSE(Settings::Load(file).knowsHelp); // older settings files

    Settings settings;
    settings.knowsHelp = true;
    CHECK(settings.Save(file).empty());
    CHECK(Settings::Load(file).knowsHelp);
    std::filesystem::remove(file);
}

TEST_CASE("help guard: every tooltip in src/app goes through Help.hpp")
{
    std::vector<std::string> found;

    for (const auto& entry : std::filesystem::recursive_directory_iterator(GV_APP_SOURCE_DIR))
    {
        const auto& path = entry.path();
        const bool source = path.extension() == ".cpp" || path.extension() == ".hpp";
        if (!source || path.filename().string().starts_with("Help."))
            continue;

        std::ifstream in(path);
        std::string line;
        for (int number = 1; std::getline(in, line); ++number)
        {
            for (const char* call :
                 {"ImGui::SetTooltip", "ImGui::SetItemTooltip", "ImGui::BeginTooltip"})
            {
                if (line.find(call) != std::string::npos)
                    found.push_back(path.filename().string() + ":" + std::to_string(number));
            }
        }
    }

    INFO("Use ExplainItem or ShowTip (app/Help.hpp), so holding Option shows it too");
    for (const std::string& line : found)
        UNSCOPED_INFO(line);
    CHECK(found.empty());
}
