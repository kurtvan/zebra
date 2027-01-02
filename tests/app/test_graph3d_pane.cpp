// The 3D graph in the Graph pane, without a window (app/Graph3DPane.hpp): what scrolling, clicks
// and keys do, the view kept for each scene, and that looking never changes the show. Its picture
// is in gl/test_graph3d_pane_gl.cpp.

#include "app/Graph3DPane.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/Settings.hpp"
#include "graphview/LayOut.hpp"
#include "model/Groups.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_approx.hpp>

#include <filesystem>
#include <fstream>
#include <set>
#include <utility>

#include <unistd.h>

using namespace gv;
using namespace gv::graphview;
using app::Graph3DInput;
using app::Graph3DKey;
using app::LookRound;
using Catch::Approx;

namespace {

constexpr ImVec2 kPaneOrigin{20.f, 30.f};
constexpr ImVec2 kPaneSize{600.f, 400.f};

/// An LFO, and a group with an opacity in it, wired into the viewport.
struct Show {
    test::NodeScene scene;
    std::string lfo{scene.Add(model::NodeType::Lfo)};
    std::string opacity{scene.Add(model::NodeType::Opacity)};
    std::string group{};

    Show()
    {
        scene.Node(opacity).x = 400.f;
        model::Connect(scene.Graph(), opacity, "viewport", 0);
        group = model::GroupNodes(scene.Graph(), {opacity});
        REQUIRE_FALSE(group.empty());
    }
};

/// Notes what it's asked to draw.
class NotingArtist final : public app::GraphArtist
{
public:
    bool canDraw{true};
    int drawn{0};
    Look look{};
    int level{-1}, width{0}, height{0};
    Side side{Side::Front};
    Vec3 groupAt{}; //!< The middle of the scene's group, in the window: -1..1.

    auto CanDraw() -> bool override
    {
        return canDraw;
    }

    auto DrawGraph(const app::GraphToDraw& wanted) -> unsigned int override
    {
        ++drawn;
        look = wanted.view.Now();
        level = wanted.hands.LevelHere();
        side = wanted.hands.SideShown();
        width = wanted.width;
        height = wanted.height;
        for (const Node& node : wanted.graph.levels.front().nodes)
        {
            if (node.IsGroup())
                groupAt = wanted.view.InWindow(node.centre);
        }
        return 7;
    }
};

/// A window with the pane in it, and another beside it with a text field.
struct Screen3D {
    test::HeadlessUi ui;
    Show show;
    test::FakeNodeContext context{show.scene};
    app::Graph3DPane pane;
    NotingArtist artist;
    std::string scene{"scene"};
    ImVec2 size{kPaneSize};
    float pinch{1.f};
    PicturesSeen seen{}; //!< What the pane last asked for.
    bool hasPreviews{true};
    bool wants2D{false}, isTyping{false}, isShown{true}, opensMenu{false};

    Screen3D()
    {
        ImGui::GetIO().DisplaySize = ImVec2(1000.f, 600.f);
        PointAt({300.f, 250.f});
        Frames(3);
    }

