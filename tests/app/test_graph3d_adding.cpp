// Adding nodes in the 3D graph (app/Graph3DAdding.hpp): the Add menu where the ground is
// right-clicked, the same edit as today's graph makes (AddEntryNode), and where there's room.

#include "app/Graph3DAdding.hpp"
#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using Catch::Approx;
using graphview::CanvasPlace;
using graphview::NodeName;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

using Path = std::vector<std::string>;

/// A noise two groups deep, beside what draws it. All of it is left of the Viewport.
struct Nested {
    test::NodeScene scene{};
    std::string noise{Add(NodeType::Noise, 0.f)};
    std::string draw{Add(NodeType::DrawField, 400.f)};
    std::string inner{};
    std::string outer{};

    Nested()
    {
        scene.Node("viewport").x = 1000.f;
        model::Connect(scene.Graph(), noise, draw, 0);
        model::Connect(scene.Graph(), draw, "viewport", 0);
        inner = model::GroupNodes(scene.Graph(), {noise});
        outer = model::GroupNodes(scene.Graph(), {inner, draw});
    }

    auto Add(NodeType type, float x) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).x = x;
        return id;
    }
};

auto NodeIn(const OpenShow& show, const Path& path, const std::string& id) -> model::Node
{
    const model::Graph* graph = model::GraphInside(show.scene.performance.scenes[0].graph, path);
    REQUIRE(graph != nullptr);
    REQUIRE(graph->Find(id) != nullptr);
    return *graph->Find(id);
}

/// The show file once today's graph has added the menu's first match for `search` there.
auto FileAddedIn2D(const model::Document& before,
                   const Path& path,
                   const char* search,
                   CanvasPlace at) -> std::string
{
    model::Document document = before;
    const auto entries = app::AddMenuEntries(document.Get().scenes[0].graph);
    const app::AddEntry entry = app::SearchAddMenu(entries, search).at(0);
    const auto add = [&](model::Graph& graph) {
        app::AddEntryNode(*model::GraphInside(graph, path), entry, at.x, at.y);
    };
    REQUIRE(model::TryEditGraph(document, 0, add, app::AddLabel(entry)).empty());
    return model::SerializePerformance(document.Get());
}

/// Every two nodes on the level in hand are apart.
void CheckNoneOverlap(const PaneIn3D& pane)
{
    const auto& nodes =
        pane.artist.graph.levels[static_cast<std::size_t>(pane.PlacedHere().level)].nodes;
    for (std::size_t i = 0; i < nodes.size(); ++i)
    {
        for (std::size_t j = 0; j < i; ++j)
        {
            INFO(nodes[i].id << " and " << nodes[j].id);
            const graphview::Rect one = BoundsOf(nodes[i]);
            const graphview::Rect other = BoundsOf(nodes[j]);
            CHECK((one.left >= other.right || other.left >= one.right || one.bottom >= other.top ||
                   other.bottom >= one.top));
        }
    }
}

} // namespace

