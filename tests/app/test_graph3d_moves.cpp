// Nodes moved in the 3D graph move in the show (app/Graph3DEdits.hpp): the same edit as today's
// graph makes (app/NodeMoves.hpp), one undo step for a drag, at the top and in groups in groups.

#include "app/Graph3DEdits.hpp"
#include "app/NodeMoves.hpp"
#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using Catch::Approx;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

using Path = std::vector<std::string>;

/// A noise and its octaves two groups deep, beside what draws them.
struct Nested {
    test::NodeScene scene{};
    std::string noise{Add(NodeType::Noise, 0.f, 0.f)};
    std::string octaves{Add(NodeType::Octaves, 300.f, 40.f)};
    std::string draw{Add(NodeType::DrawField, 640.f, 0.f)};
    std::string inner{};
    std::string outer{};

    Nested()
    {
        scene.Node("viewport").x = 1000.f;
        model::Connect(scene.Graph(), noise, octaves, 0);
        model::Connect(scene.Graph(), octaves, draw, 0);
        model::Connect(scene.Graph(), draw, "viewport", 0);
        inner = model::GroupNodes(scene.Graph(), {noise, octaves});
        outer = model::GroupNodes(scene.Graph(), {inner, draw});
    }

    auto Add(NodeType type, float x, float y) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).x = x;
        scene.Node(id).y = y;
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

/// The show file once today's graph has moved the nodes there.
auto FileMovedIn2D(const OpenShow& show, const Path& path, const std::vector<app::MovedNode>& to)
    -> std::string
{
    model::Document document = show.document;
    const auto move = [&](model::Graph& graph) {
        app::MoveNodes(*model::GraphInside(graph, path), to);
    };
    REQUIRE(model::TryEditGraph(document, 0, move, app::MoveLabel(to.size())).empty());
    return model::SerializePerformance(document.Get());
}

auto OnTitle(const PaneIn3D& pane, const std::string& id) -> ImVec2
{
    const graphview::Node& node = pane.Find(id);
    return pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
}

/// Between its rim and its rows, where there's nothing.
auto OnEmptyFace(const PaneIn3D& pane, const std::string& id) -> ImVec2
{
    const graphview::Node& node = pane.Find(id);
    return pane.On(node, {-node.half.x + 8.f, -node.half.y + 8.f, node.half.z});
}

void CheckIsAt(ImVec2 at, ImVec2 wanted)
{
    CHECK(at.x == Approx(wanted.x).margin(2.0));
    CHECK(at.y == Approx(wanted.y).margin(2.0));
}

void OpenGroup(PaneIn3D& pane, const std::string& id)
{
    const int before = pane.PlacedHere().level;
    const ImVec2 title = OnTitle(pane, id);
    pane.Press(title);
    pane.LetGo();
    pane.Press(title);
    pane.LetGo();
    pane.Frames(90);
    REQUIRE(pane.PlacedHere().level != before);
}

} // namespace

TEST_CASE("3D graph edits: a dragged node moves as in today's graph, in groups too", "[graph3d]")
{
    Nested patch;
    OpenShow show(patch.scene);
    PaneIn3D pane(show, GENERATE(false, true));
    const int depth = GENERATE(0, 1, 2);
    const bool byTitle = GENERATE(true, false);
    CAPTURE(depth, byTitle);
    const Path path = depth == 0   ? Path{}
                      : depth == 1 ? Path{patch.outer}
                                   : Path{patch.outer, patch.inner};
    const std::string id = depth == 0 ? patch.outer : depth == 1 ? patch.draw : patch.octaves;
    for (const std::string& group : path)
        OpenGroup(pane, group);

    const auto grip = [&] { return byTitle ? OnTitle(pane, id) : OnEmptyFace(pane, id); };
    const std::string before = show.File();
    const int steps = show.Steps();
    const model::Node was = NodeIn(show, path, id);
    const ImVec2 from = grip();
    const ImVec2 to{from.x + 60.f, from.y + 35.f};
    pane.Drag(from, to);
    pane.Frames(2);

    const model::Node now = NodeIn(show, path, id);
    CHECK(now.x > was.x + 10.f);
    CHECK(now.y > was.y + 5.f); // down on the screen is down in the show
    CHECK(now.x == std::floor(now.x));
    CheckIsAt(grip(), to); // also once the group has grown round it
    CHECK(show.Steps() == steps + 1);
    CHECK(show.document.UndoLabel() == "Move Node");

    const std::string moved = show.File();
    show.Undo();
    CHECK(show.File() == before);
    CHECK(moved == FileMovedIn2D(show, path, {{id, now.x, now.y}}));
    pane.Frame();
    CheckIsAt(grip(), from);
}

TEST_CASE("3D graph edits: a small slip while clicking moves nothing", "[graph3d]")
{
    Nested patch;
    OpenShow show(patch.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const ImVec2 title = OnTitle(pane, patch.outer);

    pane.Press(title);
    pane.MoveTo({title.x + 3.f, title.y + 3.f});
    CHECK(pane.Find(patch.outer).lift == 0.f);
    CheckIsAt(OnTitle(pane, patch.outer), title);
    pane.LetGo();
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);

    // Let go of where it was, it's no edit either.
    pane.Frames(60); // or it's the second press of a double-click
    pane.Press(title);
    pane.MoveTo({title.x + 50.f, title.y});
    CHECK(pane.Find(patch.outer).lift == 1.f);
    pane.MoveTo(title);
    pane.LetGo();
    CHECK(show.Steps() == 0);

    pane.Frames(60);
    OpenGroup(pane, patch.outer);
    CHECK(show.File() == before);
}

