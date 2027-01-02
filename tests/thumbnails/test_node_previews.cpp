// Node previews' shared rules: still or live (PreviewSchedule), which edits make a preview stale
// (PreviewTriggers), turns within the budget, and a field preview's greyscale range (FieldPreview).

#include "app/SignalPreviews.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "nodes/NodeTestKit.hpp"
#include "thumbnails/FieldPreview.hpp"
#include "thumbnails/PreviewSchedule.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <set>

using namespace gv;
using model::NodeType;
using thumbnails::PreviewMode;
using thumbnails::PreviewSchedule;
using Keys = std::vector<std::string>;

namespace {

constexpr double kFrame = 1.0 / 60.0;

/// `count` still previews "p0", "p1"...
auto Stills(int count) -> std::vector<thumbnails::PreviewWant>
{
    std::vector<thumbnails::PreviewWant> wants;
    for (int i = 0; i < count; ++i)
        wants.push_back({"p" + std::to_string(i), PreviewMode::Still});
    return wants;
}

/// Noise -> Octaves -> Abs, and a second Noise on its own.
struct FieldPatch {
    FieldPatch()
    {
        noise = scene.Add(NodeType::Noise);
        octaves = scene.Add(NodeType::Octaves);
        abs = scene.Add(NodeType::FieldMath, [](model::Node& n) {
            n.params = model::FieldMathDefaults(model::FieldOp::Abs);
        });
        other = scene.Add(NodeType::Noise);
        model::Connect(scene.Graph(), noise, octaves, 0);
        model::Connect(scene.Graph(), octaves, abs, 0);
        model::FollowWires(scene.Graph());
    }
    auto All() const -> Keys
    {
        return {noise, octaves, abs, other};
    }
    test::NodeScene scene;
    std::string noise, octaves, abs, other;
};

} // namespace

TEST_CASE("node previews: a still is drawn once, then not again until something changes",
          "[previews]")
{
    PreviewSchedule schedule;
    schedule.SetWanted(Stills(1), 0.0);
    CHECK(schedule.TakeTurns(0.0, 2.0) == Keys{"p0"});
    CHECK(schedule.TakeTurns(1.0, 2.0).empty());
    CHECK(schedule.TakeTurns(10.0, 2.0).empty());

    schedule.MarkEdited("p0", 10.0);
    CHECK(schedule.TakeTurns(10.0, 2.0) == Keys{"p0"});
}

TEST_CASE("node previews: hovered, a preview runs at 15 fps; left, it's a still again",
          "[previews]")
{
    PreviewSchedule schedule;
    schedule.SetWanted({{"p0", thumbnails::PreviewModeFor(true)}}, 0.0);
    int frames = 0;
    for (int frame = 0; frame < 60; ++frame)
        frames += static_cast<int>(schedule.TakeTurns(frame * kFrame, 2.0).size());
    CHECK(frames == 15);

    schedule.SetWanted({{"p0", thumbnails::PreviewModeFor(false)}}, 1.0);
    for (int frame = 60; frame < 120; ++frame)
        CHECK(schedule.TakeTurns(frame * kFrame, 2.0).empty());
}

TEST_CASE("node previews: a Number wire moving a setting redraws a still at most 4 times a second",
          "[previews]")
{
    PreviewSchedule schedule;
    schedule.SetWanted(Stills(1), 0.0);
    schedule.TakeTurns(0.0, 2.0);
    int redraws = 0;
    for (int frame = 1; frame < 59; ++frame)
    {
        const double now = frame * kFrame;
        schedule.MarkMoved("p0", now); // an LFO moves it every frame
        redraws += static_cast<int>(schedule.TakeTurns(now, 2.0).size());
    }
    CHECK(redraws == 3); // at 0.25, 0.5 and 0.75 s

    schedule.MarkEdited("p0", 1.0); // an edit doesn't wait
    CHECK(schedule.TakeTurns(1.0, 2.0) == Keys{"p0"});
}

TEST_CASE("node previews: previews a Number wire moves are redrawn together, in one batch",
          "[previews]")
{
    // First drawn on different frames (as shader compiles space them), then an LFO moves all
    // three every frame: their redraws line up on the same frames, still 4 times a second.
    PreviewSchedule schedule;
    schedule.SetWanted(Stills(3), 0.0);
    for (int i = 0; i < 3; ++i)
        schedule.RecordCost("p" + std::to_string(i), 0.1);
    schedule.TakeTurns(0.0, 0.0);
    schedule.TakeTurns(0.1, 0.0);
    schedule.TakeTurns(0.2, 0.0);

    std::vector<size_t> batches;
    int redraws = 0;
    for (int frame = 13; frame < 120; ++frame)
    {
        const double now = frame * kFrame;
        for (int i = 0; i < 3; ++i)
            schedule.MarkMoved("p" + std::to_string(i), now);

        const auto turns = schedule.TakeTurns(now, 2.0);
        redraws += static_cast<int>(turns.size());
        if (!turns.empty())
            batches.push_back(turns.size());
    }
    CHECK(batches == std::vector<size_t>{3, 3, 3, 3, 3, 3, 3}); // at 0.25, 0.5 ... 1.75 s
    CHECK(redraws == 21);
}

