// The nodes' own controls on their blocks in the 3D graph (app/Graph3DControls.hpp): each does what
// it does on the 2D graph, at any zoom, and none is there where it couldn't be used.

#include "app/BlockRows.hpp"
#include "app/PaperLook.hpp"
#include "app/graph3d_bench.hpp"
#include "app/nodes/ColourRow.hpp"
#include "graphview/Trail.hpp"
#include "library/Library.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_all.hpp>

#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

using namespace gv;
using graphview::NodeName;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

constexpr float kLine = 20.f; // a control one line tall, in the paper look

auto PopupIsOpen() -> bool
{
    return !ImGui::GetCurrentContext()->OpenPopupStack.empty();
}

/// For a field that a click put the keyboard in, if it did.
void TypeSeven(const std::function<void()>& frame)
{
    ImGuiIO& io = ImGui::GetIO();
    io.AddInputCharacter('7');
    frame();
    for (const bool isDown : {true, false})
    {
        io.AddKeyEvent(ImGuiKey_Enter, isDown);
        frame();
    }
    frame();
}

/// One that shows now, whose name has `part` in it. Null: there's none.
auto WindowCalled(const char* part) -> const ImGuiWindow*
{
    for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    {
        if (window->WasActive && std::strstr(window->Name, part) != nullptr)
            return window;
    }
    return nullptr;
}

/// A part of the screen that something was drawn in, and nothing outside it: left, top, right,
/// bottom.
using Cut = std::array<int, 4>;

/// The different ones in a window's last frame, in order.
auto CutsIn(const char* window) -> std::vector<Cut>
{
    std::vector<Cut> cuts;
    for (const ImDrawCmd& drawn : WindowCalled(window)->DrawList->CmdBuffer)
    {
        const ImVec4& in = drawn.ClipRect;
        const auto rounded = [](float at) { return static_cast<int>(std::lround(at)); };
        if (drawn.ElemCount > 0)
            cuts.push_back({rounded(in.x), rounded(in.y), rounded(in.z), rounded(in.w)});
    }
    std::ranges::sort(cuts);
    const auto same = std::ranges::unique(cuts);
    cuts.erase(same.begin(), same.end());
    return cuts;
}

/// What a click did, besides to the show.
struct Told {
    int popups{0};
    std::size_t dialogs{0}, revealed{0}, resets{0}, holds{0}, live{0}, favourites{0}, refused{0};

    auto operator==(const Told&) const -> bool = default;
};

auto ToldBy(const test::FakeNodeContext& context, bool hasPopup) -> Told
{
    return {hasPopup || !context.popups.empty(),
            context.fileDialogs.size(),
            context.revealed.size(),
            context.resets.size(),
            context.holds.size(),
            context.wentLive.size(),
            context.toggledFavourites.size(),
            context.refused.size()};
}

/// A row's control as the 2D graph's code draws it, alone in a window.
struct ControlAlone {
    OpenShow& show;
    std::string node;
    std::string row;
    float wide{0.f};
    test::HeadlessUi ui{};

    void Frame()
    {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0.f, 0.f});
        ImGui::SetNextWindowSize({600.f, 600.f});
        ImGui::Begin("alone", nullptr, ImGuiWindowFlags_NoDecoration);
        {
            const app::PaperLook look;
            show.context.width = wide;
            DrawIt(show.scene.Node(node)); // a copy: an edit replaces it
        }
        ImGui::End();
        ImGui::Render();
    }

    void DrawIt(const model::Node copy)
    {
        const std::vector<app::Control> controls = app::NodeControls(copy, show.context);
        for (std::size_t i = 0; i < controls.size(); ++i)
        {
            const app::Control& control = controls[i];
            const bool isShown = control.visible == nullptr || control.visible(copy);
            if (!isShown || app::RowIdOf(copy, control) != row)
                continue;

            constexpr float kPin = 16.f; // the 3D graph has it at the block's side
            ImGui::SetCursorScreenPos({control.param < 0 ? 20.f : 20.f - kPin, 20.f});
            if (control.kind == app::Control::Kind::Colour) // the 3D graph has its name
                return app::nodes::DrawColourSwatch(copy, *control.colour, wide, show.context);
            app::DrawNodeControl(copy, controls, static_cast<int>(i), show.context);
        }
    }

    void Click(float share)
    {
        test::PointAt({20.f + share * wide, 30.f});
        Frame();
        test::HoldButton(true);
        Frame();
        test::HoldButton(false);
        Frame();
    }
};

