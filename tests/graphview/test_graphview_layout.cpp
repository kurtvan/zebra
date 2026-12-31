// Real scenes laid out for the 3D graph (graphview/LayOut.hpp): every row and pin in its block, and
// every wire on its pins, for every node type and every example show.

#include "nodes/NodeTestKit.hpp"

#include "app/ReadSceneBlocks.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/Route.hpp"
#include "graphview/checks.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <filesystem>

using namespace gv::graphview;
using Catch::Approx;
using gv::model::NodeType;
using gv::test::NodeScene;

namespace {

auto Read(NodeScene& scene, const gv::app::BlockScreens& screens = {}) -> SceneBlocks
{
    gv::test::FakeNodeContext context(scene);
    context.signals = gv::model::EvaluateSignals(scene.Graph(), {.seconds = 0.3});
    return gv::app::ReadSceneBlocks(context, screens);
}

auto NodeCalled(const Level& level, const std::string& id) -> const Node&
{
    const auto found = std::ranges::find(level.nodes, id, &Node::id);
    INFO(id);
    REQUIRE(found != level.nodes.end());
    return *found;
}

auto RowCalled(const Node& node, const std::string& id) -> const Row&
{
    const auto found = std::ranges::find(node.rows, id, &Row::id);
    INFO(id);
    REQUIRE(found != node.rows.end());
    return *found;
}

/// Every wire read is there, from the pin with its id to the other, and its lines end on both.
void CheckWires(const Graph& graph, const PlacedLevel& placed, const BlockLevel& read)
{
    const View view;
    const SeenLevel seen = SeeLevel(graph, placed, view);
    std::vector<Rect> covers;
    for (int node = 0; node < static_cast<int>(seen.level.nodes.size()); ++node)
        covers.push_back(CoverOf(seen, node));

    REQUIRE(seen.level.wires.size() == read.wires.size());
    for (std::size_t i = 0; i < read.wires.size(); ++i)
    {
        const Wire& wire = seen.level.wires[i];
        const Node& from = seen.level.nodes[static_cast<std::size_t>(wire.from)];
        const Node& to = seen.level.nodes[static_cast<std::size_t>(wire.to)];
        const BlockWire& was = read.wires[i];
        CHECK(from.id == (was.from.block.empty() ? kInputsNode : was.from.block));
        CHECK(to.id == (was.to.block.empty() ? kOutputsNode : was.to.block));
        CHECK(to.rows[static_cast<std::size_t>(wire.toRow)].id == was.to.pin);
        CHECK((wire.fromRow < 0
                   ? from.outputId
                   : from.rows[static_cast<std::size_t>(wire.fromRow)].id) == was.from.pin);
        CHECK(wire.isBroken == was.isBroken);

        const WireEnds ends = EndsOf(seen, wire, covers);
        const Way way = RouteWires({ends}, covers).front();
        const std::vector<Pin> outputs = PinsOf(seen.level, wire.from);
        const std::vector<Pin> inputs = PinsOf(seen.level, wire.to);
        CHECK(std::ranges::count(outputs, Pin{wire.from, wire.fromRow, false}) == 1);
        CHECK(std::ranges::count(inputs, Pin{wire.to, wire.toRow, true}) == 1);
        const Vec3 start = EndOf(seen, {wire.from, wire.fromRow, false});
        const Vec3 end = EndOf(seen, {wire.to, wire.toRow, true});
        CHECK((way.front().x == start.x && way.front().y == start.y));
        CHECK((way.back().x == end.x && way.back().y == end.y));
    }
}

/// Lays out what's read of a scene, and checks all of it.
auto CheckedLayout(const SceneBlocks& read) -> Graph
{
    const Graph graph = LayOut(read);
    REQUIRE(graph.levels.size() == read.levels.size());
    for (std::size_t i = 0; i < read.levels.size(); ++i)
    {
        const Level& level = graph.levels[i];
        for (const Block& block : read.levels[i].blocks)
        {
            const Node& node = NodeCalled(level, block.id);
            CHECK(node.centre.x - node.half.x == Approx(block.x * kUnitsPerCanvasPoint));
            CHECK(node.centre.y + node.half.y == Approx(-block.y * kUnitsPerCanvasPoint));
        }
        for (int node = 0; node < static_cast<int>(level.nodes.size()); ++node)
        {
            CheckFace(graph, level.nodes[static_cast<std::size_t>(node)]);
            CheckPins(level, node);
        }

        PlacedLevel placed{.level = static_cast<int>(i)};
        placed.nodes.resize(level.nodes.size());
        CheckWires(graph, placed, read.levels[i]);
    }
    return graph;
}

/// A block with one row, laid out.
auto LayOutRow(BlockRow row) -> Graph
{
    return LayOut({{{.blocks = {{.id = "node", .title = "Node", .rows = {std::move(row)}}}}}});
}

/// Whether there's some room between any two nodes of a level.
void CheckApart(const Graph& graph)
{
    constexpr float kRoom = 10.0f;
    for (const Level& level : graph.levels)
    {
        for (const Node& node : level.nodes)
        {
            const auto isOver = [&](const Node& other) {
                const Vec3 off = other.centre - node.centre;
                const Vec3 reach = other.half + node.half;
                return other.id > node.id && std::abs(off.x) < reach.x + kRoom &&
                       std::abs(off.y) < reach.y + kRoom;
            };
            const auto over = std::ranges::find_if(level.nodes, isOver);
            CHECK((over == level.nodes.end() ? "" : node.id + " on " + over->id) == "");
        }
    }
}

/// Whether every node of a level is in the window, looked at as a whole.
void CheckFits(const Graph& graph, int level)
{
    View view;
    view.SetShape(1.6f);
    view.Jump(LookAtLevel(graph, view, level));
    REQUIRE(std::isfinite(view.Now().distance));
    REQUIRE(view.Now().distance > 0.0f);

    const Mat4 frame = SettledFrame(graph, level);
    for (const Node& node : graph.levels[static_cast<std::size_t>(level)].nodes)
    {
        const Vec3 low = view.InWindow(PointAt(frame, node.centre - node.half));
        const Vec3 high = view.InWindow(PointAt(frame, node.centre + node.half));
        INFO(node.title);
        CHECK(std::max(std::abs(low.x), std::abs(high.x)) <= 1.0f);
        CHECK(std::max(std::abs(low.y), std::abs(high.y)) <= 1.0f);
    }
}

} // namespace