    void Frame()
    {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0.f, 0.f});
        ImGui::SetNextWindowSize({640.f, 600.f});
        ImGui::Begin("Graph", nullptr, ImGuiWindowFlags_NoDecoration);
        if (isShown)
            wants2D = pane.Draw(scene, context, artist,
                                {.origin = kPaneOrigin,
                                 .size = size,
                                 .pinch = pinch,
                                 .screens = {.areOn = hasPreviews},
                                 .picturesOf = [this](const PicturesSeen& now) {
                                     seen = now;
                                     return ScreenPictures{};
                                 }});
        ImGui::End();
        DrawOtherPane();
        ImGui::Render();
        pinch = 1.f;
    }

    void DrawOtherPane()
    {
        static char typed[16] = "";
        ImGui::SetNextWindowPos({650.f, 0.f});
        ImGui::SetNextWindowSize({300.f, 600.f});
        ImGui::Begin("Other", nullptr, ImGuiWindowFlags_NoDecoration);
        if (isTyping)
            ImGui::SetKeyboardFocusHere();
        ImGui::InputText("search", typed, sizeof(typed));
        if (std::exchange(opensMenu, false))
            ImGui::OpenPopup("menu");
        if (ImGui::BeginPopup("menu"))
        {
            ImGui::TextUnformatted("An item");
            ImGui::EndPopup();
        }
        ImGui::End();
    }

    /// The pictures asked for in the next frame.
    auto Asked() -> std::set<std::string>
    {
        seen = {{{"nothing was asked", {}}}};
        Frame();
        std::set<std::string> asked;
        for (const PictureSeen& place : seen.places)
            asked.insert(place.picture);
        return asked;
    }

    void Frames(int count)
    {
        for (int i = 0; i < count; ++i)
            Frame();
    }

    void PointAt(ImVec2 at)
    {
        ImGui::GetIO().AddMousePosEvent(at.x, at.y);
    }

    /// Presses the key and lets it go, and waits for what flies or turns.
    void Press(ImGuiKey key)
    {
        ImGui::GetIO().AddKeyEvent(key, true);
        Frame();
        ImGui::GetIO().AddKeyEvent(key, false);
        Frames(30);
    }

    void Click(int button)
    {
        ImGui::GetIO().AddMouseButtonEvent(button, true);
        Frame();
        ImGui::GetIO().AddMouseButtonEvent(button, false);
        Frame();
    }

    void DoubleClickGroup()
    {
        PointAt({kPaneOrigin.x + (artist.groupAt.x + 1.f) * 0.5f * size.x,
                 kPaneOrigin.y + (1.f - artist.groupAt.y) * 0.5f * size.y});
        Click(0);
        Click(0);
        Frames(30);
    }
};

auto IsSame(const Look& one, const Look& other) -> bool
{
    return one.at == other.at && one.distance == other.distance;
}

/// Hands on `Show`, in a pane of 600 by 400.
struct Desk {
    Show show;
    test::FakeNodeContext context{show.scene};
    Graph graph{LayOut(app::ReadSceneBlocks(context))};
    View view{};
    Hands hands{graph, view};

    Desk()
    {
        hands.SetWindow(600.f, 400.f, 2.f);
        view.Jump(LookAtLevel(graph, view, 0));
    }

    /// What `input` moved the view by.
    auto MovedBy(const Graph3DInput& input) -> Vec3
    {
        const Vec3 before = view.Now().at;
        LookRound(hands, input);
        hands.Step(1.f);
        return view.Now().at - before;
    }

    auto ZoomedBy(const Graph3DInput& input) -> float
    {
        const float before = view.Now().distance;
        LookRound(hands, input);
        hands.Step(1.f);
        return before / view.Now().distance;
    }
};

} // namespace

TEST_CASE("3D graph pane: scrolling moves, pinching zooms, and only over the graph")
{
    Desk desk;
    const Graph3DInput over{.pointer = {300.f, 200.f}, .isOver = true};

    // As the 2D graph does: what's seen goes along with the fingers.
    Graph3DInput scroll = over;
    scroll.scrolledUp = 3.f;
    CHECK(desk.MovedBy(scroll).y > 0.f);
    scroll.scrolledUp = 0.f;
    scroll.scrolledAcross = 3.f;
    CHECK(desk.MovedBy(scroll).x < 0.f);

    Graph3DInput zoom = over;
    zoom.scrolledUp = 2.f;
    zoom.isZoomKeyDown = true;
    CHECK(desk.ZoomedBy(zoom) > 1.05f);
    Graph3DInput pinch = over;
    pinch.pinch = 1.25f;
    CHECK(desk.ZoomedBy(pinch) == Approx(1.25f));

    for (Graph3DInput elsewhere : {scroll, zoom, pinch})
    {
        elsewhere.isOver = false;
        elsewhere.hasFocus = true; // the pointer's on another pane: it's that one's
        CHECK(desk.MovedBy(elsewhere) == Vec3{});
        CHECK(desk.ZoomedBy(elsewhere) == 1.f);

        elsewhere.isOver = true;
        elsewhere.isMenuOpen = true;
        CHECK(desk.ZoomedBy(elsewhere) == 1.f);
    }
}

