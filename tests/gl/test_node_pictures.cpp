// The small pictures a live lane copies of each node's own output (engine/StepPictures,
// NodePictures): a step's picture shows that step, whatever is drawn after it.

#include "engine/PictureSources.hpp"
#include "gl/TestLane.hpp"
#include "model/nodes/IsfShaderNode.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <map>
#include <thread>
#include <vector>

using namespace gv;
using model::NodeType;
using Pixel = std::array<std::uint8_t, 4>;

namespace {

constexpr const char* kScene = "scene";

/// A preset that draws red into a shader that crossfades all the way to a second picture (a
/// gradient with no blue), then Invert and a Luma Gate in one pass, onto the viewport.
struct CrossfadePatch {
    CrossfadePatch()
    {
        viewport = model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        preset = model::AddNode(graph, NodeType::MilkdropPreset, 0.f, 0.f);
        second = AddShader("gradient.fs");
        crossfade = AddShader("mix_two.fs"); // its amount is 1: only the second shows
        invert = model::AddNode(graph, NodeType::Invert, 0.f, 0.f);
        gate = model::AddNode(graph, NodeType::LumaGate, 0.f, 0.f);

        graph.Find(preset)->params = model::MilkdropPresetParams{.path = red};
        // Above the crossfade's and Invert's brightness: the gate leaves nothing.
        graph.Find(gate)->params = model::LumaGateParams{.threshold = 0.95f, .softness = 0.f};

        model::Connect(graph, preset, crossfade, 0);
        model::Connect(graph, second, crossfade, 1);
        model::Connect(graph, crossfade, invert, 0);
        model::Connect(graph, invert, gate, 0);
        model::Connect(graph, gate, viewport, 0);
    }

    auto AddShader(const std::string& fixture) -> std::string
    {
        const std::string id = model::AddNode(graph, NodeType::IsfShader, 0.f, 0.f);
        model::ParamsOf<model::IsfShaderParams>(*graph.Find(id)).path =
            std::string(GV_TEST_FIXTURES_DIR) + "/isf/" + fixture;
        return id;
    }

    /// Every node's own picture, and the viewport's.
    [[nodiscard]] auto AskForAll() const -> std::vector<engine::PictureAsk>
    {
        std::vector<engine::PictureAsk> asks = {{viewport, engine::kFinishedPicture}};

        for (const std::string& node : {preset, second, crossfade, invert, gate})
            asks.push_back({node, node});

        return asks;
    }

    std::string red = test::kPresets + "red.milk";
    model::Graph graph;
    std::string viewport, preset, second, crossfade, invert, gate;
};

auto CentreOfPicture(GLuint texture) -> Pixel
{
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    Pixel pixel{};
    glReadPixels(engine::NodePictures::kWidth / 2, engine::NodePictures::kHeight / 2, 1, 1, GL_RGBA,
                 GL_UNSIGNED_BYTE, pixel.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return pixel;
}

/// Every pixel of `frame`.
auto PixelsOf(const engine::PublishedFrame& frame) -> std::vector<Pixel>
{
    glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
    glDeleteSync(frame.fence);

    GLint width = 0;
    GLint height = 0;
    glBindTexture(GL_TEXTURE_2D, frame.texture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);

    std::vector<Pixel> pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return pixels;
}

/// Shows every picture copied so far. A driver may report a fence late, even after glFinish, so this
/// copies one more, a marker, and waits for it: pictures show in the order they were copied.
void ShowCopies(test::TestLane& lane, engine::InstanceId instance = 1)
{
    const std::string marker = "marker";
    const GLuint before = lane.pictures->Get(kScene, marker).texture;
    lane.pictures->Ask(kScene, {{marker, engine::kFinishedPicture}});
    glDeleteSync(lane.LastFrame(instance).fence);

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);

    while (lane.pictures->Get(kScene, marker).texture == before)
    {
        REQUIRE(std::chrono::steady_clock::now() < until);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        lane.pictures->ShowFinished();
    }
}

/// Plays a few frames of `lane`'s `instance`, asking for the pictures `asks`, and shows them.
void CopyPictures(test::TestLane& lane,
                  const std::vector<engine::PictureAsk>& asks,
                  engine::InstanceId instance = 1)
{
    lane.pictures->Ask(kScene, asks);
    glDeleteSync(lane.LastFrame(instance).fence);
    ShowCopies(lane, instance);
}

} // namespace