TEST_CASE("3D graph: every node type is laid out, plain, wired up and collapsed", "[graphview]")
{
    for (const gv::model::NodeDef& def : gv::model::NodeDefs())
    {
        INFO(def.displayName);
        NodeScene scene;
        const std::string id = def.type == NodeType::Viewport ? "viewport" : scene.Add(def.type);
        scene.Node(id).x = 700.0f;
        scene.Node(id).y = 300.0f;
        CheckedLayout(Read(scene));
        for (const float shape : {16.0f / 9.0f, 9.0f / 16.0f, 4.0f})
            CheckedLayout(Read(scene, {.areOn = true, .pictureShape = shape}));

        const std::string lfo = scene.Add(NodeType::Lfo);
        const int settings = static_cast<int>(gv::model::ParamsFor(scene.Node(id)).size());
        for (int param = 0; param < settings; ++param)
            gv::model::Connect(scene.Graph(), lfo, id,
                               gv::model::ParamInput(scene.Node(id), param));
        CheckedLayout(Read(scene));
        CheckedLayout(Read(scene, {.areOn = true}));

        scene.Node(id).expanded = false;
        const Graph collapsed = CheckedLayout(Read(scene));
        const Node& node = NodeCalled(collapsed.levels[0], id);
        CHECK(WordsOn(collapsed, node).size() == 2); // its title, and the mark that opens it
        CHECK(SliderUnder(node, {0.0f, 0.0f, node.half.z}).row == -1);
    }
}