TEST_CASE("3D graph: the Add menu adds a node where it was opened", "[graph3d][adding]")
{
    const std::string search = GENERATE("lfo", "preset", "noise", "sphere");
    CAPTURE(search);
    const Nested nested;
    OpenShow show(nested.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const model::Document document = show.document;
    const graphview::Look look = pane.artist.view.Now();

    const CanvasPlace wanted{200.f, 420.f};
    const std::string added = pane.Add(pane.OnGround(wanted), search.c_str());

    const model::Node node = NodeIn(show, {}, added);
    CHECK(node.x == Approx(wanted.x).margin(2.f)); // the pointer is on whole points
    CHECK(node.y == Approx(wanted.y).margin(2.f));
    CHECK(show.File() == FileAddedIn2D(document, {}, search.c_str(), {node.x, node.y}));
    CHECK(show.Steps() == 1);
    if (node.type == NodeType::MilkdropPreset) // it hears the scene's audio straight away
        CHECK(show.scene.Graph().WireInto(added, model::kPresetAudioInput) != nullptr);
    CHECK(pane.artist.picked == NodeName{.node = added});
    CHECK_FALSE(PaneIn3D::IsMenuOpen());
    CHECK(pane.artist.view.Now().at == look.at); // it's in sight already
    CHECK(pane.artist.view.Now().distance == look.distance);

    show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("3D graph: a node is added in the group that's looked into", "[graph3d][adding]")
{
    const Nested nested;
    const int depth = GENERATE(0, 1, 2);
    const bool isMoved = GENERATE(false, true);
    CAPTURE(depth, isMoved);
    const Path path = depth == 0   ? Path{}
                      : depth == 1 ? Path{nested.outer}
                                   : Path{nested.outer, nested.inner};
    OpenShow show(nested.scene);
    PaneIn3D pane(show);
    for (const std::string& group : path)
        pane.OpenGroup(group);

    if (isMoved)
    {
        pane.MoveTo({500.f, 400.f});
        ImGui::GetIO().AddMouseWheelEvent(3.f, -4.f);
        pane.Frame();
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, true);
        ImGui::GetIO().AddMouseWheelEvent(0.f, 2.f);
        pane.Frame();
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, false);
        pane.Frames(20);
    }

    const std::string before = show.File();
    const model::Document document = show.document;
    const ImVec2 pointer{pane.origin.x + 60.f, pane.origin.y + 640.f};
    const std::string added = pane.Add(pointer, "lfo");

    REQUIRE(pane.selected == NodeName{path, added});
    const model::Node node = NodeIn(show, path, added);
    CHECK(show.File() == FileAddedIn2D(document, path, "lfo", {node.x, node.y}));
    CHECK(show.Steps() == 1);
    CheckNoneOverlap(pane);

    // Its corner is under the pointer, also with a group round it that has grown.
    const ImVec2 corner = pane.OnGround({node.x, node.y});
    CHECK(corner.x == Approx(pointer.x).margin(3.f));
    CHECK(corner.y == Approx(pointer.y).margin(3.f));

    show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("3D graph: a new node is clear of the others", "[graph3d][adding]")
{
    const Nested nested;
    const bool isInside = GENERATE(false, true);
    CAPTURE(isInside);
    OpenShow show(nested.scene);
    PaneIn3D pane(show);
    if (isInside)
        pane.OpenGroup(nested.outer);

    // Left of a node, but so near that it would lie over it. The way out is left: 150 units.
    constexpr float kBetween = 24.f;
    const graphview::Rect near = BoundsOf(pane.Find(isInside ? nested.draw : nested.outer));
    const graphview::Vec3 beside{near.left - kBetween - 2.f * graphview::kHalfWidth + 150.f,
                                 (near.top + near.bottom) * 0.5f + 60.f, 0.f};
    const model::Document document = show.document;
    const std::string added =
        pane.Add(pane.OnScreen(PointAt(pane.PlacedHere().frame, beside)), "lfo");

    CheckNoneOverlap(pane);
    const graphview::Rect fresh = BoundsOf(pane.Find(added));
    CHECK(fresh.right == Approx(near.left - kBetween).margin(2.f));
    const model::Node node = NodeIn(show, pane.selected->path, added);
    CHECK(show.File() == FileAddedIn2D(document, pane.selected->path, "lfo", {node.x, node.y}));
    CHECK(show.Steps() == 1);
}

TEST_CASE("3D graph: a new node that lands out of sight is shown", "[graph3d][adding]")
{
    // A wall of nodes with gaps no node fits in.
    test::NodeScene scene;
    scene.Node("viewport").x = -2000.f;
    for (int i = 0; i < 25; ++i)
    {
        const std::string id = scene.Add(NodeType::Lfo);
        scene.Node(id).x = static_cast<float>(i % 5) * 160.f;
        scene.Node(id).y = static_cast<float>(i / 5) * 260.f;
    }
    OpenShow show(scene);
    PaneIn3D pane(show);
    const CanvasPlace gap{2.f * 160.f - 8.f, 2.f * 260.f + 40.f};

    // As near as it goes, on the gap.
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, true);
    for (int i = 0; i < 40; ++i)
    {
        pane.MoveTo(pane.OnGround(gap));
        ImGui::GetIO().AddMouseWheelEvent(0.f, 1.f);
        pane.Frame();
    }
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Super, false);
    pane.Frames(20);

    const std::string added = pane.Add(pane.OnGround(gap), "constant");
    pane.Frames(30);
    CheckNoneOverlap(pane);
    const graphview::Node& node = pane.Find(added);
    const ImVec2 title = pane.On(node, TitleAt(node));
    CHECK(title.x > pane.origin.x);
    CHECK(title.x < pane.origin.x + pane.size.x);
    CHECK(title.y > pane.origin.y);
    CHECK(title.y < pane.origin.y + pane.size.y);
}

