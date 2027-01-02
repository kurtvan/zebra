// A real scene as blocks for the 3D node graph (app/ReadSceneBlocks.hpp): held against what today's
// canvas draws for every node type, and against every example show.

#include "nodes/NodeTestKit.hpp"

#include "app/BlockRows.hpp"
#include "app/PaperLook.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "model/Groups.hpp"
#include "model/PerformanceJson.hpp"
#include "model/nodes/NodeColours.hpp"

#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <chrono>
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

/// Every row's id is its own, and every wire has its two pins: on blocks, or on the level's group.
void CheckHoldsTogether(const SceneBlocks& scene)
{
    for (const BlockLevel& level : scene.levels)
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
                const bool isOnEdge = end.block.empty();
                REQUIRE((!isOnEdge || level.parent >= 0));
                const Block& block = isOnEdge
                                         ? BlockOf(scene.levels[static_cast<size_t>(level.parent)],
                                                   level.path.back())
                                         : BlockOf(level, end.block);
                const BlockRow& row = RowOf(block, end.pin);
                REQUIRE(row.pin);
                CHECK(row.pin->carries == wire.carries);
                CHECK((isOnEdge || row.pin->wires > 0));
            }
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
    const auto isClosed = [](const BlockRow& row) {
        const bool opens =
            row.kind == BlockRow::Kind::Heading || row.kind == BlockRow::Kind::Colour;
        return opens && !row.isOpen;
    };
    CHECK(std::ranges::count_if(block.rows, isClosed) == std::ssize(context.closedFoldRows));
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

/// video -> contrast -> opacity -> viewport, with an LFO moving the contrast by half, and one in
/// the group with it moving the opacity. The contrast is in a group, in a group with the opacity.
struct Nested {
    Nested()
    {
        const std::string video = scene.Add(NodeType::VideoSource);
        scene.Add(NodeType::Contrast, [](model::Node& n) { n.depths["contrast"] = 0.5f; });
        scene.Add(NodeType::Opacity);
        const std::string innerLfo = scene.Add(NodeType::Lfo);
        const std::string lfo = scene.Add(NodeType::Lfo);
        auto& graph = scene.Graph();
        model::Connect(graph, video, "contrast-1", 0);
        model::Connect(graph, "contrast-1", "opacity-1", 0);
        model::Connect(graph, "opacity-1", "viewport", 0);
        model::Connect(graph, lfo, "contrast-1", 1);
        model::Connect(graph, innerLfo, "opacity-1", 1);

        inner = model::GroupNodes(graph, {"contrast-1"});
        outer = model::GroupNodes(graph, {inner, "opacity-1", innerLfo});
        REQUIRE_FALSE(outer.empty());

        // A new LFO takes the id of the one inside, which the engine then knows by another.
        REQUIRE(scene.Add(NodeType::Lfo, [](model::Node& node) {
            model::ParamsOf<model::LfoParams>(node).shape = model::LfoShape::Square;
        }) == innerLfo);
    }

    test::NodeScene scene;
    std::string inner, outer;
};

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
            CHECK((!hasOwnId || ids.insert(app::RowIdOf(scene.Node(id), control)).second));
        }

        // Again with a wire into every setting: hidden and folded ones show too.
        const std::string lfo = scene.Add(NodeType::Lfo);
        const int settings = static_cast<int>(model::ParamsFor(scene.Node(id)).size());
        for (int param = 0; param < settings; ++param)
            model::Connect(scene.Graph(), lfo, id, model::ParamInput(scene.Node(id), param));

        const SceneBlocks wired = Read(scene);
        CHECK(wired.levels[0].wires.size() == static_cast<size_t>(settings));
        CheckHoldsTogether(wired);
        CheckAgainstCanvas(scene, BlockOf(wired.levels[0], id));
    }
}

TEST_CASE("scene blocks: every node that makes something to see has a screen, and no other",
          "[scene-blocks]")
{
    for (const model::NodeDef& def : model::NodeDefs())
    {
        INFO(def.displayName);
        test::NodeScene scene;
        const std::string id = def.type == NodeType::Viewport ? "viewport" : scene.Add(def.type);
        const auto screenOf = [&](const app::BlockScreens& screens) {
            test::FakeNodeContext context(scene);
            return BlockOf(app::ReadSceneBlocks(context, screens).levels[0], id).screen;
        };
        const auto kinds = model::Outputs(scene.Node(id));
        const bool makesSomething = std::ranges::any_of(kinds, [](const model::OutputDef& output) {
            return output.kind == model::PortKind::Picture ||
                   output.kind == model::PortKind::Field || output.kind == model::PortKind::Scene3D;
        });
        const bool shows = def.type == NodeType::Viewport || makesSomething;

        CHECK((screenOf({.areOn = true}) == graphview::Screen::Picture) == shows);
        CHECK(screenOf({.areOn = false}) == graphview::Screen::None); // the Previews switch
        scene.Node(id).preview = false;                               // the node's own
        CHECK(screenOf({.areOn = true}) == graphview::Screen::None);
    }
}

