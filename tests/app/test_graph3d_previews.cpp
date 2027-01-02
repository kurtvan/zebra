// What the 3D graph's blocks show (app/Graph3DPreviews.hpp): their node's picture, or what stands
// there without one. Its pixels: gl/test_graph3d_previews_gl.cpp.

#include "app/Graph3DPreviews.hpp"
#include "model/Groups.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv;
using graphview::ScreenPicture;
using model::NodeType;

namespace {

/// The previews of one node, its whole screen in sight.
struct OnePreview {
    test::NodeScene scene;
    test::FakeNodeContext context{scene};
    app::NodePreviews fields;
    app::ChainPreviews pictures;
    app::SignalPreviews signals;
    app::Graph3DPreviews previews{fields, pictures, signals};

    auto Show(const std::string& node) -> ScreenPicture
    {
        const auto shown = previews.Show({.places = {{node, {-0.5f, 0.f, 0.5f, 0.5f}}}},
                                         {.frame = {.graph = &scene.Graph(), .sceneId = "scene"},
                                          .context = context,
                                          .pane = {100.f, 50.f, 500.f, 250.f}});
        return shown.byId.contains(node) ? shown.byId.at(node) : ScreenPicture{.words = "none"};
    }
};

} // namespace

TEST_CASE("3D graph previews: without a picture it says why, as the 2D graph does", "[previews]")
{
    OnePreview one;
    const std::string invert = one.scene.Add(NodeType::Invert);
    CHECK(one.Show(invert).words.empty()); // it shows none
    app::NodePictureView& view = one.context.pictures[invert];
    CHECK(one.Show(invert).words == "not playing");
    view.drawnNow = true;
    CHECK(one.Show(invert).words == "...");
    CHECK(one.Show("gone").words == "none");
}

TEST_CASE("3D graph previews: a preset without a picture of its own asks the Library", "[previews]")
{
    OnePreview one;
    const std::string preset = one.scene.Add(NodeType::MilkdropPreset);
    auto& params = model::ParamsOf<model::MilkdropPresetParams>(one.scene.Node(preset));
    one.context.pictures[preset] = {.texture = 7, .file = "/a.milk", .drawnNow = true};
    params.path.clear();
    CHECK(one.Show(preset).words == "Pick a preset");
    CHECK(one.context.thumbnailRects.empty());

    params.path = "/b.milk"; // stepped on from the one its picture is of
    const ScreenPicture shown = one.Show(preset);
    CHECK(shown.texture == 0);
    CHECK(shown.words == "no preview");
    const auto& [min, max] = one.context.thumbnailRects.at(0); // where it is on the screen
    CHECK((min.x == 200.f && min.y == 100.f));
    CHECK((max.x == 400.f && max.y == 150.f));

    params.path = "/a.milk";
    CHECK(one.Show(preset).texture == 7);
}

TEST_CASE("3D graph previews: a display plots what was recorded for its node, in a group too",
          "[previews]")
{
    OnePreview one;
    const std::string lfo = one.scene.Add(NodeType::Lfo);
    const std::string math = one.scene.Add(NodeType::Math);
    const auto record = [&](const std::string& id, double now) {
        one.previews.RecordSignals({.graph = &one.scene.Graph(),
                                    .sceneId = "scene",
                                    .signals = {{id, 0.25f}},
                                    .now = now});
    };

    CHECK(one.previews.HeightsOf(lfo).empty()); // nothing yet
    record(lfo, 1.0);
    CHECK(one.previews.HeightsOf(lfo) == std::vector<float>{0.25f});

    REQUIRE_FALSE(model::GroupNodes(one.scene.Graph(), {lfo, math}).empty());
    const model::Graph flat = model::Flatten(one.scene.Graph());
    const auto inside = std::ranges::find(flat.nodes, NodeType::Lfo, &model::Node::type);
    REQUIRE(inside != flat.nodes.end());
    record(inside->id, 2.0);
    REQUIRE_FALSE(one.previews.HeightsOf(inside->id).empty());
    CHECK(one.previews.HeightsOf(inside->id).back() == 0.25f);
}

TEST_CASE("3D graph previews: a wire's line is that of the output it comes from", "[previews]")
{
    OnePreview one;
    const std::string beat = one.scene.Add(NodeType::Beat);
    const std::string noise = one.scene.Add(NodeType::Noise);
    one.previews.RecordSignals({.graph = &one.scene.Graph(),
                                .sceneId = "scene",
                                .signals = {{beat, 0.9f}, {model::SignalKey(beat, 1), 2.5f}},
                                .now = 1.0});

    CHECK(one.previews.RecentOf(beat, 0) == std::vector<float>{0.9f});
    CHECK(one.previews.RecentOf(beat, 1) == std::vector<float>{2.5f}); // as it is, not as a height
    CHECK(one.previews.RecentOf(noise, 0).empty());
    CHECK(one.previews.RecentOf("gone", 0).empty());
}