TEST_CASE("node previews: a cost follows a preview's cheaper drawings, and rises slowly",
          "[previews]")
{
    // A drawing's GPU time includes other work the GPU slotted in, so it jumps about.
    PreviewSchedule schedule;
    schedule.SetWanted(Stills(1), 0.0);
    CHECK(schedule.CostOf("p0") == PreviewSchedule::kFirstCostMs);

    schedule.RecordCost("p0", 0.3);
    CHECK(schedule.CostOf("p0") == Catch::Approx(0.3));
    schedule.RecordCost("p0", 4.0);
    CHECK(schedule.CostOf("p0") < 1.1);
    schedule.RecordCost("p0", 0.2);
    CHECK(schedule.CostOf("p0") == Catch::Approx(0.2));

    for (int i = 0; i < 30; ++i) // a preview that really is costly gets there
        schedule.RecordCost("p0", 5.0);
    CHECK(schedule.CostOf("p0") > 4.9);
}

TEST_CASE("node previews: a slider dragged every frame redraws at 15 fps, not the editor's 60",
          "[previews]")
{
    PreviewSchedule schedule;
    schedule.SetWanted(Stills(1), 0.0);
    int redraws = 0;
    for (int frame = 0; frame < 60; ++frame)
    {
        const double now = frame * kFrame;
        schedule.MarkEdited("p0", now);
        redraws += static_cast<int>(schedule.TakeTurns(now, 2.0).size());
    }
    CHECK(redraws == 15);
}

TEST_CASE("node previews: stills take turns within the budget, longest waiting first", "[previews]")
{
    PreviewSchedule schedule;
    schedule.SetWanted(Stills(10), 0.0);
    std::multiset<std::string> drawn;
    std::vector<size_t> perFrame;
    for (int frame = 0; frame < 4; ++frame)
    {
        const auto turns = schedule.TakeTurns(frame * kFrame, 3.0); // each guessed at 1 ms
        perFrame.push_back(turns.size());
        drawn.insert(turns.begin(), turns.end());
    }
    CHECK(perFrame == std::vector<size_t>{3, 3, 3, 1});
    CHECK(drawn.size() == 10);
    CHECK(std::set<std::string>(drawn.begin(), drawn.end()).size() == 10); // each once

    // Kept stale every frame, every preview still gets its turn before any gets a second.
    for (int i = 0; i < 10; ++i)
        schedule.RecordCost("p" + std::to_string(i), 1.0);
    std::vector<std::string> order;
    for (int frame = 0; frame < 40 && order.size() < 10; ++frame)
    {
        const double now = 1.0 + frame * kFrame;
        for (int i = 0; i < 10; ++i)
            schedule.MarkEdited("p" + std::to_string(i), now);
        for (const auto& key : schedule.TakeTurns(now, 1.0))
            order.push_back(key);
    }
    CHECK(std::set<std::string>(order.begin(), order.end()).size() == 10);
}

TEST_CASE("node previews: a live preview goes first, and a costly one isn't starved", "[previews]")
{
    PreviewSchedule schedule;
    auto wants = Stills(3);
    wants.push_back({"hovered", PreviewMode::Live});
    schedule.SetWanted(wants, 0.0);
    CHECK(schedule.TakeTurns(0.0, 1.0) == Keys{"hovered"});

    PreviewSchedule costly;
    costly.SetWanted(Stills(1), 0.0);
    costly.RecordCost("p0", 50.0);
    CHECK(costly.TakeTurns(0.0, 2.0) == Keys{"p0"});
}