TEST_CASE("3D graph: what doesn't open the Add menu, or closes it", "[graph3d][adding]")
{
    const Nested nested;
    OpenShow show(nested.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const ImVec2 ground{pane.origin.x + 60.f, pane.origin.y + 640.f};

    SECTION("a right-drag, which turns")
    {
        pane.RightDrag(ground, {ground.x + 80.f, ground.y});
        pane.Frame();
        CHECK_FALSE(PaneIn3D::IsMenuOpen());
    }
    SECTION("a right-click on a node")
    {
        pane.RightClick(pane.On(pane.Find(nested.outer), {}));
        CHECK_FALSE(PaneIn3D::IsMenuOpen());
    }
    SECTION("a wire let go over nothing, as in today's graph")
    {
        pane.Drag(pane.OnPin(nested.outer), ground);
        pane.Frame();
        CHECK_FALSE(PaneIn3D::IsMenuOpen());
    }
    SECTION("Esc, which stays in the group")
    {
        pane.OpenGroup(nested.outer);
        const int level = pane.PlacedHere().level;
        pane.RightClick(ground);
        REQUIRE(PaneIn3D::IsMenuOpen());
        pane.Frame();
        pane.PressKey(ImGuiKey_Escape);
        pane.Frames(30);
        CHECK_FALSE(PaneIn3D::IsMenuOpen());
        CHECK(pane.PlacedHere().level == level);
    }
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);
}

TEST_CASE("3D graph: the Add menu goes when there's nowhere left to add", "[graph3d][adding]")
{
    test::NodeScene scene;
    const std::string noise = scene.Add(NodeType::Noise);
    OpenShow show(scene);
    std::string group;
    show.Edit([&](model::Graph& graph) { group = model::GroupNodes(graph, {noise}); });
    PaneIn3D pane(show);
    pane.OpenGroup(group);
    pane.RightClick({pane.origin.x + 60.f, pane.origin.y + 640.f});
    pane.Frame();
    REQUIRE(PaneIn3D::IsMenuOpen());

    SECTION("the group was undone")
    {
        show.Undo();
    }
    SECTION("another scene shows")
    {
        pane.scene = "another";
    }
    const std::string left = show.File();
    pane.Frame();
    CHECK_FALSE(PaneIn3D::IsMenuOpen());
    pane.Type("lfo");
    pane.PressKey(ImGuiKey_Enter);
    CHECK(show.File() == left);
}

TEST_CASE("3D graph: the Add menu stays while the scene changes round it", "[graph3d][adding]")
{
    const Nested nested;
    OpenShow show(nested.scene);
    PaneIn3D pane(show);
    pane.RightClick(pane.OnGround({200.f, 420.f}));
    pane.Frame();

    show.Edit([](model::Graph& graph) { model::AddNode(graph, NodeType::Lfo, 100.f, 400.f); });
    pane.Type("noise");
    pane.PressKey(ImGuiKey_Enter);
    pane.Frame();
    REQUIRE(pane.selected);
    CHECK(NodeIn(show, {}, pane.selected->node).type == NodeType::Noise);
    CHECK(show.Steps() == 2);
    CheckNoneOverlap(pane);
}

TEST_CASE("3D graph: a scene is built from an empty one", "[graph3d][adding]")
{
    OpenShow show{test::NodeScene{}};
    PaneIn3D pane(show, false);
    const std::string before = show.File();
    const ImVec2 atTheLeft{pane.origin.x + 10.f, pane.origin.y + 400.f};
    const auto addLeftOfAll = [&](const char* search) {
        const std::string added = pane.Add(atTheLeft, search);
        pane.PressKey(ImGuiKey_F);
        pane.Frames(30);
        return added;
    };
    CHECK(app::HowToBegin(show.scene.Graph()) != nullptr);

    const std::string draw = addLeftOfAll("draw field");
    const std::string noise = addLeftOfAll("noise");
    pane.Drag(pane.OnPin(noise), pane.OnPin(draw, "in:0"));
    pane.Drag(pane.OnPin(draw), pane.OnPin("viewport", "in:0"));

    const model::Graph& built = show.scene.Graph();
    REQUIRE(built.wires.size() == 2);
    CHECK(model::ValidateGraph(built).empty());
    CHECK(built.WireInto(draw, 0)->fromNode == noise);
    CHECK(built.WireInto("viewport", 0)->fromNode == draw);
    CHECK(show.Steps() == 4);
    CHECK(app::HowToBegin(built) == nullptr);

    for (int step = 0; step < 4; ++step)
        show.Undo();
    CHECK(show.File() == before);
}