TEST_CASE("scene blocks: a group shows what its pin gives, and inside each node its own",
          "[scene-blocks]")
{
    Nested nested;
    const std::string contrast = nested.scene.Add(NodeType::Contrast); // the inner one's id
    test::FakeNodeContext context(nested.scene);
    const SceneBlocks blocks =
        app::ReadSceneBlocks(context, {.areOn = true, .pictureShape = 1.25f});
    const model::Graph everyNode = model::Flatten(nested.scene.Graph());
    const auto pictureOf = [&](std::size_t level, const std::string& id) {
        const Block& block = BlockOf(blocks.levels.at(level), id);
        CHECK(block.screenShape == 1.25f);
        CHECK(everyNode.Find(block.picture) != nullptr);
        return block.picture;
    };

    CHECK(pictureOf(0, nested.outer) == pictureOf(1, "opacity-1"));
    CHECK(pictureOf(1, nested.inner) == pictureOf(2, "contrast-1"));
    CHECK(contrast == "contrast-1");
    CHECK(pictureOf(0, contrast) == contrast);
    CHECK(pictureOf(2, contrast) != contrast);
}

TEST_CASE("scene blocks: a group shows the very output its pin stands for", "[scene-blocks]")
{
    // The group's first pin is Cells' third output, and the outer group's the inner's second.
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string cells = scene.Add(NodeType::Cells);
    const std::string noise = scene.Add(NodeType::Noise);
    const std::string toCells = scene.Add(NodeType::DrawField);
    const std::string toNoise = scene.Add(NodeType::DrawField);
    model::Connect(graph, cells, toCells, 0, {}, 2);
    model::Connect(graph, noise, toNoise, 0);
    const std::string inner = model::GroupNodes(graph, {cells, noise});
    model::Disconnect(graph, toCells, 0);
    const std::string outer = model::GroupNodes(graph, {inner});

    test::FakeNodeContext context(scene);
    const SceneBlocks blocks = app::ReadSceneBlocks(context, {.areOn = true});
    const std::string onInner = BlockOf(blocks.levels.at(1), inner).picture;
    const std::string onOuter = BlockOf(blocks.levels.at(0), outer).picture;
    const std::string ofCells = BlockOf(blocks.levels.at(2), cells).picture;
    CHECK(onInner == app::PictureOfOutput(ofCells, 2));
    CHECK(onOuter == BlockOf(blocks.levels.at(2), noise).picture);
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
            CheckHoldsTogether(blocks);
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

    const model::SettingFold& fold = model::Def(NodeType::Camera).folds[1]; // no colours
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

TEST_CASE("scene blocks: a colour is one row that opens, and shows what its wires make of it",
          "[scene-blocks]")
{
    test::NodeScene scene;
    const std::string light = scene.Add(NodeType::Light);
    const model::NodeColour colour = *model::FindColour(scene.Node(light), "colour");
    WriteColour(scene.Node(light), colour, {0.5f, 0.25f, 1.f});
    test::FakeNodeContext context(scene);
    const auto readLight = [&] { return BlockOf(app::ReadSceneBlocks(context).levels[0], light); };

    const Block closed = readLight();
    const BlockRow& row = RowOf(closed, "fold:Colour");
    CHECK(row.kind == BlockRow::Kind::Colour);
    CHECK(row.name == "Colour");
    CHECK_FALSE(row.isOpen);
    REQUIRE(row.colour);
    CHECK((row.colour->x == 0.5f && row.colour->y == 0.25f && row.colour->z == 1.f));
    CHECK(app::HeadingOfRow(row.id) == colour.label); // what opens it is kept by that
    CHECK(FindRow(closed, "set:red") == nullptr);

    context.openFolds = {light + ":" + colour.label};
    const Block open = readLight();
    CHECK(RowOf(open, "fold:Colour").isOpen);
    for (const char* channel : {"set:red", "set:green", "set:blue"})
        CHECK(RowOf(open, channel).pin);

    // Closed again, the wired one stays, with its pin.
    context.openFolds.clear();
    const std::string lfo = scene.Add(NodeType::Lfo);
    const int green = model::ParamInput(scene.Node(light), colour.channels[1]);
    REQUIRE(model::Connect(scene.Graph(), lfo, light, green));
    context.signals[lfo] = 1.f; // at 0.5 it would stay where it is
    const Block wired = readLight();
    CHECK(FindRow(wired, "set:red") == nullptr);
    CHECK(RowOf(wired, "set:green").pin->wires == 1);
    const float now = static_cast<float>(*RowOf(wired, "set:green").setting->now);
    CHECK(now != 0.25f);
    CHECK(RowOf(wired, "fold:Colour").colour->y == now);
}

TEST_CASE("scene blocks: with colours as rows, every type has a row of its own for each",
          "[scene-blocks]")
{
    for (const model::NodeDef& def : model::NodeDefs())
    {
        INFO(def.displayName);
        test::NodeScene scene;
        const std::string id = def.type == NodeType::Viewport ? "viewport" : scene.Add(def.type);
        test::FakeNodeContext context(scene);
        context.everyFoldOpen = true;

        const SceneBlocks read = app::ReadSceneBlocks(context);
        CheckHoldsTogether(read);
        const auto colours = ColoursOf(scene.Node(id));
        const auto ownRow = std::ranges::count_if(
            colours, [](const model::NodeColour& colour) { return colour.inList < 0; });
        CHECK(std::ranges::count(BlockOf(read.levels[0], id).rows, BlockRow::Kind::Colour,
                                 &BlockRow::kind) == ownRow);
    }
}

TEST_CASE("scene blocks: groups in groups", "[scene-blocks]")
{
    Nested nested;
    const SceneBlocks scene = Read(nested.scene);
    CheckHoldsTogether(scene);
    REQUIRE(scene.levels.size() == 3);

    const Block& outerBlock = BlockOf(scene.levels[0], nested.outer);
    REQUIRE(outerBlock.inside == 1);
    const BlockLevel& outer = scene.levels[1];
    CHECK(outer.path == std::vector{nested.outer});
    CHECK(outer.parent == 0);

    const Block& innerBlock = BlockOf(outer, nested.inner);
    REQUIRE(innerBlock.inside == 2);
    const BlockLevel& inner = scene.levels[2];
    CHECK(inner.path == std::vector{nested.outer, nested.inner});
    CHECK(inner.parent == 1);

    // The picture goes in at the edge, through, and out again. So does the LFO's number.
    REQUIRE(inner.blocks.size() == 1);
    CHECK(inner.wires.size() == 3);
    CHECK(outer.wires.size() == 5);

    // The LFO outside moves the contrast, through both groups' sliders.
    const std::string slider = "set:" + nested.inner + ".contrast-1.contrast";
    const auto& outside = *RowOf(outerBlock, slider).setting;
    const auto& within = *RowOf(BlockOf(inner, "contrast-1"), "set:contrast").setting;
    REQUIRE(outside.now);
    CHECK(outside.now != outside.value);
    CHECK(outside.amount == 0.5f);
    CHECK(within.now == outside.now);
    CHECK_FALSE(within.amount);

    // The LFO inside is told from the one outside that has its id.
    const auto signals = model::EvaluateSignals(nested.scene.Graph(), {.seconds = 0.3});
    const float inLfo = signals.at(nested.outer + "/lfo-1");
    REQUIRE(inLfo != signals.at("lfo-1"));
    const model::Node& opacity = *model::InnerNode(nested.scene.Node(nested.outer), "opacity-1");
    CHECK(RowOf(BlockOf(outer, "opacity-1"), "set:opacity").setting->now ==
          model::Modulate(opacity, 0, inLfo));
}

TEST_CASE("scene blocks: a wire into a group finds its pin inside, hidden or not", "[scene-blocks]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string preset = scene.AddPreset();
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string video = scene.Add(NodeType::VideoSource);

    // A setting folded away, and a texture the preset doesn't ask for.
    const std::string folded = model::Def(NodeType::Camera).folds[0].settings[0];
    const int param = model::ParamIndex(scene.Node(camera), folded);
    const int texture = static_cast<int>(model::PresetLayer::Texture);
    REQUIRE(param >= 0);
    model::Connect(graph, lfo, camera, model::ParamInput(scene.Node(camera), param));
    model::Connect(graph, video, preset, texture, "clouds");
    REQUIRE_FALSE(model::GroupNodes(graph, {camera, preset}).empty());

    const SceneBlocks blocks = Read(scene);
    CheckHoldsTogether(blocks);
    REQUIRE(blocks.levels.size() == 2);
    const BlockLevel& inside = blocks.levels[1];
    CHECK(inside.wires.size() == 2);
    CHECK(RowOf(BlockOf(inside, camera), "set:" + folded).setting->now);
    CHECK(RowOf(BlockOf(inside, preset), "in:" + std::to_string(texture) + ":clouds").pin->wires ==
          1);
}

TEST_CASE("scene blocks: a node in a group knows what's wired to it outside", "[scene-blocks]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string preset = scene.AddPreset();
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(graph, scene.Add(NodeType::Light), camera, 0));
    REQUIRE(model::Connect(graph, scene.Add(NodeType::Box), camera, model::kCameraLookAtInput));

    // What each says before it's in a group, with sound and without. Not its inputs: the model
    // gives a camera in a group no spare one.
    const auto rowsOf = [&](const std::string& id, size_t level) {
        return BlockOf(Read(scene).levels.at(level), id).rows;
    };
    const auto texts = [](const std::vector<BlockRow>& rows) {
        std::vector<std::string> all;
        for (const BlockRow& row : rows)
        {
            if (row.kind != BlockRow::Kind::Input)
                all.push_back(row.id + " " + row.text);
        }
        return all;
    };
    const auto deaf = texts(rowsOf(preset, 0));
    REQUIRE(model::Connect(graph, scene.Add(NodeType::AudioIn), preset, model::kPresetAudioInput));
    const auto hearing = texts(rowsOf(preset, 0));
    const auto lit = texts(rowsOf(camera, 0));
    REQUIRE(hearing != deaf);

    REQUIRE_FALSE(model::GroupNodes(graph, {preset, camera}).empty());
    CHECK(texts(rowsOf(preset, 1)) == hearing);
    CHECK(texts(rowsOf(camera, 1)) == lit);
}

