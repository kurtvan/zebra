// What makes a 3D object node's preview stale and what it shows then (app/ObjectPreviews.hpp), and
// the screens they have in the 3D graph. What a node shows: thumbnails/test_object_previews.cpp.

#include "app/ObjectPreviews.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "model/Groups.hpp"
#include "nodes/NodeTestKit.hpp"
#include "nodes/ObjectPatch.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <map>
#include <memory>
#include <set>

using namespace gv;
using Catch::Approx;
using model::NodeType;
using test::ObjectPatch;
using Keys = std::vector<std::string>;

namespace {

/// The object previews of a scene, all in sight, with a schedule as NodePreviews has.
struct Watched {
    app::ObjectPreviews previews;
    thumbnails::PreviewSchedule schedule;
    model::Graph last;
    double now{0.0};

    /// The nodes whose previews are redrawn over the next half a second.
    auto Redrawn(const model::Graph& graph,
                 const model::SignalValues& signals = {},
                 const std::string& hovered = {}) -> Keys
    {
        std::vector<thumbnails::PreviewWant> wants;
        for (const model::Node& node : graph.nodes)
        {
            if (thumbnails::HasObjectPreview(node))
                wants.push_back(
                    {"scene/" + node.id, thumbnails::PreviewModeFor(node.id == hovered)});
        }
        schedule.SetWanted(wants, now);
        app::PreviewFrame frame{.graph = &graph, .sceneId = "scene", .signals = signals};
        frame.hovered = hovered;

        std::set<std::string> drawn;
        for (int step = 0; step < 5; ++step)
        {
            now = frame.now = now + 0.1;
            previews.Follow(frame, graph != last, schedule);
            last = graph;
            for (const std::string& key : schedule.TakeTurns(now, 1000.0))
            {
                const std::string node = key.substr(6);
                jobs[node] = previews.JobFor(node, frame);
                drawn.insert(node);
            }
        }
        return {drawn.begin(), drawn.end()};
    }

    std::map<std::string, std::optional<thumbnails::ObjectPreviewJob>> jobs;
};

auto Sorted(Keys keys) -> Keys
{
    std::ranges::sort(keys);
    return keys;
}

} // namespace

TEST_CASE("object previews: an edit redraws what's after it, and nothing else", "[previews]")
{
    ObjectPatch patch;
    model::Graph& graph = patch.scene.Graph();
    Watched watched;
    CHECK(watched.Redrawn(graph) ==
          Sorted({patch.box, patch.material, patch.sphere, patch.transform}));
    CHECK(watched.Redrawn(graph).empty());

    model::ParamsOf<model::MaterialParams>(patch.scene.Node(patch.material)).red = 0.5f;
    CHECK(watched.Redrawn(graph) == Sorted({patch.material, patch.transform}));
    CHECK(watched.jobs[patch.transform]->scene.objects[0].material.colour[0] == 0.5f);

    patch.scene.Node(patch.box).x = 300.f; // moved on the canvas
    patch.scene.Node(patch.camera).preview = false;
    CHECK(watched.Redrawn(graph).empty());

    model::Disconnect(graph, patch.transform, 0);
    CHECK(watched.Redrawn(graph) == Keys{patch.transform});
    CHECK_FALSE(watched.jobs[patch.transform]);
    CHECK(watched.previews.WordsFor(patch.transform) == "nothing to see");
    CHECK(watched.previews.WordsFor(patch.box).empty());
}

TEST_CASE("object previews: a Number wire's moves are followed", "[previews]")
{
    ObjectPatch patch;
    model::Graph& graph = patch.scene.Graph();
    const std::string lfo = patch.scene.Add(NodeType::Lfo);
    const model::Node& transform = patch.scene.Node(patch.transform);
    const int turn = model::ParamInput(transform, model::ParamIndex(transform, "rotateZ"));
    REQUIRE(model::Connect(graph, lfo, patch.transform, turn));

    Watched watched;
    watched.Redrawn(graph, {{lfo, 0.f}});
    const auto before = watched.jobs[patch.transform]->scene.objects[0].transform;
    CHECK(watched.Redrawn(graph, {{lfo, 0.f}}).empty());
    CHECK(watched.Redrawn(graph, {{lfo, 0.7f}}) == Keys{patch.transform});
    CHECK(watched.jobs[patch.transform]->scene.objects[0].transform != before);
}