TEST_CASE("3D graph: every scene of the example shows is laid out", "[graphview]")
{
    int scenes = 0;
    for (const auto& file : std::filesystem::recursive_directory_iterator(GV_EXAMPLES_DIR))
    {
        if (file.path().extension() != ".json")
            continue;

        const auto show = gv::model::LoadPerformance(file.path());
        REQUIRE(show.ok);
        for (const gv::model::Scene& each : show.performance.scenes)
        {
            INFO(file.path() << " " << each.name);
            NodeScene scene;
            scene.performance.scenes = {each};
            CheckedLayout(Read(scene));
            ++scenes;
        }
    }
    CHECK(scenes > 10);
}

TEST_CASE("3D graph: no block lies on another in the example shows, previews and all",
          "[graphview]")
{
    for (const auto& file : std::filesystem::recursive_directory_iterator(GV_EXAMPLES_DIR))
    {
        if (file.path().extension() != ".json")
            continue;

        const auto show = gv::model::LoadPerformance(file.path());
        REQUIRE(show.ok);
        for (const gv::model::Scene& each : show.performance.scenes)
        {
            INFO(file.path() << " " << each.name);
            NodeScene scene;
            scene.performance.scenes = {each};
            for (const float shape : {16.0f / 9.0f, 1.6f, 1.0f, 9.0f / 16.0f})
            {
                CAPTURE(shape);
                CheckApart(CheckedLayout(Read(scene, {.areOn = true, .pictureShape = shape})));
            }
        }
    }
}

TEST_CASE("3D graph: one output is at the title, and several have a row each", "[graphview]")
{
    const auto output = [](const char* name) {
        return BlockRow{.kind = BlockRow::Kind::Output,
                        .id = name,
                        .name = name,
                        .pin = BlockPin{name, Carries::Number}};
    };
    const Graph one = LayOutRow(output("X"));
    CHECK(one.levels[0].nodes[0].rows.empty());
    CHECK(NameOf(one.levels[0], {0, -1, false}) == "X");

    const SceneBlocks read{{{.blocks = {{.id = "position", .rows = {output("X"), output("Y")}}}}}};
    const Graph two = CheckedLayout(read);
    const Level& level = two.levels[0];
    CHECK_FALSE(level.nodes[0].output);
    REQUIRE(PinsOf(level, 0).size() == 2);
    CHECK(NameOf(level, PinsOf(level, 0)[1]) == "Y");
}

TEST_CASE("3D graph: rows beside each other share a line", "[graphview]")
{
    BlockRow count{.kind = BlockRow::Kind::Slider, .id = "count", .setting = BlockSetting{}};
    count.setting->number = "10.0";
    BlockRow unit{.kind = BlockRow::Kind::Choice,
                  .id = "unit",
                  .isBesideLast = true,
                  .setting = BlockSetting{.number = "seconds"}};
    const Graph graph = CheckedLayout({{{.blocks = {{.id = "node", .rows = {count, unit}}}}}});
    const Node& node = graph.levels[0].nodes[0];
    CHECK(node.rows[0].top == node.rows[1].top);
    CHECK(node.rows[0].right < node.rows[1].left);

    // Two pins can't share one, so then they're under each other.
    unit.pin = count.pin = BlockPin{"count"};
    unit.pin->id = "unit";
    CheckedLayout({{{.blocks = {{.id = "node", .rows = {count, unit}}}}}});
}

TEST_CASE("3D graph: a wire's number shows as an amount, or in place of the setting", "[graphview]")
{
    BlockRow row{.kind = BlockRow::Kind::Slider,
                 .id = "rate",
                 .name = "Rate",
                 .pin = BlockPin{"rate", Carries::Number, 1},
                 .setting = BlockSetting{.value = 0.2,
                                         .number = "0.20 Hz",
                                         .now = 0.7,
                                         .nowNumber = "0.70 Hz",
                                         .amount = 0.5f}};
    const Graph moved = LayOutRow(row);
    CHECK(moved.levels[0].nodes[0].rows[0].hasAmount);
    CHECK(CanSlide(moved.levels[0].nodes[0].rows[0]));
    CHECK(moved.settings[0].isMoved);
    CHECK(moved.settings[0].value == Approx(0.2f));
    CHECK(moved.settings[0].now == Approx(0.7f));
    CHECK(moved.settings[0].number == "0.20 Hz");

    row.setting->amount.reset();
    const Graph replaced = LayOutRow(row);
    CHECK_FALSE(replaced.levels[0].nodes[0].rows[0].hasAmount);
    CHECK_FALSE(replaced.settings[0].isMoved);
    CHECK(replaced.settings[0].value == Approx(0.7f));
    CHECK(replaced.settings[0].number == "0.70 Hz");
    CHECK_FALSE(CanSlide(replaced.levels[0].nodes[0].rows[0])); // today's shows a number there

    // A checkbox and a choice show what the wire makes of them.
    row.kind = BlockRow::Kind::Checkbox;
    CHECK(LayOutRow(row).levels[0].nodes[0].rows[0].isOn);
    row.kind = BlockRow::Kind::Choice;
    CHECK(LayOutRow(row).levels[0].nodes[0].rows[0].value == "0.70 Hz");
}