TEST_CASE("3D graph pane: keys work over it or with its focus, and never while typing")
{
    Desk desk;
    const auto sideAfter = [&](const Graph3DInput& input) {
        LookRound(desk.hands, input);
        desk.hands.Step(1.f);
        return desk.hands.SideShown();
    };

    CHECK(sideAfter({.key = Graph3DKey::TurnAll}) == Side::Front);
    CHECK(sideAfter({.isOver = true, .isTyping = true, .key = Graph3DKey::TurnAll}) == Side::Front);
    CHECK(sideAfter({.isOver = true, .isMenuOpen = true, .key = Graph3DKey::TurnAll}) ==
          Side::Front);
    CHECK(sideAfter({.isOver = true, .key = Graph3DKey::TurnAll}) == Side::Inputs);
    CHECK(sideAfter({.isOnBar = true, .key = Graph3DKey::TurnAllBack}) == Side::Front);
    CHECK(sideAfter({.isOnBar = true, .key = Graph3DKey::TurnAll}) == Side::Inputs);
    CHECK(sideAfter({.hasFocus = true, .key = Graph3DKey::TurnAll}) == Side::Back);
    CHECK(sideAfter({.hasFocus = true, .key = Graph3DKey::TurnAllBack}) == Side::Inputs);

    // Esc is for the pane with the focus, wherever the pointer is.
    CHECK(sideAfter({.isOver = true, .key = Graph3DKey::GoOut}) == Side::Inputs);
    CHECK(sideAfter({.hasFocus = true, .key = Graph3DKey::GoOut}) == Side::Front);
}

TEST_CASE("3D graph pane: a drag goes on off the graph, and ends with the button")
{
    Desk desk;
    LookRound(desk.hands, {.pointer = {300.f, 390.f},
                           .isOver = true,
                           .leftClicks = 1,
                           .isHeld = true,
                           .with = {.isPanning = true}});
    CHECK(desk.MovedBy({.pointer = {-50.f, 390.f}, .isHeld = true}).x > 0.f);
    CHECK(desk.MovedBy({.pointer = {-50.f, 390.f}}) == Vec3{});
    CHECK(desk.MovedBy({.pointer = {300.f, 300.f}, .isOver = true}) == Vec3{});
}

TEST_CASE("3D graph pane: Dear ImGui's keys, clicks and scroll reach the graph")
{
    Screen3D screen;
    const Look whole = screen.artist.look;
    CHECK(screen.artist.width == 600);
    CHECK(screen.artist.height == 400);

    screen.Press(ImGuiKey_R);
    CHECK(screen.artist.side == Side::Inputs);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
    screen.Press(ImGuiKey_R);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
    CHECK(screen.artist.side == Side::Front);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, true); // Cmd+R is Revert
    screen.Press(ImGuiKey_R);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, false);
    CHECK(screen.artist.side == Side::Front);

    screen.DoubleClickGroup();
    CHECK(screen.artist.level == 1);
    screen.Press(ImGuiKey_Escape);
    CHECK(screen.artist.level == 0);

    ImGui::GetIO().AddMouseWheelEvent(0.f, 2.f);
    screen.Frame();
    CHECK_FALSE(IsSame(screen.artist.look, whole));
    screen.Press(ImGuiKey_Escape); // the group was selected: F would show that
    screen.Press(ImGuiKey_F);
    CHECK(IsSame(screen.artist.look, whole));

    screen.isTyping = true;
    screen.Frames(3);
    screen.Press(ImGuiKey_R);
    CHECK(screen.artist.side == Side::Front);
}