TEST_CASE("object previews: under the pointer one turns; left, it's the still again", "[previews]")
{
    ObjectPatch patch;
    const model::Graph& graph = patch.scene.Graph();
    Watched watched;
    watched.Redrawn(graph);
    CHECK(watched.jobs[patch.box]->turn == 0.f);

    CHECK(watched.Redrawn(graph, {}, patch.box) == Keys{patch.box});
    CHECK(watched.jobs[patch.box]->turn == Approx(0.4f * thumbnails::kObjectTurnSpeed));

    CHECK(watched.Redrawn(graph) == Keys{patch.box});
    CHECK(watched.jobs[patch.box]->turn == 0.f);
    CHECK(watched.Redrawn(graph).empty());
}

TEST_CASE("object previews: a group shows the objects its pin hands on", "[previews]")
{
    ObjectPatch patch;
    model::Graph& graph = patch.scene.Graph();
    const std::string group = model::GroupNodes(graph, {patch.box, patch.material});
    REQUIRE(thumbnails::HasObjectPreview(patch.scene.Node(group)));

    Watched watched;
    CHECK(watched.Redrawn(graph) == Sorted({group, patch.sphere, patch.transform}));
    CHECK(watched.jobs[group]->scene.objects[0].material.colour[1] == 0.f);

    auto& inner = *model::ParamsOf<model::GroupParams>(patch.scene.Node(group)).inner;
    model::ParamsOf<model::MaterialParams>(*inner.Find(patch.material)).red = 0.25f;
    CHECK(watched.Redrawn(graph) == Sorted({group, patch.transform}));
    CHECK(watched.jobs[group]->scene.objects[0].material.colour[0] == 0.25f);

    // Its pin moved to the plain Box, with nothing wired to it that would change too.
    model::Disconnect(graph, patch.transform, 0);
    watched.Redrawn(graph);
    model::ParamsOf<model::GroupParams>(patch.scene.Node(group)).outputs[0].node = patch.box;
    CHECK(watched.Redrawn(graph) == Keys{group});
    CHECK(watched.jobs[group]->scene.objects[0].material.colour[0] > 0.25f);
}

TEST_CASE("object previews: blocks in the 3D graph have a screen, in groups and on them too",
          "[previews]")
{
    ObjectPatch patch;
    const std::string group = model::GroupNodes(patch.scene.Graph(), {patch.box, patch.material});
    test::FakeNodeContext context{patch.scene};
    const auto blocks = app::ReadSceneBlocks(context, {.areOn = true, .pictureShape = 1.5f});

    const auto screenOf = [&](size_t level, const std::string& node) {
        const auto& all = blocks.levels.at(level).blocks;
        const auto found = std::ranges::find(all, node, &graphview::Block::id);
        REQUIRE(found != all.end());
        return std::pair(found->picture, found->screenShape);
    };
    constexpr float kShape = 16.f / 9.f; // the preview's own, not the canvas's
    CHECK(screenOf(0, patch.transform) == std::pair(patch.transform, kShape));
    CHECK(screenOf(0, group) == std::pair(patch.material, kShape));
    CHECK(screenOf(1, patch.box) == std::pair(patch.box, kShape));
    CHECK(screenOf(0, patch.camera) == std::pair(patch.camera, 1.5f));

    const auto off = app::ReadSceneBlocks(context, {.areOn = false});
    CHECK(off.levels[0].blocks[1].picture.empty());
}

TEST_CASE("object previews: new dots redraw the nodes that show them, and no other", "[previews]")
{
    ObjectPatch patch;
    model::Graph& graph = patch.scene.Graph();
    const std::string particles = patch.scene.Add(NodeType::Particles);
    const std::string others = patch.scene.Add(NodeType::Particles);
    model::Connect(graph, particles, patch.transform, 0); // in place of the red Box
    model::FollowWires(graph);

    Watched watched;
    watched.Redrawn(graph);
    CHECK_FALSE(watched.jobs[particles]);
    CHECK(watched.previews.WordsFor(particles) == "no dots");
    CHECK(watched.previews.WordsFor(patch.transform) == "no dots");
    CHECK(watched.previews.WordsFor(patch.box).empty());

    app::PreviewFrame frame{.graph = &graph, .sceneId = "scene", .now = watched.now};
    CHECK(watched.previews.NeededDots(frame, watched.schedule) ==
          app::NeededNodes{{particles, false}, {others, false}});
    frame.hovered = patch.transform;
    CHECK(watched.previews.NeededDots(frame, watched.schedule).at(particles));

    frame.hovered.clear();
    const auto copy = std::make_shared<const scene3d::CopiedDots>();
    watched.previews.ShowDots({{particles, copy}}, frame, watched.schedule);
    CHECK(watched.Redrawn(graph) == Sorted({particles, patch.transform}));
    CHECK(watched.jobs[patch.transform]->dots.at(particles) == copy);
    CHECK(watched.previews.WordsFor(particles).empty());

    watched.previews.ShowDots({{particles, copy}}, frame, watched.schedule);
    CHECK(watched.Redrawn(graph).empty()); // the same ones

    const auto othersCopy = std::make_shared<const scene3d::CopiedDots>();
    watched.previews.ShowDots({{particles, copy}, {others, othersCopy}}, frame, watched.schedule);
    CHECK(watched.Redrawn(graph) == Keys{others});

    watched.schedule.SetWanted({}, watched.now); // out of sight
    CHECK(watched.previews.NeededDots(frame, watched.schedule).empty());
}