TEST_CASE("3D graph edits: a group's edge stays put, and dragging it moves the view", "[graph3d]")
{
    Nested patch;
    OpenShow show(patch.scene);
    PaneIn3D pane(show);
    OpenGroup(pane, patch.outer);
    const std::string before = show.File();
    const ImVec2 title = OnTitle(pane, graphview::kOutputsNode);
    const ImVec2 to{title.x - 40.f, title.y + 20.f};

    const ImVec2 other = OnTitle(pane, patch.draw);
    pane.Drag(title, to);
    CheckIsAt(OnTitle(pane, graphview::kOutputsNode), to);
    CheckIsAt(OnTitle(pane, patch.draw), {other.x - 40.f, other.y + 20.f});
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);
}

TEST_CASE("3D graph edits: a node in hand lives through frames, and changes the show once",
          "[graph3d]")
{
    Nested patch;
    const std::string lfo = patch.Add(NodeType::Lfo, 0.f, 500.f);
    OpenShow show(patch.scene);
    PaneIn3D pane(show);
    show.Edit([&](model::Graph& graph) { graph.Find(lfo)->x = 20.f; }); // to undo meanwhile
    pane.Frame();
    const std::string before = show.File();
    const ImVec2 from = OnTitle(pane, patch.outer);
    ImVec2 at = from;
    pane.Press(from);
    for (int frame = 1; frame <= 30; ++frame)
    {
        show.context.signals[lfo] = 0.03f * static_cast<float>(frame);
        at = {from.x + 2.f * static_cast<float>(frame), from.y + static_cast<float>(frame)};
        pane.MoveTo(at);
        if (frame > 4) // further than a slip
            CheckIsAt(OnTitle(pane, patch.outer), at);
        REQUIRE(show.File() == before);
    }

    const bool isUndone = GENERATE(false, true);
    if (isUndone)
        show.Undo();
    pane.Frames(5); // with a still hand
    CheckIsAt(OnTitle(pane, patch.outer), at);
    const int steps = show.Steps();
    pane.LetGo();
    pane.Frames(2);
    CHECK(show.Steps() == steps + 1);
    CheckIsAt(OnTitle(pane, patch.outer), at);
    CHECK(NodeIn(show, {}, lfo).x == (isUndone ? 0.f : 20.f));
}

TEST_CASE("3D graph edits: a node in hand that goes away, or is put back, moves nothing",
          "[graph3d]")
{
    enum class End
    {
        Deleted,
        Undone,
        AnotherScene,
        Menu
    };
    const End end = GENERATE(End::Deleted, End::Undone, End::AnotherScene, End::Menu);
    CAPTURE(static_cast<int>(end));
    Nested patch;
    OpenShow show(patch.scene);
    std::string held;
    show.Edit(
        [&](model::Graph& graph) { held = model::AddNode(graph, NodeType::Noise, 0.f, 400.f); });
    PaneIn3D pane(show);
    const ImVec2 from = OnTitle(pane, held);
    pane.Press(from);
    pane.MoveTo({from.x + 50.f, from.y + 50.f});
    REQUIRE(pane.Find(held).lift == 1.f);

    if (end == End::Deleted)
        show.Edit([&](model::Graph& graph) { model::RemoveNode(graph, held); });
    if (end == End::Undone)
        show.Undo(); // the undo of adding it
    if (end == End::AnotherScene)
        pane.scene = "another";
    if (end == End::Menu)
        pane.opensMenu = true;
    pane.Frames(2);
    const std::string left = show.File();
    const int steps = show.Steps();
    pane.scene = "scene";
    pane.MoveTo({from.x + 90.f, from.y + 90.f});
    pane.LetGo();
    pane.Frames(2);
    CHECK(show.File() == left);
    CHECK(show.Steps() == steps);
    const bool isStillThere = end == End::AnotherScene || end == End::Menu;
    if (isStillThere)
        CheckIsAt(OnTitle(pane, held), from);
}

TEST_CASE("3D graph edits: several nodes move as in today's graph, in one step", "[graph3d]")
{
    Nested patch;
    OpenShow show(patch.scene);
    const bool isInside = GENERATE(false, true);
    const Path path = isInside ? Path{patch.outer, patch.inner} : Path{};
    const std::vector<std::string> ids = isInside
                                             ? std::vector{patch.noise, patch.octaves}
                                             : std::vector<std::string>{patch.outer, "viewport"};

    std::vector<graphview::NodeName> names{{path, "gone"}};
    std::vector<app::MovedNode> wanted;
    for (const std::string& id : ids)
    {
        const model::Node node = NodeIn(show, path, id);
        names.push_back({path, id});
        wanted.push_back({id, std::floor(node.x + 30.4f), std::floor(node.y - 20.f)});
    }
    const std::string before = show.File();
    const std::string moved = FileMovedIn2D(show, path, wanted);

    CHECK(app::CarryOut({graphview::MoveWish{names, 30.4f, -20.f}}, show.context).isChanged);
    CHECK(show.File() == moved);
    CHECK(show.context.edits.back().label == app::MoveLabel(2));
    CHECK(show.Steps() == 1);
    show.Undo();
    CHECK(show.File() == before);
}
