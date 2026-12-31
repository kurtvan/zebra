// Collapsing in the 3D graph: the mark right of a title folds a node up and opens it, as the 2D
// graph's arrow does, saved in the show with one undo step. Also what a node with several outputs
// says at its pins.

#include "app/BlockRows.hpp"
#include "app/graph3d_bench.hpp"
#include "graphview/FaceWords.hpp"
#include "graphview/Words.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_range.hpp>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

auto OnMark(const PaneIn3D& pane, const std::string& node) -> ImVec2
{
    const graphview::Node& on = pane.Find(node);
    const graphview::Rect box = CollapseMarkBox(on);
    return pane.On(on, {(box.left + box.right) * 0.5f, (box.bottom + box.top) * 0.5f, on.half.z});
}

auto NodeIn(const OpenShow& show, const std::string& id) -> const model::Node&
{
    return *show.document.Get().scenes[0].graph.Find(id);
}

/// A node of `type` clear of the Viewport.
auto AddAside(test::NodeScene& scene, NodeType type) -> std::string
{
    const std::string id = type == NodeType::Viewport ? "viewport" : scene.Add(type);
    scene.Node(id).x = 420.f;
    return id;
}

/// Particles folded up, with an LFO into its first `wires` settings.
auto AddWiredAndCollapsed(test::NodeScene& scene, int wires) -> std::string
{
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string id = AddAside(scene, NodeType::Particles);
    const model::Node node = scene.Node(id);
    for (int param = 0; param < wires; ++param)
        REQUIRE(model::Connect(scene.Graph(), lfo, id, model::ParamInput(node, param)));
    scene.Node(id).expanded = false;
    return id;
}