TEST_CASE("scene blocks: ids stay when something else is edited", "[scene-blocks]")
{
    Nested nested;
    const SceneBlocks before = Read(nested.scene);

    // Another node first in the graph, another slider first on the group, and a wire less.
    model::Graph& graph = nested.scene.Graph();
    const std::string added = nested.scene.Add(NodeType::Switcher);
    std::ranges::rotate(graph.nodes, graph.nodes.end() - 1);
    model::Node& group = nested.scene.Node(nested.outer);
    REQUIRE(model::ShowSetting(group, "opacity-1", "opacity"));
    auto& settings = model::ParamsOf<model::GroupParams>(group).settings;
    std::ranges::rotate(settings, settings.end() - 1);
    REQUIRE(model::Disconnect(graph, "viewport", 0));

    const SceneBlocks after = Read(nested.scene);
    CHECK(after.levels[0].blocks.front().id == added);
    REQUIRE(after.levels.size() == before.levels.size());
    for (size_t i = 0; i < before.levels.size(); ++i)
    {
        CHECK(after.levels[i].path == before.levels[i].path);
        for (const Block& block : before.levels[i].blocks)
        {
            const Block& now = BlockOf(after.levels[i], block.id);
            for (const std::string& id : RowIds(block))
                CHECK(FindRow(now, id) != nullptr);
        }
        for (const graphview::BlockWire& wire : before.levels[i].wires)
        {
            const bool isTheOneTaken = wire.to.block == "viewport";
            CHECK(std::ranges::count(after.levels[i].wires, wire) == (isTheOneTaken ? 0 : 1));
        }
    }
}