/// So there's something to zoom out to.
void AddFarNode(test::NodeScene& scene)
{
    model::Node& far = scene.Node(scene.Add(NodeType::Lfo));
    far.x = 1400.f;
    far.y = 1200.f;
}

/// A preset node, with a library. Its folder is this process's own, and gone once it's been read:
/// ctest runs these tests at the same time, and they'd delete each other's files.
struct PresetScene {
    std::filesystem::path folder{std::filesystem::temp_directory_path() /
                                 ("gv_test_3d_presets_" + std::to_string(getpid()))};
    library::Library library{};
    test::NodeScene scene{};
    std::string preset{};

    PresetScene()
    {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "A");
        for (const char* name : {"one", "two", "three", "four"})
            std::ofstream(folder / "A" / (std::string(name) + ".milk")) << "[preset00]\n";
        library = library::Library::Scan(folder, library::Library());
        std::filesystem::remove_all(folder);

        const auto path = library.PathForId(library.Items().front().id);
        preset = scene.Add(NodeType::MilkdropPreset, [&](model::Node& node) {
            model::ParamsOf<model::MilkdropPresetParams>(node).path = path;
        });
        AddFarNode(scene);
    }
};

auto PathOf(OpenShow& show, const std::string& node) -> std::string
{
    return model::ParamsOf<model::MilkdropPresetParams>(show.scene.Node(node)).path.string();
}

// Where they are on the preset's row of buttons, as shares of it.
constexpr const char* kStepping = "##stepping";
constexpr float kRandom = 75.f / 264.f;
constexpr float kBrowse = 145.f / 264.f;

} // namespace

TEST_CASE("controls on blocks: a click does what it does on the 2D graph", "[graph3d][controls]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    if (type == NodeType::Group)
        return;

    PresetScene presets;
    const std::string id =
        type == NodeType::MilkdropPreset ? presets.preset : presets.scene.Add(type);
    std::vector<std::string> rows;
    {
        OpenShow show(presets.scene);
        show.context.presetLibrary = &presets.library;
        show.context.everyFoldOpen = true; // the folded ones too
        PaneIn3D pane(show, false);
        for (const graphview::Row& row : pane.Find(id).rows)
        {
            if (row.controlHeight > 0.f && !row.id.starts_with("in:"))
                rows.push_back(row.id);
        }
    }

    for (const std::string& row : rows)
    {
        bool didAnything = row == "##strip"; // it only shows something
        for (const float share : {0.04f, 0.28f, 0.4f, 0.6f, 0.9f})
        {
            for (const float scale : {0.5f, 1.f, 2.f})
            {
                CAPTURE(model::Def(type).jsonName, row, share, scale);
                OpenShow in3D(presets.scene);
                in3D.context.presetLibrary = &presets.library;
                in3D.context.everyFoldOpen = true;
                PaneIn3D pane(in3D, false);
                const std::string before = in3D.File();
                pane.ZoomTo({.node = id}, row, scale);
                const graphview::Node& node = pane.Find(id);
                const graphview::Rect box = ControlBoxOf(node, pane.RowOf(node, row));
                pane.Click(pane.OnControl(id, row, share));
                TypeSeven([&] { pane.Frame(); });
                const Told told = ToldBy(in3D.context, PopupIsOpen());

                OpenShow in2D(presets.scene);
                in2D.context.presetLibrary = &presets.library;
                in2D.context.everyFoldOpen = true;
                ControlAlone alone{in2D, id, row, box.right - box.left};
                alone.Frame();
                alone.Click(share);
                TypeSeven([&] { alone.Frame(); });

                CHECK(in3D.File() == in2D.File());
                CHECK(in3D.Steps() == in2D.Steps());
                CHECK(told == ToldBy(in2D.context, false));
                const bool isBrowsing =
                    in3D.context.browsers[id].open || in2D.context.browsers[id].open;
                didAnything = didAnything || in3D.File() != before || told != Told{} || isBrowsing;
            }
        }
        CAPTURE(model::Def(type).jsonName, row);
        CHECK(didAnything);
    }
}