TEST_CASE("object previews: a new picture redraws the Materials that show it, and no other",
          "[previews]")
{
    ObjectPatch patch;
    model::Graph& graph = patch.scene.Graph();
    const std::string preset = patch.scene.Add(NodeType::MilkdropPreset);
    REQUIRE(model::Connect(graph, preset, patch.material, 1));
    model::FollowWires(graph);

    Watched watched;
    watched.Redrawn(graph);
    CHECK(watched.jobs[patch.material]->pictures.empty()); // plain until there's one

    app::PreviewFrame frame{.graph = &graph, .sceneId = "scene", .now = watched.now};
    CHECK(watched.previews.NeededPictures(frame, watched.schedule) ==
          app::NeededNodes{{preset, false}});
    frame.hovered = patch.transform; // after the Material
    CHECK(watched.previews.NeededPictures(frame, watched.schedule).at(preset));

    frame.hovered.clear();
    watched.previews.ShowPictures({{preset, 7}}, frame, watched.schedule);
    const Keys shows = watched.Redrawn(graph);
    CHECK(shows == Sorted({patch.material, patch.transform}));
    CHECK(watched.jobs[patch.material]->pictures == scene3d::PictureTextures{{preset, 7}});

    watched.previews.ShowPictures({{preset, 7}}, frame, watched.schedule);
    CHECK(watched.Redrawn(graph).empty()); // the same one

    watched.schedule.SetWanted({}, watched.now); // out of sight
    CHECK(watched.previews.NeededPictures(frame, watched.schedule).empty());
}

TEST_CASE("object previews: a Material's picture is found in a group too", "[previews]")
{
    ObjectPatch patch;
    model::Graph& graph = patch.scene.Graph();
    const std::string preset = patch.scene.Add(NodeType::MilkdropPreset);
    REQUIRE(model::Connect(graph, preset, patch.material, 1));
    const std::string group = model::GroupNodes(graph, {preset, patch.material});
    REQUIRE(thumbnails::HasObjectPreview(patch.scene.Node(group)));

    Watched watched;
    watched.Redrawn(graph);
    const app::PreviewFrame frame{.graph = &graph, .sceneId = "scene", .now = watched.now};
    CHECK(watched.previews.NeededPictures(frame, watched.schedule) ==
          app::NeededNodes{{preset, false}});

    watched.previews.ShowPictures({{preset, 7}}, frame, watched.schedule);
    CHECK(watched.Redrawn(graph) == Sorted({group, patch.transform}));
    CHECK(watched.jobs[group]->pictures.at(preset) == 7);
}

TEST_CASE("object previews: the live show copies few dots a frame, a still's once a second",
          "[previews]")
{
    app::ParticleDots dots;
    app::PreviewFrame frame{.sceneId = "scene"};
    const app::NeededNodes five{{"a", false},
                                {"b", false},
                                {"c", false},
                                {"d", false},
                                {"e", true}};

    std::map<std::string, int> copied;
    for (int step = 0; step < 300; ++step) // five seconds
    {
        frame.now = step / 60.0;
        const Keys turns = dots.TakeTurns(frame, five);
        CHECK(turns.size() <= 2);
        for (const std::string& node : turns)
            ++copied[node];
    }
    CHECK(copied["a"] >= 4);
    CHECK(copied["a"] <= 6);
    CHECK(copied["d"] == copied["a"]);
    CHECK(copied["e"] > 50); // under the pointer
    CHECK(dots.TakeTurns(frame, {}).empty());
}