TEST_CASE("scene blocks: room for a node's own controls is only as tall as they are")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    if (type == NodeType::Viewport || type == NodeType::Group)
        return;

    CAPTURE(model::Def(type).jsonName);
    test::NodeScene scene;
    const std::string id = scene.Add(type);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ImGui::GetIO().DeltaTime = 1.f / 60.f;
    ImGui::NewFrame();
    ImGui::Begin("scene blocks");
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const SceneBlocks plain = app::ReadSceneBlocks(context);
    const SceneBlocks roomy = app::ReadSceneBlocks(context, {.leaveRoomForControls = true});
    const ImVec2 after = ImGui::GetCursorScreenPos();
    const float line = [] {
        const app::PaperLook look;
        return ImGui::GetFrameHeight();
    }();
    ImGui::End();
    ImGui::Render();

    // Measuring leaves no trace: nothing's edited, and the app's own drawing goes on where it was.
    CHECK(context.edits.empty());
    CHECK((after.x == cursor.x && after.y == cursor.y));

    const Block& before = BlockOf(plain.levels[0], id);
    const Block& block = BlockOf(roomy.levels[0], id);
    REQUIRE(block.rows.size() == before.rows.size());
    for (std::size_t i = 0; i < block.rows.size(); ++i)
    {
        CAPTURE(block.rows[i].id);
        CHECK(block.rows[i].id == before.rows[i].id);
        CHECK(before.rows[i].controlHeight == 0.f);
        if (block.rows[i].kind == BlockRow::Kind::Slider)
            CHECK(block.rows[i].controlHeight == 0.f); // the graph has its own
        const bool isOneLine = block.rows[i].kind == BlockRow::Kind::Choice ||
                               block.rows[i].kind == BlockRow::Kind::Colour;
        if (isOneLine)
            CHECK(block.rows[i].controlHeight == line);
        if (block.rows[i].id == "##stepping" || block.rows[i].id == "##font")
            CHECK(block.rows[i].controlHeight >= line);
    }
}