TEST_CASE("3D graph: a wire into a setting its node has lost is broken", "[graphview]")
{
    NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string contrast = scene.Add(
        NodeType::Contrast, [](gv::model::Node& node) { node.depths["contrast"] = 0.5f; });
    const std::string inner = scene.Add(NodeType::Lfo);
    gv::model::Connect(scene.Graph(), inner, contrast, 1);
    const std::string group = gv::model::GroupNodes(scene.Graph(), {contrast});
    REQUIRE_FALSE(group.empty());
    auto& ports = gv::model::ParamsOf<gv::model::GroupParams>(scene.Node(group));
    REQUIRE(ports.settings.size() == 1);
    CHECK_FALSE(CheckedLayout(Read(scene)).levels[0].wires[0].isBroken);

    ports.settings[0].param = "gone";
    scene.Graph().wires.clear();
    const int input = gv::model::ParamInput(scene.Node(group), 0);
    REQUIRE(gv::model::Connect(scene.Graph(), lfo, group, input));

    const Graph graph = CheckedLayout(Read(scene));
    REQUIRE(graph.levels[0].wires.size() == 1);
    const Wire& wire = graph.levels[0].wires[0];
    CHECK(wire.isBroken);
    const Node& to = graph.levels[0].nodes[static_cast<std::size_t>(wire.to)];
    CHECK(to.rows[static_cast<std::size_t>(wire.toRow)].kind == Row::Kind::Warning);

    // Its line has gaps, but still starts and ends on its pins.
    const std::vector<Piece> whole{{{0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}}};
    const std::vector<Piece> dashes = DashesOf(whole);
    REQUIRE(dashes.size() > 2);
    CHECK(dashes.front().from == whole.front().from);
    CHECK(dashes[0].to.x < dashes[1].from.x);
}

TEST_CASE("3D graph: names and notes of any length are laid out", "[graphview]")
{
    const std::string longName(200, 'w');
    const BlockSetting setting{.number = longName};
    const std::vector<BlockRow> rows{
        {.kind = BlockRow::Kind::Slider, .id = "a", .name = longName, .setting = setting},
        {.kind = BlockRow::Kind::Choice, .id = "b", .name = longName, .setting = setting},
        {.kind = BlockRow::Kind::Checkbox, .id = "c", .name = longName, .setting = setting},
        {.kind = BlockRow::Kind::Heading, .id = "d", .name = longName, .text = longName},
        {.kind = BlockRow::Kind::Text, .id = "e", .text = "Two words " + longName + longName},
    };
    const Graph graph = CheckedLayout(
        {{{.blocks = {{.id = "node", .title = longName, .rows = rows},
                      {.id = "group", .title = longName, .x = 400.0f, .inside = 1, .rows = rows}}},
          {.path = {"group"}, .name = longName, .parent = 0}}});
    CHECK(graph.levels[0].nodes[0].rows[4].lines.size() > 1);
}