TEST_CASE("controls on blocks: every declared control of every type is on its block", "[graph3d]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    PresetScene presets;
    const std::string id = type == NodeType::Viewport         ? "viewport"
                           : type == NodeType::MilkdropPreset ? presets.preset
                                                              : presets.scene.Add(type);
    OpenShow show(presets.scene);
    show.context.presetLibrary = &presets.library;
    show.context.everyFoldOpen = true;
    PaneIn3D pane(show, false);
    const model::Node node = show.scene.Node(id);
    const graphview::Node& block = pane.Find(id);
    CAPTURE(model::Def(type).jsonName);

    for (const app::Control& control : app::NodeControls(node, show.context))
    {
        const bool isShown = control.visible == nullptr || control.visible(node);
        const bool saysNothing = control.kind == app::Control::Kind::Text && control.param < 0;
        const bool isOfItsOwn =
            control.kind == app::Control::Kind::Inputs || control.kind == app::Control::Kind::Fold;
        if (!isShown || saysNothing || isOfItsOwn)
            continue;

        // These have nothing to show until the browser is open, and until an input is held.
        const std::string row = app::RowIdOf(node, control);
        if (row == "##browser" || row == "##hold")
            continue;
        CAPTURE(row);
        const bool isRow = std::ranges::count(block.rows, row, &graphview::Row::id) == 1;
        const bool isPanel = block.panel == row;
        CHECK((isRow || isPanel));
    }
}

TEST_CASE("controls on blocks: a group's sliders are chosen on its block", "[graph3d][controls]")
{
    test::NodeScene scene;
    const std::string inside = scene.Add(NodeType::Opacity);
    const std::string group = model::GroupNodes(scene.Graph(), {inside});
    scene.Node(group).x = 420.f;
    OpenShow show(scene);
    PaneIn3D pane(show, false);
    pane.ZoomTo({.node = group}, "##sliders", 1.f);
    const int steps = show.Steps();

    pane.Click(pane.OnControl(group, "##sliders", 0.5f));
    pane.Frames(3);
    REQUIRE(PopupIsOpen());

    // The list's first box, under the name of the node inside.
    const ImGuiWindow* list = ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
    const ImGuiStyle& style = ImGui::GetStyle();
    pane.Click({list->Pos.x + style.WindowPadding.x + 6.f, list->Pos.y + style.WindowPadding.y +
                                                               ImGui::GetTextLineHeight() +
                                                               style.ItemSpacing.y + 8.f});

    OpenShow in2D(scene);
    in2D.Edit(
        [&](model::Graph& graph) { model::ShowSetting(*graph.Find(group), inside, "opacity"); });
    CHECK(show.File() == in2D.File());
    CHECK(show.Steps() == steps + 1);
    CHECK(show.document.UndoLabel() == "Show Slider on Group");
}