// Not run with the others: gv_tests "[measure-scene-blocks]" prints how long a big scene takes.
TEST_CASE("scene blocks: how long 200 nodes take", "[.][measure-scene-blocks]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    for (int i = 0; scene.Graph().nodes.size() < 200; ++i)
    {
        const auto type = static_cast<NodeType>(i % model::kNodeTypeCount);
        if (type == NodeType::Viewport || type == NodeType::Group)
            continue;

        const std::string id = scene.Add(type);
        for (int param = 0; param < 2; ++param)
            model::Connect(scene.Graph(), lfo, id, model::ParamInput(scene.Node(id), param));
    }

    const auto measure = [&](const char* what) {
        test::FakeNodeContext context(scene);
        context.signals = model::EvaluateSignals(scene.Graph(), {.seconds = 0.3});
        constexpr int kTimes = 300;
        size_t rows = 0;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kTimes; ++i)
        {
            const SceneBlocks read = app::ReadSceneBlocks(context);
            for (const BlockLevel& level : read.levels)
            {
                for (const Block& block : level.blocks)
                    rows += block.rows.size();
            }
        }
        const std::chrono::duration<double, std::milli> took =
            std::chrono::steady_clock::now() - start;
        WARN(what << ": " << took.count() / kTimes << " ms a frame, " << scene.Graph().wires.size()
                  << " wires, " << rows / kTimes << " rows");
    };

    measure("200 nodes");

    std::vector<std::string> half;
    for (size_t i = 1; i < 100; ++i)
        half.push_back(scene.Graph().nodes[i].id);
    REQUIRE_FALSE(model::GroupNodes(scene.Graph(), half).empty());
    measure("100 of them in a group");
}

TEST_CASE("scene blocks: LFO, Band and Audio In have displays of what was recorded for them",
          "[scene-blocks]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string band = scene.Add(NodeType::Band);
    const std::string audio = scene.Add(NodeType::AudioIn);
    const auto read = [&](const app::BlockScreens& screens) {
        test::FakeNodeContext context(scene);
        return app::ReadSceneBlocks(context, screens);
    };
    app::BlockScreens screens{.areOn = true};
    screens.heightsOf = [&](const std::string& id) {
        return id == lfo ? std::vector<float>{0.25f, 0.75f} : std::vector<float>{};
    };

    const SceneBlocks shown = read(screens);
    CHECK(BlockOf(shown.levels[0], lfo).screen == graphview::Screen::Lfo);
    CHECK(BlockOf(shown.levels[0], band).screen == graphview::Screen::Band);
    CHECK(BlockOf(shown.levels[0], audio).screen == graphview::Screen::Scope);
    CHECK(BlockOf(shown.levels[0], lfo).screenShape > 1.f); // it fills the block
    CHECK(BlockOf(shown.levels[0], lfo).samples == std::vector<float>{0.25f, 0.75f});
    CHECK(BlockOf(shown.levels[0], band).samples.empty()); // nothing yet: nothing made up

    CHECK(BlockOf(read({.areOn = false}).levels[0], lfo).screen == graphview::Screen::None);
    scene.Node(lfo).preview = false;
    CHECK(BlockOf(read(screens).levels[0], lfo).screen == graphview::Screen::None);
}

TEST_CASE("scene blocks: in a group, a display asks by the id the engine plays its node under",
          "[scene-blocks]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string math = scene.Add(NodeType::Math);
    const std::string group = model::GroupNodes(scene.Graph(), {lfo, math});
    REQUIRE_FALSE(group.empty());

    std::set<std::string> asked;
    app::BlockScreens screens{.areOn = true};
    screens.heightsOf = [&](const std::string& id) {
        asked.insert(id);
        return std::vector<float>{};
    };
    test::FakeNodeContext context(scene);
    app::ReadSceneBlocks(context, screens);

    const model::Graph flat = model::Flatten(scene.Graph());
    REQUIRE(asked.size() == 1);
    CHECK(flat.Find(*asked.begin()) != nullptr);
}