TEST_CASE("3D graph pane: Esc closes an open menu first, and only then leaves the group")
{
    Screen3D screen;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // as in Zebra
    screen.DoubleClickGroup();
    REQUIRE(screen.artist.level == 1);

    screen.opensMenu = true;
    screen.Frames(3);
    REQUIRE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
    screen.Press(ImGuiKey_Escape);
    CHECK_FALSE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
    CHECK(screen.artist.level == 1);

    screen.Press(ImGuiKey_Escape);
    CHECK(screen.artist.level == 0);
}

TEST_CASE("3D graph pane: only the pictures that can be seen are asked for")
{
    using Ids = std::set<std::string>;
    Screen3D screen;
    const Ids both{"viewport", screen.show.opacity}; // the group's is that of what's in it
    CHECK(screen.Asked() == both);

    screen.PointAt({kPaneOrigin.x + 5.f, kPaneOrigin.y + kPaneSize.y - 5.f});
    screen.Click(0); // on nothing: it has the focus now
    screen.PointAt({300.f, 250.f});

    screen.Press(ImGuiKey_R); // their sides
    CHECK(screen.Asked().empty());
    screen.Press(ImGuiKey_Escape);
    CHECK(screen.Asked() == both);

    screen.size = {18.f, 12.f};
    CHECK(screen.Asked().empty()); // all of it too small
    screen.size = kPaneSize;

    ImGui::GetIO().AddMouseWheelEvent(0.f, 500.f);
    CHECK(screen.Asked().empty()); // all of it out of sight
    screen.Press(ImGuiKey_F);
    CHECK(screen.Asked() == both);

    screen.DoubleClickGroup();
    CHECK(screen.Asked() == Ids{screen.show.opacity});
    screen.Press(ImGuiKey_Escape);
    CHECK(screen.seen.underPointer == screen.show.opacity); // the pointer's still on the group
    screen.PointAt({800.f, 300.f});                         // another pane
    screen.Frame();
    CHECK(screen.seen.underPointer.empty());

    screen.show.scene.Node("viewport").expanded = false;
    CHECK(screen.Asked() == Ids{screen.show.opacity});
    screen.hasPreviews = false;
    CHECK(screen.Asked().empty());
}

TEST_CASE("3D graph pane: a scroll over another pane isn't the graph's")
{
    Screen3D screen;
    const Look whole = screen.artist.look;
    screen.Click(0); // it has the focus
    screen.PointAt({800.f, 300.f});
    screen.Frame();
    ImGui::GetIO().AddMouseWheelEvent(0.f, 2.f);
    screen.pinch = 1.5f;
    screen.Frames(2);
    CHECK(IsSame(screen.artist.look, whole));
}

TEST_CASE("3D graph pane: every scene keeps its own view, until it's forgotten")
{
    Screen3D screen;
    const Look whole = screen.artist.look;
    screen.DoubleClickGroup();
    const Look inside = screen.artist.look;
    REQUIRE(screen.artist.level == 1);

    screen.scene = "another";
    screen.Frame();
    CHECK(IsSame(screen.artist.look, whole));

    // Also when the pane was closed, or showed something else.
    screen.isShown = false;
    const int drawn = screen.artist.drawn;
    screen.Frames(5);
    CHECK(screen.artist.drawn == drawn);

    screen.isShown = true;
    screen.scene = "scene";
    screen.Frame();
    CHECK(IsSame(screen.artist.look, inside));
    CHECK(screen.artist.level == 1);

    screen.pane.ForgetScene("scene");
    screen.Frame();
    CHECK(IsSame(screen.artist.look, whole));
}