TEST_CASE("node pictures: a preset into a crossfade shows the preset, each step shows its own",
          "[gl][previews]")
{
    REQUIRE_GL();
    CrossfadePatch patch;
    test::TestLane lane;
    const engine::RenderProgram program = engine::CompileProgram(patch.graph);
    REQUIRE(lane.Prepare(1, patch.red, engine::LanePlanOf(program, kScene)).ok);

    const std::vector<engine::PictureAsk> asks = patch.AskForAll();
    CopyPictures(lane, asks);
    std::map<std::string, Pixel> centre;

    for (const engine::PictureAsk& ask : asks)
    {
        const engine::NodePicture picture = lane.pictures->Get(kScene, ask.node);
        REQUIRE(picture.texture != 0);
        centre[ask.node] = CentreOfPicture(picture.texture);
    }

    const Pixel preset = centre.at(patch.preset);
    CHECK(preset[0] > 200);
    CHECK(preset[1] < 30);
    CHECK(preset[3] == 255);
    CHECK(lane.pictures->Get(kScene, patch.preset).file == patch.red);

    // The crossfade shows the gradient (as much green as red), not the preset.
    const Pixel crossfade = centre.at(patch.crossfade);
    CHECK(crossfade[1] > 90);
    CHECK(crossfade[2] < 50);
    CHECK(crossfade == centre.at(patch.second));

    // Invert runs in one pass with the gate after it, and still shows its own output.
    const Pixel invert = centre.at(patch.invert);
    CHECK(invert[2] > 200);
    CHECK(invert[3] == 255);

    // What the gate takes away is see-through on the node and black on the viewport.
    CHECK(centre.at(patch.gate)[3] == 0);
    CHECK(centre.at(patch.viewport) == Pixel{0, 0, 0, 255});
}

TEST_CASE("node pictures: copying them leaves the live frame as it is", "[gl][previews]")
{
    REQUIRE_GL();
    CrossfadePatch patch;
    patch.graph.Find(patch.gate)->params = model::LumaGateParams{.threshold = 0.f, .softness = 0.f};
    test::TestLane lane;
    const engine::RenderProgram program = engine::CompileProgram(patch.graph);
    REQUIRE(lane.Prepare(1, patch.red, engine::LanePlanOf(program, kScene)).ok);
    const std::vector<Pixel> without = PixelsOf(lane.LastFrame(1));
    REQUIRE_FALSE(without.empty());

    lane.pictures->Ask(kScene, patch.AskForAll());

    // Only the first of the frames copies: compare it, not the last.
    lane.lane->Tick({}, 100, {}, {}, 0.0);
    engine::PublishedFrame frame;

    while (frame.tick != 100)
        frame = lane.lane->TakeLatest();

    const bool same = PixelsOf(frame) == without; // not in CHECK, which would print them all
    CHECK(same);

    ShowCopies(lane);
    CHECK(lane.pictures->Get(kScene, patch.gate).texture != 0); // it did copy
}

TEST_CASE("node pictures: nothing is copied unasked, for another scene, or of a step not drawn",
          "[gl][previews]")
{
    REQUIRE_GL();
    CrossfadePatch patch;
    test::TestLane lane;
    const auto plan = engine::LanePlanOf(engine::CompileProgram(patch.graph), kScene);
    REQUIRE(lane.Prepare(1, patch.red, plan).ok);

    CopyPictures(lane, {});
    CHECK(lane.pictures->Get(kScene, patch.preset).texture == 0);

    CopyPictures(lane, {{patch.preset, "not drawn"}});
    CHECK(lane.pictures->Get(kScene, patch.preset).texture == 0);

    lane.pictures->Ask("another scene", {{patch.preset, patch.preset}});
    glDeleteSync(lane.LastFrame(1).fence);
    ShowCopies(lane);
    CHECK(lane.pictures->Get(kScene, patch.preset).texture == 0);
    CHECK(lane.pictures->Get("another scene", patch.preset).texture == 0);
}

