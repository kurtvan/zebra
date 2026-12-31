// Folding in the 3D graph (NodeDef::folds): a click on a heading opens and closes it, as in the 2D
// graph, so it's no change to the show. A wire dropped on a closed one opens it.

#include "app/BlockRows.hpp"
#include "app/LevelEditor.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/graph3d_bench.hpp"
#include "graphview/FaceWords.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_range.hpp>

#include <set>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

/// A node of `type`, clear of the Viewport, and an LFO beside it.
struct OneNode {
    test::NodeScene scene{};
    std::string node;
    std::string lfo;

    explicit OneNode(NodeType type)
        : node(scene.Add(type))
        , lfo(scene.Add(NodeType::Lfo))
    {
        scene.Node(node).x = 420.f;
        scene.Node(lfo).x = -300.f;
    }

    void Wire(const std::string& setting)
    {
        const model::Node& to = scene.Node(node);
        const int input = model::ParamInput(to, model::ParamIndex(to, setting));
        REQUIRE(model::Connect(scene.Graph(), lfo, node, input));
    }
};

/// Headings are under the picture, once what waits there has been opened.
void ShowRest(OpenShow& show, const std::string& node)
{
    show.context.openFolds.insert(node + ":more");
}

/// On the words of a heading.
auto OnHeading(const PaneIn3D& pane, const std::string& node, const std::string& heading) -> ImVec2
{
    const graphview::Node& on = pane.Find(node);
    const int row = PaneIn3D::RowOf(on, "fold:" + heading);
    const float middle = (on.rows[static_cast<std::size_t>(row)].left +
                          on.rows[static_cast<std::size_t>(row)].right) *
                         0.5f;
    return pane.On(on, {middle, graphview::RowTop(on, row) - 8.f, on.half.z});
}

auto HasRow(const PaneIn3D& pane, const std::string& node, const std::string& row) -> bool
{
    return std::ranges::count(pane.Find(node).rows, row, &graphview::Row::id) == 1;
}

/// The words written on a node.
auto WordsOf(const PaneIn3D& pane, const std::string& node) -> std::set<std::string>
{
    std::set<std::string> words;
    for (const graphview::FaceWords& each : WordsOn(pane.artist.graph, pane.Find(node)))
        words.insert(each.text);
    return words;
}

/// The row ids of `node`'s block, with these headings open.
auto RowsRead(OpenShow& show, const std::string& node) -> std::set<std::string>
{
    const graphview::SceneBlocks scene = app::ReadSceneBlocks(show.context);
    std::set<std::string> ids;
    for (const graphview::BlockRow& row : FindBlock(scene.levels.front(), node)->rows)
        ids.insert(row.id);
    return ids;
}

/// Every setting of `node` that a heading has, as "node id:heading" and its row.
struct Folded {
    std::string heading, row;
};

auto FoldedOn(const model::Node& node) -> std::vector<Folded>
{
    std::vector<Folded> folded;
    for (const model::SettingFold& fold : model::Def(node.type).folds)
    {
        for (const char* setting : fold.settings)
        {
            const bool isParam = model::ParamIndex(node, setting) >= 0;
            const std::string row =
                isParam ? app::SettingPinId(setting) : "##" + std::string(setting);
            folded.push_back({fold.heading, row});
        }
    }
    return folded;
}

} // namespace

TEST_CASE("3D graph folding: a click opens a heading and closes it, and the show doesn't change",
          "[graph3d]")
{
    const NodeType type = GENERATE(NodeType::Camera, NodeType::Particles);
    OneNode one(type);
    OpenShow show(one.scene);
    ShowRest(show, one.node);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const int steps = show.Steps();

    for (const model::SettingFold& fold : model::Def(type).folds)
    {
        const std::string key = one.node + ":" + fold.heading;
        const std::size_t closed = pane.Find(one.node).rows.size();
        INFO(fold.heading);

        pane.Click(OnHeading(pane, one.node, fold.heading));
        CHECK(show.context.openFolds.contains(key)); // where the 2D graph keeps them
        CHECK(pane.Find(one.node).rows.size() > closed);

        pane.Frames(30); // else the next click is a double one
        pane.Click(OnHeading(pane, one.node, fold.heading));
        CHECK_FALSE(show.context.openFolds.contains(key));
        CHECK(pane.Find(one.node).rows.size() == closed);
        pane.Frames(30);
    }

    CHECK(show.File() == before);
    CHECK(show.Steps() == steps);
}