TEST_CASE("node previews: an upstream edit makes downstream previews stale, and only those",
          "[previews]")
{
    FieldPatch patch;
    const model::Graph before = patch.scene.Graph();

    model::ParamsOf<model::OctavesParams>(patch.scene.Node(patch.octaves)).gain = 0.7f;
    CHECK(thumbnails::EditedNodes(before, patch.scene.Graph(), patch.All()) ==
          Keys{patch.octaves, patch.abs});

    const model::Graph edited = patch.scene.Graph();
    model::ParamsOf<model::NoiseParams>(patch.scene.Node(patch.noise)).seed = 7.f;
    CHECK(thumbnails::EditedNodes(edited, patch.scene.Graph(), patch.All()) ==
          Keys{patch.noise, patch.octaves, patch.abs});

    // Moving, collapsing or hiding a node's preview isn't an edit.
    const model::Graph reseeded = patch.scene.Graph();
    patch.scene.Node(patch.noise).x += 40.f;
    patch.scene.Node(patch.noise).expanded = false;
    patch.scene.Node(patch.octaves).preview = false;
    CHECK(thumbnails::EditedNodes(reseeded, patch.scene.Graph(), patch.All()).empty());

    // A Number wire into Noise is upstream of it, so rewiring it counts.
    const model::Graph moved = patch.scene.Graph();
    const std::string lfo = patch.scene.Add(NodeType::Lfo);
    model::Connect(patch.scene.Graph(), lfo, patch.noise,
                   model::ParamInput(patch.scene.Node(patch.noise), 0));
    CHECK(thumbnails::EditedNodes(moved, patch.scene.Graph(), patch.All()) ==
          Keys{patch.noise, patch.octaves, patch.abs});
}

TEST_CASE("node previews: moving a setting, by slider or Number wire, never changes the code",
          "[previews]")
{
    FieldPatch patch;
    const model::Graph before = patch.scene.Graph();
    const auto shapeOf = [&](const std::string& node) {
        return thumbnails::UpstreamShape(patch.scene.Graph(), node);
    };
    const auto abs = shapeOf(patch.abs);

    model::ParamsOf<model::NoiseParams>(patch.scene.Node(patch.noise)).seed = 42.f;
    model::ParamsOf<model::OctavesParams>(patch.scene.Node(patch.octaves)).gain = 0.9f;
    patch.scene.Node(patch.noise).depths["scale"] = 0.5f;
    CHECK(shapeOf(patch.abs) == abs);
    CHECK(thumbnails::EditedNodes(before, patch.scene.Graph(), {patch.abs}) == Keys{patch.abs});

    // Noise going 3D changes its code, so the field compiles again.
    model::ParamsOf<model::NoiseParams>(patch.scene.Node(patch.noise)).threeD = true;
    CHECK(shapeOf(patch.abs) != abs);
}

TEST_CASE("node previews: settings read once a frame give field::UniformValues' numbers",
          "[previews]")
{
    FieldPatch patch;
    const std::string lfo = patch.scene.Add(NodeType::Lfo);
    const auto seed = model::ParamInput(patch.scene.Node(patch.noise), 1);
    model::Connect(patch.scene.Graph(), lfo, patch.noise, seed);
    model::FollowWires(patch.scene.Graph());
    const model::SignalValues signals{{lfo, 0.4f}};
    const auto program = field::Compile(patch.scene.Graph(), patch.abs);

    const auto moved = thumbnails::NodesWithSignals(patch.scene.Graph(), signals);
    const auto expected = field::UniformValues(program, patch.scene.Graph(), signals);
    CHECK(thumbnails::UniformsOf(program, moved) == expected);

    const auto still = thumbnails::NodesWithSignals(patch.scene.Graph(), {});
    CHECK(thumbnails::UniformsOf(program, still) ==
          field::UniformValues(program, patch.scene.Graph(), {}));
    CHECK(thumbnails::UniformsOf(program, still) != expected); // the LFO moved the seed
}

TEST_CASE("node previews: the same node id in two scenes gets two previews", "[previews]")
{
    CHECK(thumbnails::PreviewKey("intro", "noise-1") != thumbnails::PreviewKey("outro", "noise-1"));
}

TEST_CASE("node previews: every node with a picture output shows its picture, and the viewport",
          "[previews]")
{
    test::NodeScene scene;
    const auto shows = [&](NodeType type) {
        return thumbnails::HasPicturePreview(scene.Node(scene.Add(type)));
    };

    for (const NodeType type :
         {NodeType::MilkdropPreset, NodeType::VideoSource, NodeType::Image, NodeType::Text,
          NodeType::IsfShader, NodeType::Contrast, NodeType::Saturation, NodeType::LumaGate,
          NodeType::ColourKey, NodeType::Invert, NodeType::Opacity, NodeType::Camera,
          NodeType::DrawField, NodeType::Raymarch, NodeType::Switcher, NodeType::Blend,
          NodeType::PlacePicture, NodeType::PushPicture})
    {
        INFO(model::Def(type).displayName);
        CHECK(shows(type));
    }

    CHECK(thumbnails::HasPicturePreview(*scene.Graph().Viewport()));
    CHECK_FALSE(shows(NodeType::Noise)); // a field's preview is of its own kind
    CHECK_FALSE(shows(NodeType::Lfo));
    CHECK_FALSE(shows(NodeType::AudioIn));
}

