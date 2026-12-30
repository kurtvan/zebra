// A real scene as blocks for the 3D node graph (app/ReadSceneBlocks.hpp): held against what today's
// canvas draws for every node type, and against every example show.

#include "nodes/NodeTestKit.hpp"

#include "app/ReadSceneBlocks.hpp"
#include "model/Groups.hpp"
#include "model/PerformanceJson.hpp"

#include <algorithm>
#include <filesystem>
#include <set>

using namespace gv;
using graphview::Block;
using graphview::BlockLevel;
using graphview::BlockRow;
using graphview::SceneBlocks;
using model::NodeType;

namespace {

/// The scene as blocks, with every Number output where it is at 0.3 seconds.
auto Read(test::NodeScene& scene, const std::set<std::string>& openFolds = {}) -> SceneBlocks
{
    test::FakeNodeContext context(scene);
    context.openFolds = openFolds;
    context.signals = model::EvaluateSignals(scene.Graph(), {.seconds = 0.3});
    return app::ReadSceneBlocks(context);
}

auto BlockOf(const BlockLevel& level, const std::string& id) -> const Block&
{
    const Block* block = FindBlock(level, id);
    REQUIRE(block != nullptr);
    return *block;
}

auto RowOf(const Block& block, const std::string& id) -> const BlockRow&
{
    const BlockRow* row = FindRow(block, id);
    INFO(block.id << " " << id);
    REQUIRE(row != nullptr);
    return *row;
}

auto RowIds(const Block& block) -> std::vector<std::string>
{
    std::vector<std::string> ids;
    for (const BlockRow& row : block.rows)
        ids.push_back(row.id);
    return ids;
}

/// Every row's id is its own, and every wire has its two pins.
void CheckHoldsTogether(const BlockLevel& level)
{
    for (const Block& block : level.blocks)
    {
        const auto ids = RowIds(block);
        INFO(block.id);
        CHECK(std::set(ids.begin(), ids.end()).size() == ids.size());
    }

    for (const graphview::BlockWire& wire : level.wires)
    {
        for (const graphview::BlockWireEnd& end : {wire.from, wire.to})
        {
            const BlockRow& row = RowOf(BlockOf(level, end.block), end.pin);
            REQUIRE(row.pin);
            CHECK(row.pin->carries == wire.carries);
            CHECK(row.pin->wires > 0);
        }
    }
}

/// `context`: what today's canvas drew the node with.
void CheckPinsAgainstCanvas(const Block& block, const test::FakeNodeContext& context)
{
    const auto isIn = [](auto& row) { return row.pin && row.kind != BlockRow::Kind::Output; };
    CHECK(std::ranges::count_if(block.rows, isIn) ==
          std::ssize(context.inputRows) + std::ssize(context.paramPins));
    for (const app::InputSpec& spec : context.inputRows)
    {
        const std::string texture = spec.texture.empty() ? "" : ":" + spec.texture;
        CHECK(RowOf(block, "in:" + std::to_string(spec.input) + texture).name == spec.label);
    }
    CHECK(std::ranges::count(block.rows, BlockRow::Kind::Heading, &BlockRow::kind) ==
          static_cast<long>(context.closedFoldRows.size()));
    for (const app::InputSpec& spec : context.paramPins)
        CHECK(std::ranges::count(block.rows, spec.label, &BlockRow::name) >= 1);
}

/// Holds `block` against what today's canvas draws for its node: the same pins, and every word and
/// number of its settings.
void CheckAgainstCanvas(test::NodeScene& scene, const Block& block)
{
    test::HeadlessUi ui;
    test::FakeNodeContext context(scene);
    context.signals = model::EvaluateSignals(scene.Graph(), {.seconds = 0.3});
    const std::string drawn = ui.TextOf(context, block.id);
    const auto isDrawn = [&](const std::string& text) {
        INFO(block.type << " says: " << text << "\ncanvas: " << drawn);
        CHECK(drawn.find(text) != std::string::npos);
    };

    CheckPinsAgainstCanvas(block, context);
    for (const BlockRow& row : block.rows)
    {
        CHECK_FALSE(row.text.starts_with("##")); // a control BlockRows.cpp has no words for
        const bool isWiresNumber =
            row.setting && row.pin && row.pin->wires > 0 && !row.setting->amount;

        if (row.kind == BlockRow::Kind::Slider && !isWiresNumber)
            isDrawn(row.setting->text);
        if (row.kind == BlockRow::Kind::Choice)
            isDrawn(row.setting->number);
        if (row.kind == BlockRow::Kind::Checkbox)
            isDrawn(row.name);
        if (row.setting && row.setting->now)
            isDrawn((isWiresNumber && row.kind == BlockRow::Kind::Slider ? "" : "now ") +
                    row.setting->nowNumber);
    }
}

} // namespace