TEST_CASE("3D graph folding: dragging from a heading moves the node, and opens nothing",
          "[graph3d]")
{
    OneNode one(NodeType::Particles);
    OpenShow show(one.scene);
    ShowRest(show, one.node);
    PaneIn3D pane(show);
    const float x = show.scene.Node(one.node).x;

    const ImVec2 at = OnHeading(pane, one.node, "Wind and swirls");
    pane.Drag(at, {at.x + 60.f, at.y});

    CHECK(show.context.openFolds.size() == 1); // only ShowRest's
    CHECK(show.scene.Node(one.node).x > x);
}

TEST_CASE("3D graph folding: every setting is under its heading, on every type that folds",
          "[graph3d]")
{
    const int type = GENERATE(Catch::Generators::range(0, model::kNodeTypeCount));
    test::NodeScene scene;
    const std::string node = static_cast<NodeType>(type) == NodeType::Viewport
                                 ? "viewport"
                                 : scene.Add(static_cast<NodeType>(type));
    OpenShow show(scene);

    const std::set<std::string> closed = RowsRead(show, node);
    for (const Folded& folded : FoldedOn(scene.Node(node)))
    {
        CAPTURE(folded.heading, folded.row);
        CHECK_FALSE(closed.contains(folded.row));
        show.context.openFolds = {node + ":" + folded.heading};
        show.context.OpenColours(scene.Node(node)); // a part of one is under that

        const bool isHidden = [&] { // the shape's size, while it starts at a point
            const model::Node& of = scene.Node(node);
            const int param = model::ParamIndex(of, folded.row.substr(4));
            return param >= 0 && model::ParamsFor(of)[static_cast<size_t>(param)].visible &&
                   !model::ParamsFor(of)[static_cast<size_t>(param)].visible(of);
        }();
        CHECK(RowsRead(show, node).contains(folded.row) == !isHidden);
    }
}

TEST_CASE("3D graph folding: a wired setting shows under a closed heading", "[graph3d]")
{
    const NodeType type = GENERATE(NodeType::Camera, NodeType::Particles);
    OneNode one(type);
    const std::vector<Folded> folded = FoldedOn(one.scene.Node(one.node));
    for (const Folded& each : folded)
    {
        const model::Node& node = one.scene.Node(one.node);
        if (each.row.starts_with("set:") && model::ParamIndex(node, each.row.substr(4)) >= 0)
            one.Wire(each.row.substr(4));
    }
    OpenShow show(one.scene);
    PaneIn3D pane(show);

    for (const Folded& each : folded)
    {
        CAPTURE(each.row);
        if (each.row.starts_with("set:"))
            CHECK(HasRow(pane, one.node, each.row));
    }
}

TEST_CASE("3D graph folding: a closed heading counts what's changed, and keeps its name whole",
          "[graph3d]")
{
    OneNode one(NodeType::Camera);
    auto& params = model::ParamsOf<model::CameraParams>(one.scene.Node(one.node));
    params.red = params.green = params.blue = 0.5f; // one colour
    params.fog = 0.5f;
    OpenShow show(one.scene);
    ShowRest(show, one.node);
    PaneIn3D pane(show);

    CHECK(WordsOf(pane, one.node).contains("+ Background"));
    CHECK(WordsOf(pane, one.node).contains("2 changed"));

    one.scene.Node(one.node).params = model::Def(NodeType::Camera).defaults;
    auto& quality = model::ParamsOf<model::CameraParams>(one.scene.Node(one.node));
    quality.maxSteps = 500.f;
    OpenShow other(one.scene);
    ShowRest(other, one.node);
    PaneIn3D otherPane(other);
    CHECK(WordsOf(otherPane, one.node).contains("1 changed"));
}