TEST_CASE("3D graph pane: the scene stays whole while the pane finds its size")
{
    Screen3D screen;
    const float distance = screen.artist.look.distance;
    screen.size = {300.f, 400.f};
    screen.Frame();
    CHECK(screen.artist.look.distance > distance * 1.5f);

    ImGui::GetIO().AddMouseWheelEvent(0.f, 2.f);
    screen.Frame();
    const Look moved = screen.artist.look;
    screen.size = kPaneSize;
    screen.Frame();
    CHECK(IsSame(screen.artist.look, moved));

    // On Retina, in the screen's own pixels.
    ImGui::GetIO().DisplayFramebufferScale = ImVec2(2.f, 2.f);
    screen.Frame();
    CHECK(screen.artist.width == 1200);
}

TEST_CASE("3D graph pane: what's looked at can be deleted, down to the last node")
{
    Screen3D screen;
    screen.DoubleClickGroup();
    REQUIRE(screen.artist.level == 1);

    std::erase_if(screen.show.scene.Graph().nodes,
                  [&](const model::Node& node) { return node.id == screen.show.group; });
    screen.Frame();
    CHECK(screen.artist.level == 0);

    screen.show.scene.Graph() = {};
    screen.Frames(2);
    screen.Press(ImGuiKey_R);
    screen.Press(ImGuiKey_F);
    screen.Click(0);
    CHECK(screen.artist.drawn > 0);

    screen.pane.ForgetEveryScene(); // and a scene that has none when it's first opened
    screen.Frames(2);
    CHECK(screen.artist.level == 0);
}

TEST_CASE("3D graph pane: looking round leaves the show as it was")
{
    Screen3D screen;
    const std::string before = model::SerializePerformance(screen.show.scene.performance);
    screen.DoubleClickGroup();
    screen.Press(ImGuiKey_R);
    screen.Press(ImGuiKey_Backspace);
    screen.Press(ImGuiKey_Escape);

    ImGui::GetIO().AddMouseButtonEvent(0, true);
    screen.Frame();
    screen.PointAt({100.f, 100.f});
    screen.Frame();
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    screen.Frames(2);
    screen.Click(1);

    CHECK(model::SerializePerformance(screen.show.scene.performance) == before);
    CHECK(screen.context.edits.empty()); // so there's no undo step, and nothing to save
}

TEST_CASE("3D graph pane: where it can't be drawn, there's a way back to the 2D graph")
{
    Screen3D screen;
    screen.artist.canDraw = false;
    const int drawn = screen.artist.drawn;
    screen.Frames(2);
    CHECK(screen.artist.drawn == drawn);
    CHECK_FALSE(screen.wants2D);

    // The button, under two lines of words.
    bool wanted = false;
    for (float y = 40.f; y < 120.f && !wanted; y += 6.f)
    {
        screen.PointAt({60.f, y});
        ImGui::GetIO().AddMouseButtonEvent(0, true);
        screen.Frames(2);
        ImGui::GetIO().AddMouseButtonEvent(0, false);
        screen.Frame();
        wanted = screen.wants2D;
        screen.Frame();
    }
    CHECK(wanted);
}

TEST_CASE("3D graph pane: it's on unless it's switched off, and that's remembered")
{
    const auto file = std::filesystem::temp_directory_path() /
                      ("gv-graph3d-" + std::to_string(getpid()) + ".json");
    std::filesystem::remove(file);
    CHECK(app::Settings::Load(file).graph3D); // no file yet

    // Older settings files hold the old default, which nobody chose.
    std::ofstream(file) << R"({"graph3D": false})";
    auto settings = app::Settings::Load(file);
    CHECK(settings.graph3D);

    settings.graph3D = false;
    REQUIRE(settings.Save(file).empty());
    CHECK_FALSE(app::Settings::Load(file).graph3D);
    std::filesystem::remove(file);
}

TEST_CASE("3D graph pane: the smoke tests' settings ask for the 2D graph")
{
    const auto file = std::filesystem::path(GV_TEST_FIXTURES_DIR) / "graph-2d-settings.json";

    CHECK_FALSE(app::Settings::Load(file).graph3D);
}
