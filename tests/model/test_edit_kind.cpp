// IsValueOnlyEdit: a slider drag is value-only; anything that changes the show's shape is not.

#include "nodes/NodeTestKit.hpp"

#include "model/EditKind.hpp"

using namespace gv;
using model::NodeType;

namespace {

struct ShowWithContrast {
    ShowWithContrast()
    {
        contrast = scene.Add(NodeType::Contrast);
    }

    test::NodeScene scene;
    std::string contrast;
};

} // namespace

TEST_CASE("Moving a slider is a value-only edit", "[edit_kind]")
{
    ShowWithContrast show;
    auto after = show.scene.performance;
    auto* node = after.scenes[0].graph.Find(show.contrast);
    model::ParamsOf<model::ContrastParams>(*node).contrast = 3.0f;

    CHECK(model::IsValueOnlyEdit(show.scene.performance, after));
    CHECK(model::IsValueOnlyEdit(show.scene.performance, show.scene.performance));
}

TEST_CASE("Changing the shape of the show is not a value-only edit", "[edit_kind]")
{
    ShowWithContrast show;
    const auto& before = show.scene.performance;

    SECTION("a node added")
    {
        auto after = before;
        model::AddNode(after.scenes[0].graph, NodeType::Saturation, 0.f, 0.f);
        CHECK_FALSE(model::IsValueOnlyEdit(before, after));
    }
    SECTION("a node removed")
    {
        auto after = before;
        after.scenes[0].graph.nodes.pop_back();
        CHECK_FALSE(model::IsValueOnlyEdit(before, after));
    }
    SECTION("a wire added")
    {
        auto after = before;
        after.scenes[0].graph.wires.push_back({"a", "b", 0, {}, {}});
        CHECK_FALSE(model::IsValueOnlyEdit(before, after));
    }
    SECTION("a node moved on the canvas")
    {
        auto after = before;
        after.scenes[0].graph.Find(show.contrast)->x += 10.0f;
        CHECK_FALSE(model::IsValueOnlyEdit(before, after));
    }
    SECTION("a modulation depth changed")
    {
        auto after = before;
        after.scenes[0].graph.Find(show.contrast)->depths["contrast"] = 0.5f;
        CHECK_FALSE(model::IsValueOnlyEdit(before, after));
    }
    SECTION("a scene added or renamed")
    {
        auto added = before;
        added.scenes.emplace_back();
        CHECK_FALSE(model::IsValueOnlyEdit(before, added));

        auto renamed = before;
        renamed.scenes[0].name = "other";
        CHECK_FALSE(model::IsValueOnlyEdit(before, renamed));
    }
    SECTION("the canvas resized")
    {
        auto after = before;
        after.canvas.width += 1;
        CHECK_FALSE(model::IsValueOnlyEdit(before, after));
    }
    SECTION("a video file swapped")
    {
        auto video = show.scene.Add(NodeType::VideoSource);
        auto withVideo = show.scene.performance;
        auto after = withVideo;
        auto* node = after.scenes[0].graph.Find(video);
        model::ParamsOf<model::VideoSourceParams>(*node).source.path = "other.mp4";
        CHECK_FALSE(model::IsValueOnlyEdit(withVideo, after));
    }
}

TEST_CASE("Moving any slider of any node in the nov-6th show is a value-only edit", "[edit_kind]")
{
    const std::string path = std::string(GV_TEST_FIXTURES_DIR) + "/govtech-nov-6th.json";
    auto loaded = model::LoadPerformance(path);
    REQUIRE(!loaded.performance.scenes.empty());
    const model::Performance& before = loaded.performance;
    int tried = 0;
    CHECK(model::IsValueOnlyEdit(before, before));

    for (size_t scene = 0; scene < before.scenes.size(); ++scene)
    {
        for (size_t node = 0; node < before.scenes[scene].graph.nodes.size(); ++node)
        {
            for (const auto& param : model::ParamsFor(before.scenes[scene].graph.nodes[node]))
            {
                if (param.set == nullptr || param.lost)
                    continue;

                auto after = before;
                auto& edited = after.scenes[scene].graph.nodes[node];
                param.set(edited, param, param.low + 0.37f * (param.high - param.low));
                INFO("scene " << scene << " node " << edited.id << " param " << param.name);
                CHECK(model::IsValueOnlyEdit(before, after));
                ++tried;
            }
        }
    }
    CHECK(tried > 0);
}