TEST_CASE("node pictures: a node keeps its last one until it, or the show, is gone",
          "[gl][previews]")
{
    REQUIRE_GL();
    CrossfadePatch patch;
    test::TestLane lane;
    const auto plan = engine::LanePlanOf(engine::CompileProgram(patch.graph), kScene);
    REQUIRE(lane.Prepare(1, patch.red, plan).ok);
    const std::vector<engine::PictureAsk> asks = {{patch.preset, patch.preset},
                                                  {patch.invert, patch.invert}};

    CopyPictures(lane, asks);
    lane.lane->SetLive(0);
    CHECK(lane.pictures->Get(kScene, patch.preset).texture != 0);

    lane.pictures->KeepOnly({{kScene, patch.invert}});
    CHECK(lane.pictures->Get(kScene, patch.preset).texture == 0);
    CHECK(lane.pictures->Get(kScene, patch.invert).texture != 0);

    // Another show whose scene has the same id: what was asked before it doesn't show.
    lane.pictures->Ask(kScene, asks);
    lane.pictures->StartNewShow();
    CopyPictures(lane, {});
    CHECK(lane.pictures->Get(kScene, patch.preset).texture == 0);
    CHECK(lane.pictures->Get(kScene, patch.invert).texture == 0);
}

TEST_CASE("node pictures: a switcher's follows the input that passes", "[gl][previews]")
{
    REQUIRE_GL();
    model::Graph graph;
    const std::string viewport = model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string switcher = model::AddNode(graph, NodeType::Switcher, 0.f, 0.f);
    const std::string shader = model::AddNode(graph, NodeType::IsfShader, 0.f, 0.f);
    const std::string invert = model::AddNode(graph, NodeType::Invert, 0.f, 0.f);
    model::ParamsOf<model::IsfShaderParams>(*graph.Find(shader)).path =
        std::string(GV_TEST_FIXTURES_DIR) + "/isf/gradient.fs";
    model::Connect(graph, shader, invert, 0);
    model::Connect(graph, shader, switcher, 0);
    model::Connect(graph, invert, switcher, 1);
    model::Connect(graph, switcher, viewport, 0);

    test::TestLane lane;
    std::vector<Pixel> shown;

    for (const int input : {0, 1})
    {
        const engine::SwitcherSelection selection = {{switcher, input}};
        const engine::RenderProgram program = engine::CompileProgram(graph, selection);
        const auto sources = engine::PictureSourcesOf(program, graph, selection);
        const auto instance = static_cast<engine::InstanceId>(input + 1);
        REQUIRE(lane.Prepare(instance, "", engine::LanePlanOf(program, kScene)).ok);

        CopyPictures(lane, {{switcher, sources.at(switcher)}}, instance);
        shown.push_back(CentreOfPicture(lane.pictures->Get(kScene, switcher).texture));
    }

    // The gradient has no blue, so inverted it's all blue.
    CHECK(shown[0][2] < 50);
    CHECK(shown[1][2] > 200);
}

TEST_CASE("node pictures: in a fade, each of a scene's two lanes copies its own side", "[previews]")
{
    engine::NodePictures pictures;
    const engine::PictureAsk incoming{"b", "b", 2};
    const engine::PictureAsk outgoing{"a", "a", 1};
    pictures.Ask(kScene, {incoming, outgoing});

    CHECK(pictures.TakeAsks(kScene, 1).asks == std::vector{outgoing});
    CHECK(pictures.TakeAsks(kScene, 1).asks.empty());
    CHECK(pictures.TakeAsks(kScene, 2).asks == std::vector{incoming});
}