TEST_CASE("3D graph folding: a wire let go on a closed heading opens it", "[graph3d]")
{
    OneNode one(NodeType::Particles);
    OpenShow show(one.scene);
    ShowRest(show, one.node);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const std::string key = one.node + ":Over their life";

    pane.Press(pane.OnPin(one.lfo));
    pane.MoveTo(OnHeading(pane, one.node, "Over their life"));
    pane.Frame();
    CHECK(pane.artist.wireWords == "Let go to open Over their life.");
    CHECK_FALSE(show.context.openFolds.contains(key));

    pane.LetGo();
    CHECK(show.context.openFolds.contains(key));
    CHECK(show.File() == before);
    CHECK(HasRow(pane, one.node, "set:fadeIn"));

    // On the open one it stays open.
    pane.Frames(30);
    pane.Press(pane.OnPin(one.lfo));
    pane.MoveTo(OnHeading(pane, one.node, "Over their life"));
    CHECK(pane.artist.wireWords.empty());
    pane.LetGo();
    CHECK(show.context.openFolds.contains(key));
}

TEST_CASE("3D graph folding: a picked up wire let go on a heading comes out, as in 2D", "[graph3d]")
{
    OneNode one(NodeType::Particles);
    one.Wire("flow");
    OpenShow show(one.scene);
    ShowRest(show, one.node);
    PaneIn3D pane(show);

    pane.Press(pane.OnPin(one.node, "set:flow"));
    pane.MoveTo(OnHeading(pane, one.node, "Wind and swirls"));
    CHECK(pane.artist.wireWords == "Let go to open Wind and swirls.");
    pane.LetGo();

    CHECK(show.context.openFolds.contains(one.node + ":Wind and swirls"));
    CHECK(show.document.Get().scenes[0].graph.wires.empty());
}

TEST_CASE("3D graph folding: in a group, headings are kept by the node's own id", "[graph3d]")
{
    // A second group with a node of the same id, which the flat graph knows by another.
    test::NodeScene scene;
    const std::string first = scene.Add(NodeType::Particles);
    const std::string group = model::GroupNodes(scene.Graph(), {first});
    REQUIRE(scene.Add(NodeType::Particles) == first);
    const std::string second = model::GroupNodes(scene.Graph(), {first});
    scene.Node(group).x = 420.f;
    scene.Node(second).x = -300.f;
    OpenShow show(scene);

    for (const std::string& inside : {group, second})
    {
        CAPTURE(inside);
        show.context.openFolds.clear();
        ShowRest(show, first);
        PaneIn3D pane(show);
        pane.OpenGroup(inside);
        pane.Click(OnHeading(pane, first, "Wind and swirls"));

        const std::set<std::string> opened{first + ":Wind and swirls", first + ":more"};
        CHECK(show.context.openFolds == opened);
        CHECK(HasRow(pane, first, "set:drag"));

        // Also for its controls, which are drawn from the flat graph.
        app::SceneNodes nodes(show.context);
        CHECK(nodes.With({{inside}, first}, [](const model::Node& node, app::NodeContext& context) {
            CHECK(context.IsFoldOpen(node, "Wind and swirls"));
        }));
    }
}

TEST_CASE("3D graph folding: new Particles' settings are no taller than a new Camera", "[graph3d]")
{
    OneNode particles(NodeType::Particles);
    const std::string camera = particles.scene.Add(NodeType::Camera);
    particles.scene.Node(camera).x = 900.f;
    OpenShow show(particles.scene);
    PaneIn3D pane(show);

    INFO(pane.Find(particles.node).half.y * 2.f << " and " << pane.Find(camera).half.y * 2.f);
    CHECK(pane.Find(particles.node).half.y <= pane.Find(camera).half.y);
}