auto WindowShows(const char* part) -> bool
{
    for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    {
        const bool isThere = window->Active || window->WasActive;
        if (isThere && std::string_view(window->Name).find(part) != std::string_view::npos)
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("3D graph collapsing: the mark folds every type up and opens it, one undo step each",
          "[graph3d]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    test::NodeScene scene;
    const std::string id = AddAside(scene, type);
    OpenShow show(scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const int steps = show.Steps();
    const float tall = pane.Find(id).half.y;
    CAPTURE(model::Def(type).jsonName);

    pane.Click(OnMark(pane, id));
    CHECK_FALSE(NodeIn(show, id).expanded);
    CHECK(show.Steps() == steps + 1);
    CHECK(show.document.UndoLabel() == "Collapse Node");
    CHECK(pane.Find(id).isCollapsed);
    CHECK(pane.Find(id).half.y <= tall);

    // Nothing but that: the file is the one the 2D graph's arrow makes.
    OpenShow in2D(scene);
    in2D.Edit([&](model::Graph& graph) { graph.Find(id)->expanded = false; });
    CHECK(show.File() == in2D.File());

    pane.Frames(30); // else the next click is a double one
    pane.Click(OnMark(pane, id));
    CHECK(show.document.UndoLabel() == "Expand Node");
    CHECK(show.Steps() == steps + 2);
    CHECK(show.File() == before);
}

TEST_CASE("3D graph collapsing: in a group, and the group itself without going in", "[graph3d]")
{
    test::NodeScene scene;
    const std::string inside = scene.Add(NodeType::Opacity);
    const std::string group = model::GroupNodes(scene.Graph(), {inside});
    scene.Node(group).x = 420.f;
    OpenShow show(scene);
    PaneIn3D pane(show);

    // A double click's worth on the mark: folded and opened, and still outside.
    pane.Click(OnMark(pane, group));
    pane.Click(OnMark(pane, group));
    pane.Frames(30);
    CHECK(pane.PlacedHere().level == 0);

    pane.OpenGroup(group);
    REQUIRE(pane.PlacedHere().level != 0);
    const int steps = show.Steps();
    pane.Click(OnMark(pane, inside));

    CHECK(pane.Find(inside).isCollapsed);
    CHECK(show.Steps() == steps + 1);
    const std::vector<std::string> path{group};
    const model::Graph* level = model::GraphInside(show.document.Get().scenes[0].graph, path);
    CHECK_FALSE(level->Find(inside)->expanded);
}

TEST_CASE("3D graph collapsing: a drag from the mark moves the node and leaves it open",
          "[graph3d]")
{
    test::NodeScene scene;
    const std::string id = AddAside(scene, NodeType::Opacity);
    OpenShow show(scene);
    PaneIn3D pane(show);
    const ImVec2 mark = OnMark(pane, id);

    pane.Drag(mark, {mark.x + 60.f, mark.y});

    CHECK(NodeIn(show, id).expanded);
    CHECK(NodeIn(show, id).x > 420.f);
}

TEST_CASE("3D graph collapsing: many wires don't make a tower of it", "[graph3d]")
{
    constexpr int kWires = 20;
    test::NodeScene scene;
    const std::string id = AddWiredAndCollapsed(scene, kWires);
    OpenShow show(scene);
    PaneIn3D pane(show);

    const graphview::Node& shown = pane.Find(id);
    CHECK(shown.half.y * 2.f <= 180.f); // one with no wires is 76

    std::vector<graphview::Vec3> pins;
    for (int row = 0; row < static_cast<int>(shown.rows.size()); ++row)
    {
        if (shown.rows[static_cast<std::size_t>(row)].isWired)
            pins.push_back(InputPin(shown, row));
    }
    REQUIRE(pins.size() == kWires);
    for (std::size_t i = 0; i < pins.size(); ++i)
    {
        for (std::size_t j = 0; j < i; ++j)
        {
            const bool isApart = std::abs(pins[i].x - pins[j].x) > 2.f * graphview::kPinHalf ||
                                 std::abs(pins[i].y - pins[j].y) > 2.f * graphview::kPinHalf;
            CHECK(isApart); // none lies on another
        }
    }

    // Each can still be taken hold of: pulled off onto nothing, its wire comes out.
    const std::string lfo = show.scene.Graph().wires.front().fromNode;
    pane.Drag(pane.OnPin(id, "set:flow"), {pane.origin.x + 5.f, pane.origin.y + 700.f});
    CHECK(show.document.Get().scenes[0].graph.wires.size() == kWires - 1);
}

TEST_CASE("3D graph collapsing: a few wires stand as far apart as ever", "[graph3d]")
{
    test::NodeScene scene;
    const std::string id = AddWiredAndCollapsed(scene, 3);
    OpenShow show(scene);
    PaneIn3D pane(show);

    const graphview::Node& node = pane.Find(id);
    const float first = InputPin(node, PaneIn3D::RowOf(node, "set:flow")).y;
    const float second = InputPin(node, PaneIn3D::RowOf(node, "set:burst")).y;
    CHECK(first - second == Catch::Approx(17.f));
}

TEST_CASE("3D graph collapsing: a preset that's folded up has no buttons under it", "[graph3d]")
{
    test::NodeScene scene;
    const std::string id = AddAside(scene, NodeType::MilkdropPreset);
    scene.Node(id).expanded = GENERATE(true, false);
    scene.Node(scene.Add(NodeType::Lfo)).x = 2400.f; // so it's seen from far, where the bar is
    OpenShow show(scene);
    PaneIn3D pane(show);
    pane.selected = graphview::NodeName{.node = id};
    pane.Frames(3);
    REQUIRE(pane.ScaleOf(pane.Find(id)) < 0.6f);

    CHECK(WindowShows("in-reach") == NodeIn(show, id).expanded);
}

TEST_CASE("3D graph collapsing: opening a node moves nothing under it", "[graph3d]")
{
    test::NodeScene scene;
    const std::string upper = AddAside(scene, NodeType::Particles);
    const std::string lower = scene.Add(NodeType::Opacity);
    scene.Node(lower).x = 420.f;
    scene.Node(lower).y = 40.f;
    scene.Node(upper).expanded = false;
    OpenShow show(scene);
    PaneIn3D pane(show);
    const graphview::Vec3 was = pane.Find(lower).centre;
    CHECK(was.z == 0.f);

    pane.Click(OnMark(pane, upper));

    // As on the 2D graph, both stay where they are. The later one now lies on top, lifted forward.
    CHECK(NodeIn(show, lower).y == 40.f);
    CHECK(pane.Find(lower).centre.y == was.y);
    CHECK(pane.Find(lower).centre.z > 0.f);
}

TEST_CASE("3D graph collapsing: a long name stops short of the mark", "[graph3d]")
{
    test::NodeScene scene;
    const std::string id = AddAside(scene, NodeType::VideoSource);
    model::ParamsOf<model::VideoSourceParams>(scene.Node(id)).source.name =
        "A video with a name that is far too long for any block to show";
    OpenShow show(scene);
    PaneIn3D pane(show);

    const graphview::Node& node = pane.Find(id);
    const graphview::FaceWords title = TitleOn(node);
    CHECK(title.left + graphview::WidthOf(title.text, title.size) <= CollapseMarkBox(node).left);
}

TEST_CASE("3D graph: every node with several outputs names each beside its pin", "[graph3d]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    test::NodeScene scene;
    const std::string id = AddAside(scene, type);
    const auto outputs = model::Outputs(scene.Node(id));
    if (outputs.size() < 2)
        return;

    OpenShow show(scene);
    PaneIn3D pane(show);
    const graphview::Node& node = pane.Find(id);
    const auto words = WordsOn(pane.artist.graph, node);
    CAPTURE(model::Def(type).jsonName);

    for (const model::OutputDef& output : outputs)
    {
        const int row = PaneIn3D::RowOf(node, app::OutputPinId(output));
        const std::string name = graphview::PlainLetters(app::OutputLabel(output.name));
        const auto written = std::ranges::find(words, name, &graphview::FaceWords::text);
        REQUIRE(written != words.end());
        CHECK(std::abs(written->line - OutputPin(node, row).y) < 10.f);
        CHECK(written->left > 0.f); // at the right, by the pin
    }
}