TEST_CASE("scene blocks: every node type shows what today's canvas does", "[scene-blocks]")
{
    for (const model::NodeDef& def : model::NodeDefs())
    {
        INFO(def.displayName);
        test::NodeScene scene;
        const std::string id = def.type == NodeType::Viewport ? "viewport" : scene.Add(def.type);
        scene.Node(id).x = 30.f;
        const SceneBlocks alone = Read(scene);
        const Block& block = BlockOf(alone.levels[0], id);

        CHECK(block.type == def.jsonName);
        CHECK_FALSE(block.title.empty());
        CHECK(block.x == 30.f);
        CHECK(std::ranges::count(block.rows, BlockRow::Kind::Output, &BlockRow::kind) ==
              static_cast<long>(model::Outputs(scene.Node(id)).size()));
        CheckAgainstCanvas(scene, block);

        // Ids are unique too among notes that don't show now, like "File not found."
        test::FakeNodeContext context(scene);
        std::set<std::string> ids;
        for (const app::Control& control : app::NodeControls(scene.Node(id), context))
        {
            const bool hasOwnId = control.param < 0 && control.kind != app::Control::Kind::Inputs;
            CHECK((!hasOwnId || ids.insert(control.id).second));
        }

        // Again with a wire into every setting: hidden and folded ones show too.
        const std::string lfo = scene.Add(NodeType::Lfo);
        const int settings = static_cast<int>(model::ParamsFor(scene.Node(id)).size());
        for (int param = 0; param < settings; ++param)
            model::Connect(scene.Graph(), lfo, id, model::ParamInput(scene.Node(id), param));

        const SceneBlocks wired = Read(scene);
        CHECK(wired.levels[0].wires.size() == static_cast<size_t>(settings));
        CheckHoldsTogether(wired.levels[0]);
        CheckAgainstCanvas(scene, BlockOf(wired.levels[0], id));
    }
}

TEST_CASE("scene blocks: nothing in the example shows is lost", "[scene-blocks]")
{
    int scenes = 0;
    for (const auto& file : std::filesystem::recursive_directory_iterator(GV_EXAMPLES_DIR))
    {
        if (file.path().extension() != ".json")
            continue;

        const auto show = model::LoadPerformance(file.path());
        INFO(file.path());
        REQUIRE(show.ok);

        for (const model::Scene& each : show.performance.scenes)
        {
            test::NodeScene scene;
            scene.performance = show.performance;
            scene.performance.scenes = {each};
            const SceneBlocks blocks = Read(scene);

            INFO(each.name);
            CHECK(blocks.levels[0].blocks.size() == each.graph.nodes.size());
            CHECK(blocks.levels[0].wires.size() == each.graph.wires.size());
            CheckHoldsTogether(blocks.levels[0]);
            ++scenes;
        }
    }
    CHECK(scenes > 10);
}