TEST_CASE("node previews: an edit reaches the nodes after it, not those before or beside it",
          "[previews]")
{
    FieldPatch patch;
    const model::Graph before = patch.scene.Graph();
    using Nodes = std::set<std::string>;
    CHECK(thumbnails::NodesAfterEdit(before, before).empty());

    model::Graph after = before;
    after.Find(patch.octaves)->params = model::OctavesParams{.count = 7.f};
    after.Find(patch.other)->x += 50.f; // moved on the canvas: not an edit
    CHECK(thumbnails::NodesAfterEdit(before, after) == Nodes{patch.octaves, patch.abs});

    // A wire taken away or put back changes the node it goes into.
    after = before;
    std::erase_if(after.wires, [&](const auto& wire) { return wire.toNode == patch.octaves; });
    CHECK(thumbnails::NodesAfterEdit(before, after) == Nodes{patch.octaves, patch.abs});
    CHECK(thumbnails::NodesAfterEdit(after, before) == Nodes{patch.octaves, patch.abs});
}

TEST_CASE("node previews: a Number wire that moves reaches its node and those after it",
          "[previews]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string image = scene.Add(NodeType::Image);
    const std::string contrast = scene.Add(NodeType::Contrast);
    const std::string invert = scene.Add(NodeType::Invert);
    model::Connect(scene.Graph(), image, contrast, 0);
    model::Connect(scene.Graph(), contrast, invert, 0);
    const int setting = model::InputCount(scene.Node(contrast)) - 1;
    model::Connect(scene.Graph(), lfo, contrast, setting);
    REQUIRE(model::WiredParams(scene.Graph(), scene.Node(contrast)).size() == 1);

    const model::SignalValues low = {{lfo, 0.2f}};
    const model::SignalValues high = {{lfo, 0.7f}};
    CHECK(thumbnails::NodesMovedBySignals(scene.Graph(), low, low).empty());
    CHECK(thumbnails::NodesMovedBySignals(scene.Graph(), low, high) ==
          std::set<std::string>{contrast, invert});
}

TEST_CASE("node previews: field nodes have previews; others don't yet", "[previews]")
{
    FieldPatch patch;
    CHECK(thumbnails::HasPreview(patch.scene.Node(patch.noise)));
    CHECK(thumbnails::HasPreview(patch.scene.Node(patch.abs)));
    CHECK_FALSE(thumbnails::HasPreview(patch.scene.Node(patch.scene.Add(NodeType::Lfo))));
    CHECK(thumbnails::PreviewedOutput(patch.scene.Node(patch.noise)) == 0);
    CHECK(thumbnails::PreviewedOutput(patch.scene.Node(patch.scene.Add(NodeType::Lfo))) == -1);
}

TEST_CASE("node previews: a field's greyscale spans its own values; a flat one spans 0..1",
          "[previews]")
{
    FieldPatch patch;
    const auto noise = field::Compile(patch.scene.Graph(), patch.noise);
    const auto noiseUniforms = field::UniformValues(noise, patch.scene.Graph(), {});
    const auto [low, high] = thumbnails::FieldPreviewRange(noise, noiseUniforms);
    CHECK(low < high);
    CHECK(low >= -1.5f);
    CHECK(high <= 1.5f);

    const std::string constant = patch.scene.Add(NodeType::Constant);
    const auto flat = field::Compile(patch.scene.Graph(), constant);
    const auto range =
        thumbnails::FieldPreviewRange(flat, field::UniformValues(flat, patch.scene.Graph(), {}));
    CHECK(range == std::pair<float, float>{0.f, 1.f});
}

TEST_CASE("signal previews: a graph is redrawn every frame, shown or hovered alike",
          "[previews][signal]")
{
    test::NodeScene scene;
    const std::string still = scene.Add(NodeType::Lfo);
    const std::string hovered = scene.Add(NodeType::Lfo);
    for (auto& node : scene.Graph().nodes)
        node.preview = true;

    app::SignalPreviews previews;
    app::PreviewFrame frame;
    frame.graph = &scene.Graph();
    frame.sceneId = "scene";
    frame.hovered = hovered;
    frame.signals = {{still, 0.5f}, {hovered, 0.5f}}; // neither value ever moves

    constexpr int kFrames = 30;
    for (int i = 0; i < kFrames; ++i)
    {
        frame.now = i * kFrame;
        previews.Plan(frame);
        CHECK(previews.PictureOf(still).size() == static_cast<size_t>(i + 1));
        CHECK(previews.PictureOf(hovered).size() == static_cast<size_t>(i + 1));
    }
}