TEST_CASE("3D graph: the view fits scenes and groups of any size", "[graphview]")
{
    const auto at = [](const char* id, float x, float y, int inside = -1) {
        return Block{.id = id, .title = id, .x = x, .y = y, .inside = inside};
    };
    const Graph graph =
        CheckedLayout({{{.blocks = {at("far", -9000.0f, 7000.0f), at("outer", 0.0f, 0.0f, 1)}},
                        {.path = {"outer"},
                         .parent = 0,
                         .blocks = {at("inner", 0.0f, 0.0f, 2), at("far", 20000.0f, -300.0f)}},
                        {.path = {"outer", "inner"},
                         .parent = 1,
                         .blocks = {at("one", 900.0f, 900.0f), at("far", 900.0f, 9000.0f)}}}});
    for (const int level : {0, 1, 2})
        CheckFits(graph, level);

    // And none of a group's inside comes out past its face.
    const Level& inside = graph.levels[1];
    const Node& group = graph.levels[0].nodes[1];
    const float scale = ScaleOf(SettledFrame(graph, 1));
    CHECK(inside.width * scale <= group.half.x * 2.0f);
    CHECK(inside.height * scale <= group.half.y * 2.0f);
}

TEST_CASE("3D graph: a scene with no nodes, and an empty group", "[graphview]")
{
    CheckFits(LayOut({}), 0);
    CheckFits(LayOut({{BlockLevel{}}}), 0);
    const Graph graph =
        LayOut({{{.blocks = {{.id = "group", .inside = 1}}}, {.path = {"group"}, .parent = 0}}});
    CHECK(graph.levels[1].nodes.empty());
    CheckFits(graph, 0);
    CheckFits(graph, 1);
}

TEST_CASE("3D graph: what crosses a group's edge comes from and goes to nodes there", "[graphview]")
{
    NodeScene scene;
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string contrast = scene.Add(NodeType::Contrast);
    const std::string lfo = scene.Add(NodeType::Lfo);
    gv::model::Connect(scene.Graph(), video, contrast, 0);
    gv::model::Connect(scene.Graph(), contrast, "viewport", 0);
    gv::model::Connect(scene.Graph(), lfo, contrast, 1);
    const std::string inner = gv::model::GroupNodes(scene.Graph(), {contrast});
    const std::string outer = gv::model::GroupNodes(scene.Graph(), {inner});
    REQUIRE_FALSE(outer.empty());

    const Graph graph = CheckedLayout(Read(scene));
    REQUIRE(graph.levels.size() == 3);
    for (const std::size_t place : {1u, 2u})
    {
        const Level& level = graph.levels[place];
        CHECK(level.nodes.front().id == kInputsNode);
        CHECK(level.nodes.front().rows.size() == 2); // the picture and the slider
        CHECK(level.nodes.back().id == kOutputsNode);
        CHECK(level.nodes.front().centre.x < level.nodes[1].centre.x);
        CHECK(level.nodes.back().centre.x > level.nodes[1].centre.x);

        // The slider there is the group's own, not another like it.
        const Level& around = graph.levels[static_cast<std::size_t>(level.parent)];
        const Node& group = around.nodes[static_cast<std::size_t>(level.parentNode)];
        const Row& passedOn = level.nodes.front().rows[1];
        CHECK(passedOn.setting >= 0);
        CHECK(passedOn.setting == RowCalled(group, passedOn.id).setting);
    }
}

TEST_CASE("3D graph: a group's checkbox is one on its inside too", "[graphview]")
{
    const BlockRow ticked{.kind = BlockRow::Kind::Checkbox,
                          .id = "row",
                          .name = "Mirror",
                          .pin = BlockPin{.id = "pin", .carries = Carries::Number},
                          .setting = BlockSetting{.value = 1.0}};
    const Graph graph = CheckedLayout(
        {{{.blocks = {{.id = "group", .title = "Group", .inside = 1, .rows = {ticked}}}},
          {.path = {"group"},
           .parent = 0,
           .blocks = {{.id = "node", .title = "Node", .rows = {ticked}}},
           .wires = {{.from = {.pin = "pin"}, .to = {.block = "node", .pin = "pin"}}}}}});
    const Node& inputs = graph.levels[1].nodes.front();
    REQUIRE(inputs.id == kInputsNode);
    CHECK(inputs.rows[0].kind == Row::Kind::Checkbox);
    CHECK(inputs.rows[0].isOn);
}