TEST_CASE("scene blocks: a setting says how it runs and what its wire does", "[scene-blocks]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string contrast =
        scene.Add(NodeType::Contrast, [](model::Node& node) { node.depths["contrast"] = -0.5f; });
    const auto readSetting = [&] {
        return *RowOf(BlockOf(Read(scene).levels[0], contrast), "set:contrast").setting;
    };

    const model::ParamDef& def = model::ParamsFor(scene.Node(contrast))[0];
    const auto alone = readSetting();
    CHECK(alone.value == def.get(scene.Node(contrast), def));
    CHECK(alone.high == def.high);
    CHECK(alone.isLogarithmic);
    CHECK_FALSE(alone.isWhole);
    CHECK(alone.smallest == model::SliderFloor(def, static_cast<float>(alone.value)));
    CHECK_FALSE(alone.now);
    CHECK_FALSE(alone.amount);

    model::Connect(scene.Graph(), lfo, contrast, 1);
    const float signal = model::EvaluateSignals(scene.Graph(), {.seconds = 0.3}).at(lfo);
    const auto wired = readSetting();
    CHECK(wired.value == alone.value);
    CHECK(wired.now == model::Modulate(scene.Node(contrast), 0, signal));
    CHECK(wired.now != wired.value);
    CHECK(wired.amount == -0.5f);

    // Its name is told from its number, and its unit stays with it.
    const std::string envelope = scene.Add(NodeType::Envelope);
    const SceneBlocks blocks = Read(scene);
    const auto& attack = *RowOf(BlockOf(blocks.levels[0], envelope), "set:attack").setting;
    CHECK(attack.text == "attack " + attack.number);
    CHECK(attack.number.ends_with(" s"));
}

TEST_CASE("scene blocks: folded and hidden settings", "[scene-blocks]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const auto readCamera = [&](const std::set<std::string>& open = {}) {
        return BlockOf(Read(scene, open).levels[0], camera);
    };

    const model::SettingFold& fold = model::Def(NodeType::Camera).folds[0];
    const std::string heading = std::string("fold:") + fold.heading;
    const std::string folded = std::string("set:") + fold.settings[0];

    const Block closed = readCamera();
    CHECK_FALSE(RowOf(closed, heading).isOpen);
    CHECK(FindRow(closed, folded) == nullptr);

    const Block open = readCamera({camera + ":" + fold.heading});
    CHECK(RowOf(open, heading).isOpen);
    CHECK(FindRow(open, folded) != nullptr);

    // One that does nothing until a wire goes into one of its node's inputs.
    const auto params = model::ParamsFor(scene.Node(camera));
    const auto waits = [](const model::ParamDef& def) { return def.shownWithInput.has_value(); };
    const auto waiting = std::ranges::find_if(params, waits);
    REQUIRE(waiting != params.end());
    const std::string hidden = std::string("set:") + waiting->name;
    CHECK(FindRow(closed, hidden) == nullptr);

    model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, *waiting->shownWithInput);
    CHECK(FindRow(readCamera(), hidden) != nullptr);
}

TEST_CASE("scene blocks: ids stay when something else is edited", "[scene-blocks]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string contrast = scene.Add(NodeType::Contrast);
    const std::string opacity = scene.Add(NodeType::Opacity);
    model::Connect(graph, contrast, opacity, 0);
    model::Connect(graph, opacity, "viewport", 0);
    model::Connect(graph, scene.Add(NodeType::Lfo), contrast, 1);

    // The LFO's wire goes into the slider the group has for the contrast inside.
    const std::string group = model::GroupNodes(graph, {contrast, opacity});
    const BlockLevel before = Read(scene).levels[0];
    REQUIRE(FindRow(BlockOf(before, group), "set:contrast-1.contrast") != nullptr);

    // Another node first in the graph, another slider first on the group, and a wire less.
    const std::string added = scene.Add(NodeType::Switcher);
    std::ranges::rotate(graph.nodes, graph.nodes.end() - 1);
    REQUIRE(model::ShowSetting(scene.Node(group), opacity, "opacity"));
    auto& settings = model::ParamsOf<model::GroupParams>(scene.Node(group)).settings;
    std::ranges::rotate(settings, settings.end() - 1);
    REQUIRE(model::Disconnect(graph, "viewport", 0));

    const BlockLevel after = Read(scene).levels[0];
    CHECK(after.blocks.front().id == added);
    for (const Block& block : before.blocks)
    {
        for (const std::string& id : RowIds(block))
            CHECK(FindRow(BlockOf(after, block.id), id) != nullptr);
    }
    for (const graphview::BlockWire& wire : before.wires)
    {
        const bool isTheOneTaken = wire.to.block == "viewport";
        CHECK(std::ranges::count(after.wires, wire) == (isTheOneTaken ? 0 : 1));
    }
}