TEST_CASE("controls on blocks: an option from a list, deep in groups", "[graph3d][controls]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string group = model::GroupNodes(scene.Graph(), {lfo});
    AddFarNode(scene);
    OpenShow show(scene);
    PaneIn3D pane(show, false);
    const std::string before = show.File();
    pane.ZoomTo({.node = group}, "##sliders", 1.f);
    pane.OpenGroup(group);

    pane.Click(pane.OnControl(lfo, "##shape", 0.9f));
    CHECK(pane.selected == NodeName{.path = {group}, .node = lfo});
    REQUIRE(PopupIsOpen());
    pane.Frame();

    const ImGuiWindow* list = ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
    REQUIRE(list != nullptr);
    pane.Click({list->DC.CursorStartPos.x + 8.f, list->DC.CursorStartPos.y + 1.4f * kLine});
    CHECK(show.File() != before);
    CHECK(show.Steps() == 1);
    CHECK_FALSE(PopupIsOpen());
    show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("controls on blocks: a click on a switcher's input holds it", "[graph3d][controls]")
{
    test::NodeScene scene;
    const std::string switcher = scene.Add(NodeType::Switcher);
    REQUIRE(model::Connect(scene.Graph(), scene.AddPreset(), switcher, 0));
    scene.Node(switcher).x = 400.f;
    AddFarNode(scene);
    OpenShow show(scene);
    show.context.switchers[switcher] = {};
    PaneIn3D pane(show, false);
    pane.ZoomTo({.node = switcher}, "in:0", 1.f);

    pane.Click(pane.OnControl(switcher, "in:0", 0.5f));
    CHECK(show.context.holds == std::vector{std::pair{switcher, 0}});
    CHECK(show.Steps() == 0);
}

TEST_CASE("controls on blocks: Random, and a preset from the browser", "[graph3d][controls]")
{
    PresetScene presets;
    OpenShow show(presets.scene);
    show.context.presetLibrary = &presets.library;
    PaneIn3D pane(show);
    const std::string first = PathOf(show, presets.preset);
    const float scale = GENERATE(0.5f, 1.f);
    pane.ZoomTo({.node = presets.preset}, kStepping, scale);

    pane.Click(pane.OnControl(presets.preset, kStepping, kRandom));
    const std::string random = PathOf(show, presets.preset);
    CHECK(random != first);
    CHECK(show.Steps() == 1);

    pane.Click(pane.OnControl(presets.preset, kStepping, kBrowse));
    REQUIRE(show.context.browsers[presets.preset].open);
    show.context.thumbnailRects.clear();
    pane.Frames(3);
    REQUIRE(show.context.thumbnailRects.size() >= 4);

    // Its pictures are as big from afar, and beside the block. The one that's on it is no change.
    const std::size_t last = show.context.thumbnailRects.size();
    for (std::size_t i = last - 4; i < last; ++i)
    {
        const auto [min, max] = show.context.thumbnailRects[i];
        CHECK(max.x - min.x > 100.f);
        const graphview::Node& node = pane.Find(presets.preset);
        CHECK(min.x > pane.On(node, {node.half.x, 0.f, 0.f}).x);
        pane.Click({(min.x + max.x) * 0.5f, max.y - 8.f});
    }
    CHECK(show.Steps() >= 4);
    CHECK(show.context.browsers[presets.preset].open);
}

TEST_CASE("controls on blocks: Random and Browse stay in reach of a selected block from afar",
          "[graph3d][controls]")
{
    PresetScene presets;
    OpenShow show(presets.scene);
    show.context.presetLibrary = &presets.library;
    PaneIn3D pane(show);
    pane.ZoomTo({.node = presets.preset}, kStepping, 0.25f);
    REQUIRE(WindowCalled("in-reach") != nullptr);
    const auto onBar = [](float share) {
        const ImGuiWindow* bar = WindowCalled("in-reach");
        return ImVec2{bar->WorkRect.Min.x + share * 264.f, bar->WorkRect.GetCenter().y};
    };

    SECTION("they do the same there")
    {
        const std::string first = PathOf(show, presets.preset);
        pane.Click(onBar(kRandom));
        CHECK(PathOf(show, presets.preset) != first);
        CHECK(show.Steps() == 1);
        CHECK(pane.selected == NodeName{.node = presets.preset});

        pane.Click(onBar(kBrowse));
        pane.Frames(3);
        CHECK(show.context.browsers[presets.preset].open);
        const ImGuiWindow* bar = WindowCalled("in-reach");
        const ImGuiWindow* browser = WindowCalled("##browser");
        REQUIRE(browser != nullptr);
        CHECK_FALSE(browser->Rect().Overlaps(bar->Rect()));
    }
    SECTION("not when it isn't selected")
    {
        pane.selected.reset();
        pane.Frames(2);
        CHECK(WindowCalled("in-reach") == nullptr);
    }
    SECTION("not when it's turned")
    {
        pane.PressKey(ImGuiKey_R);
        pane.Frames(20);
        CHECK(WindowCalled("in-reach") == nullptr);
    }
    SECTION("not when its own are as easy to press")
    {
        pane.pinch = 4.f;
        pane.Frames(3);
        CHECK(WindowCalled("in-reach") == nullptr);
    }
    SECTION("over the block, at the bottom of the pane")
    {
        const ImVec2 middle = pane.On(pane.Find(presets.preset), {});
        pane.Scroll(middle, {middle.x, pane.origin.y + pane.size.y - 30.f});
        const ImGuiWindow* bar = WindowCalled("in-reach");
        REQUIRE(bar != nullptr);
        CHECK(bar->Rect().Max.y < pane.On(pane.Find(presets.preset), {}).y);
    }
}

TEST_CASE("controls on blocks: they're in the 3D graph's font, and fit their blocks in it",
          "[graph3d][controls]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    PresetScene presets;
    const std::string id =
        type == NodeType::MilkdropPreset ? presets.preset : presets.scene.Add(type);
    OpenShow show(presets.scene);
    show.context.presetLibrary = &presets.library;
    test::HeadlessUi ui;
    CHECK(app::FindPixelFont() == nullptr);
    app::AddPixelFont();
    REQUIRE(app::FindPixelFont() != nullptr);
    unsigned char* pixels = nullptr; // as a window would, for its own textures
    int across = 0;
    int down = 0;
    ImGui::GetIO().Fonts->GetTexDataAsAlpha8(&pixels, &across, &down);

    ImGui::GetIO().DeltaTime = 1.f / 60.f;
    ImGui::NewFrame();
    ImGui::Begin("fits");
    {
        const app::PaperLook look;
        CHECK(ImGui::GetFont() == app::FindPixelFont());
        CHECK(ImGui::CalcTextSize("Random").x == Catch::Approx(6.f * 14.f * 0.6f).margin(2.));

        const model::Node node = show.scene.Node(id);
        const std::vector<app::Control> controls = app::NodeControls(node, show.context);
        const float wide = std::max(app::BlockWidthOf(type), 240.f) - 56.f;
        for (std::size_t i = 0; i < controls.size(); ++i)
        {
            const bool isShown = controls[i].visible == nullptr || controls[i].visible(node);
            if (!isShown || controls[i].kind != app::Control::Kind::Custom)
                continue;

            CAPTURE(model::Def(type).jsonName, controls[i].id);
            show.context.width = wide;
            ImGui::BeginGroup();
            app::DrawNodeControl(node, controls, static_cast<int>(i), show.context);
            ImGui::EndGroup();
            CHECK(ImGui::GetItemRectSize().x <= wide + 0.5f);
        }
    }
    CHECK(ImGui::GetFont() != app::FindPixelFont());
    ImGui::End();
    ImGui::Render();
}

TEST_CASE("controls on blocks: Esc closes the browser, and doesn't leave the group",
          "[graph3d][controls]")
{
    PresetScene presets;
    const std::string lfo = presets.scene.Add(NodeType::Lfo);
    presets.scene.Node(lfo).x = -400.f;
    const std::string group = model::GroupNodes(presets.scene.Graph(), {presets.preset, lfo});
    OpenShow show(presets.scene);
    show.context.presetLibrary = &presets.library;
    PaneIn3D pane(show);
    pane.selected = {.node = group}; // to the middle, away from the sign in the pane's corner
    pane.showsSelected = true;
    pane.Frames(40);
    pane.OpenGroup(group);
    REQUIRE(pane.PlacedHere().level == 1);

    pane.Click(pane.OnControl(presets.preset, kStepping, kBrowse));
    pane.Frames(2);
    const auto isOpen = [&] {
        return std::ranges::any_of(show.context.browsers,
                                   [](const auto& browser) { return browser.second.open; });
    };
    REQUIRE(isOpen());

    // A list that's open gets Esc first, and another pane that has the keys keeps it.
    using Input = app::Graph3DInput;
    CHECK_FALSE(app::AreKeysOurs(Input{.isOver = false, .hasFocus = false}));
    CHECK_FALSE(app::AreKeysOurs(Input{.isOver = true, .isTyping = true}));
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // as in Zebra
    pane.Click(pane.OnControl(lfo, "##shape", 0.5f));
    pane.Frame();
    REQUIRE(PopupIsOpen());
    pane.PressKey(ImGuiKey_Escape);
    pane.Frames(2);
    CHECK_FALSE(PopupIsOpen());
    CHECK(isOpen());

    pane.PressKey(ImGuiKey_Escape);
    pane.Frames(30);
    CHECK_FALSE(isOpen());
    CHECK(pane.PlacedHere().level == 1);
}

TEST_CASE("controls on blocks: the picture shows beside one, not black", "[graph3d][controls]")
{
    PresetScene presets;
    OpenShow show(presets.scene);
    PaneIn3D pane(show);
    pane.ZoomTo({.node = presets.preset}, kStepping, 1.f);

    // How far to the right anything of that row is drawn: the black behind it too.
    const ImVec2 left = pane.OnControl(presets.preset, kStepping, 0.f);
    const ImVec2 right = pane.OnControl(presets.preset, kStepping, 1.f);
    float end = left.x;
    for (const ImDrawList* drawn : ImGui::GetDrawData()->CmdLists)
    {
        for (const ImDrawVert& corner : drawn->VtxBuffer)
        {
            const bool isOnRow = std::abs(corner.pos.y - left.y) < 12.f;
            const bool isAlong = corner.pos.x >= left.x && corner.pos.x <= right.x + 1.f;
            if (isOnRow && isAlong)
                end = std::max(end, corner.pos.x);
        }
    }
    CHECK(end > left.x + 60.f);
    CHECK(end < right.x - 10.f);
}

TEST_CASE("controls on blocks: a tooltip leaves the rest as it was drawn", "[graph3d][controls]")
{
    PresetScene presets;
    OpenShow show(presets.scene);
    show.context.presetLibrary = &presets.library;
    PaneIn3D pane(show);
    pane.ZoomTo({.node = presets.preset}, kStepping, 2.f);

    pane.MoveTo({pane.origin.x + 5.f, pane.origin.y + pane.size.y - 5.f}); // off the block
    pane.Frames(2);
    const std::vector<Cut> before = CutsIn("Graph");
    REQUIRE(before.size() > 1);

    pane.MoveTo(pane.OnControl(presets.preset, kStepping, kRandom));
    pane.Frames(90); // a tooltip waits a little
    REQUIRE(WindowCalled("##Tooltip") != nullptr);
    CHECK(CutsIn("Graph") == before);
}

TEST_CASE("controls on blocks: a drag from one doesn't move the block", "[graph3d][controls]")
{
    PresetScene presets;
    OpenShow show(presets.scene);
    PaneIn3D pane(show);
    pane.ZoomTo({.node = presets.preset}, kStepping, 1.f);
    pane.selected.reset();
    const std::string before = show.File();
    const float share = GENERATE(kBrowse, 0.95f); // on a button, and beside the last one

    const ImVec2 from = pane.OnControl(presets.preset, kStepping, share);
    pane.Drag(from, {from.x + 90.f, from.y + 120.f});
    CHECK(pane.selected == NodeName{.node = presets.preset});
    CHECK(show.File() == before);
    CHECK_FALSE(show.context.browsers[presets.preset].open);
}

TEST_CASE("controls on blocks: nothing reaches one that can't be used", "[graph3d][controls]")
{
    PresetScene presets;
    presets.scene.Node(presets.preset).x = 500.f;
    const std::string cover = presets.scene.Add(NodeType::Lfo);
    OpenShow show(presets.scene);
    PaneIn3D pane(show);
    pane.ZoomTo({.node = presets.preset}, kStepping, 1.f);
    const auto isDrawn = [&] {
        const graphview::Node& node = pane.Find(presets.preset);
        return node.rows[static_cast<std::size_t>(pane.RowOf(node, kStepping))].isControlDrawn;
    };
    REQUIRE(isDrawn());

    SECTION("turned")
    {
        ImGui::GetIO().AddKeyEvent(ImGuiKey_R, true);
        pane.Frames(20);
    }
    SECTION("partly covered")
    {
        show.Edit([&](model::Graph& graph) {
            graph.Find(cover)->x = graph.Find(presets.preset)->x + 100.f;
            graph.Find(cover)->y = graph.Find(presets.preset)->y - 20.f;
        });
        pane.Frame();
    }
    SECTION("under the button that turns every node")
    {
        const graphview::Rect button = graphview::TurnButton(pane.size.x);
        const ImVec2 at{pane.origin.x + (button.left + button.right) * 0.5f,
                        pane.origin.y + pane.size.y - (button.bottom + button.top) * 0.5f};
        pane.Scroll(pane.OnControl(presets.preset, kStepping, kBrowse), at);
    }
    SECTION("tiny")
    {
        pane.pinch = 0.3f;
        pane.Frames(3);
    }
    CHECK_FALSE(isDrawn());

    pane.Click(pane.OnControl(presets.preset, kStepping, kBrowse));
    CHECK_FALSE(show.context.browsers[presets.preset].open);
}

TEST_CASE("controls on blocks: a list goes when its node or its scene does", "[graph3d][controls]")
{
    test::NodeScene scene;
    const std::string text = scene.Add(NodeType::Text);
    AddFarNode(scene); // or it couldn't be zoomed out far enough
    OpenShow show(scene);
    PaneIn3D pane(show, false);
    pane.ZoomTo({.node = text}, "##font", 1.f);
    pane.Click(pane.OnControl(text, "##font", 0.5f));
    REQUIRE(PopupIsOpen());

    SECTION("the node")
    {
        show.Edit([&](model::Graph& graph) { model::RemoveNode(graph, text); });
    }
    SECTION("the scene")
    {
        pane.scene = "another";
    }
    const std::string before = show.File();
    pane.Frames(2);
    CHECK_FALSE(PopupIsOpen());
    CHECK(show.File() == before);
}

TEST_CASE("controls on blocks: keys go to a field that's typed into", "[graph3d][controls]")
{
    test::NodeScene scene;
    const std::string expression = scene.Add(NodeType::Expression);
    AddFarNode(scene);
    OpenShow show(scene);
    PaneIn3D pane(show, false);
    pane.ZoomTo({.node = expression}, "##formula-row", 1.f);
    const float turn = pane.PlacedHere().nodes.back().front;
    pane.Click(pane.OnControl(expression, "##formula-row", 0.5f));

    for (const ImGuiKey key : {ImGuiKey_R, ImGuiKey_F, ImGuiKey_Escape})
    {
        pane.PressKey(key);
        pane.Frames(5);
        if (key != ImGuiKey_Escape)
            CHECK(pane.PlacedHere().nodes.back().front == turn);
        CHECK(pane.ScaleOf(pane.Find(expression)) == Catch::Approx(1.f).epsilon(0.01));
    }

    // Gone from under the keyboard, it ends the edit it was in the middle of.
    pane.Click(pane.OnControl(expression, "##formula-row", 0.5f));
    ImGui::GetIO().AddInputCharacter('7');
    pane.Frame();
    REQUIRE(show.Steps() == 1);
    const int ended = show.context.endedEdits;
    pane.pinch = 0.2f;
    pane.Frames(2);
    CHECK(show.context.endedEdits == ended + 1);
}

// Not run with the others: gv_tests "[measure-block-controls]" prints how long a frame takes.
TEST_CASE("controls on blocks: how long 50 nodes take", "[.][measure-block-controls]")
{
    PresetScene presets;
    for (int i = 1; i < 50; ++i)
    {
        const NodeType types[] = {NodeType::MilkdropPreset, NodeType::Text, NodeType::Switcher,
                                  NodeType::DrawField, NodeType::Lfo};
        const std::string id = presets.scene.Add(types[i % 5]);
        presets.scene.Node(id).x = static_cast<float>(i % 10) * 260.f;
        presets.scene.Node(id).y = static_cast<float>(i / 10) * 400.f;
    }
    OpenShow show(presets.scene);
    show.context.presetLibrary = &presets.library;
    PaneIn3D pane(show);
    pane.size = {6000.f, 4500.f}; // all of them at a zoom where controls show
    pane.Frames(3);
    constexpr int kTimes = 200;
    const auto time = [&](const char* what, const std::function<void()>& frame) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kTimes; ++i)
            frame();
        const std::chrono::duration<double, std::milli> took =
            std::chrono::steady_clock::now() - start;
        WARN(what << ": " << took.count() / kTimes << " ms a frame");
    };
    const auto& nodes = pane.artist.graph.levels[0].nodes;
    WARN(std::ranges::count_if(nodes,
                               [](const graphview::Node& node) {
                                   return std::ranges::any_of(node.rows,
                                                              &graphview::Row::isControlDrawn);
                               })
         << " blocks have controls");

    time("3D", [&] { pane.Frame(); });
    time("2D", [&] {
        ImGui::NewFrame();
        ImGui::Begin("2D");
        for (const model::Node& node : show.scene.Graph().nodes)
        {
            ImGui::PushID(node.id.c_str());
            app::DrawNodeBody(node, show.context);
            ImGui::PopID();
        }
        ImGui::End();
        ImGui::Render();
    });
}
