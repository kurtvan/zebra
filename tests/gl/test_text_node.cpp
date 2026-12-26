// A Text node drawn by a lane and by its video chain: its letters on the first frame, transparent
// where there's no ink (through effects too), and sharp again once a new size has settled.

#include "gl/TestLane.hpp"

#include "engine/LaneShared.hpp"
#include "engine/VideoChain.hpp"
#include "model/Graph.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

using namespace gv;
using model::NodeType;

namespace {

constexpr int kWidth = 200;
constexpr int kHeight = 100;

using Pixels = std::vector<std::array<std::uint8_t, 4>>;

/// A red "H" in the middle of the frame, half of it high.
auto BigH(float size = 0.4f) -> model::TextParams
{
    model::TextParams look;
    look.text = "H";
    look.size = size;
    look.green = look.blue = 0.0f;
    return look;
}

/// The steps of a Text with `look` on the viewport, through `effects` in order.
auto StepsOf(const model::TextParams& look, const std::vector<NodeType>& effects = {})
    -> std::vector<engine::VideoStep>
{
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    std::string last = model::AddNode(graph, NodeType::Text, 0.f, 0.f);
    model::ParamsOf<model::TextParams>(*graph.Find(last)) = look;

    for (const NodeType effect : effects)
    {
        const std::string next = model::AddNode(graph, effect, 0.f, 0.f);
        REQUIRE(model::Connect(graph, last, next, 0));
        last = next;
    }

    REQUIRE(model::Connect(graph, last, "viewport", 0));
    return engine::CompileProgram(graph).picture->steps;
}

/// A video chain drawing one Text's steps, its letters kept between frames as a lane keeps them.
struct TextChain {
    TextChain()
    {
        picture = targets.Take(kWidth, kHeight);
        scratch = targets.Take(kWidth, kHeight);
    }

    void DrawLettersNow(const model::TextParams& look)
    {
        buffers.texts["text-1"].DrawLettersNow(look, kWidth);
    }

    auto Draw(const std::vector<engine::VideoStep>& steps, float seconds) -> Pixels
    {
        chain.RunSteps(0, steps, {}, buffers, {.time = seconds}, picture, scratch, kWidth, kHeight);
        Pixels pixels(static_cast<size_t>(kWidth) * kHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, picture.fbo);
        glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return pixels;
    }

    engine::VideoChain chain;
    engine::TargetStack targets;
    engine::IsfNodeBuffers buffers;
    engine::RenderTarget picture;
    engine::RenderTarget scratch;
};

auto At(const Pixels& pixels, int x, int y) -> std::array<std::uint8_t, 4>
{
    return pixels[static_cast<size_t>(y) * kWidth + static_cast<size_t>(x)];
}

/// How many pixels are partly covered: more of them means blurrier edges.
auto CountSoftPixels(const Pixels& pixels) -> long
{
    return std::ranges::count_if(pixels, [](const auto& p) { return p[3] > 8 && p[3] < 247; });
}

using Rgba = std::array<std::uint8_t, 4>;

/// A Text with `look`, through Invert, on top of a preset that's red all over.
auto InvertedOverRed(const model::TextParams& look) -> engine::LanePlan
{
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string preset = model::AddNode(graph, NodeType::MilkdropPreset, 0.f, 0.f);
    const std::string text = model::AddNode(graph, NodeType::Text, 0.f, 0.f);
    const std::string invert = model::AddNode(graph, NodeType::Invert, 0.f, 0.f);
    model::ParamsOf<model::MilkdropPresetParams>(*graph.Find(preset)).path =
        test::kPresets + "red.milk";
    model::ParamsOf<model::TextParams>(*graph.Find(text)) = look;

    REQUIRE(model::Connect(graph, text, invert, 0));
    REQUIRE(model::Connect(graph, invert, preset, static_cast<int>(model::PresetLayer::OnTop)));
    REQUIRE(model::Connect(graph, preset, "viewport", 0));
    return engine::LanePlanOf(engine::CompileProgram(graph), "scene");
}

/// A Text with `look` on a Blend's B, On top of a preset on its A that's red all over.
auto BlendedOverRed(const model::TextParams& look) -> engine::RenderProgram
{
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string preset = model::AddNode(graph, NodeType::MilkdropPreset, 0.f, 0.f);
    const std::string text = model::AddNode(graph, NodeType::Text, 0.f, 0.f);
    const std::string blend = model::AddNode(graph, NodeType::Blend, 0.f, 0.f);
    model::ParamsOf<model::MilkdropPresetParams>(*graph.Find(preset)).path =
        test::kPresets + "red.milk";
    model::ParamsOf<model::TextParams>(*graph.Find(text)) = look;
    model::ParamsOf<model::BlendParams>(*graph.Find(blend)) = {model::BlendMode::OnTop, 1.0f};

    REQUIRE(model::Connect(graph, preset, blend, 0));
    REQUIRE(model::Connect(graph, text, blend, 1));
    REQUIRE(model::Connect(graph, blend, "viewport", 0));
    return engine::CompileProgram(graph);
}

/// A Switcher between a red "H" (text-1) and a cyan one (text-2).
auto TwoTexts() -> model::Scene
{
    model::Scene scene;
    model::Graph& graph = scene.graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string red = model::AddNode(graph, NodeType::Text, 0.f, 0.f);
    const std::string cyan = model::AddNode(graph, NodeType::Text, 0.f, 0.f);
    const std::string switcher = model::AddNode(graph, NodeType::Switcher, 0.f, 0.f);
    model::ParamsOf<model::TextParams>(*graph.Find(red)) = BigH();
    auto& other = model::ParamsOf<model::TextParams>(*graph.Find(cyan));
    other = BigH();
    other.red = 0.0f;
    other.green = other.blue = 1.0f;

    REQUIRE(model::Connect(graph, red, switcher, 0));
    REQUIRE(model::Connect(graph, cyan, switcher, 1));
    REQUIRE(model::Connect(graph, switcher, "viewport", 0));
    scene.Refresh();
    return scene;
}

/// What a lane draws of `scene` while its Switcher passes `input`, as Engine::PlanFor compiles it.
auto PlanOn(const model::Scene& scene, int input) -> engine::LanePlan
{
    const engine::SwitcherSelection selection{{"switcher-1", input}};
    auto plan = engine::LanePlanOf(engine::CompileProgram(scene.graph, selection), "scene");
    plan.waitingTexts = engine::WaitingTexts(scene, 0, plan);
    return plan;
}

/// The centre of `program`'s first frames on a lane of its own.
auto CentreOf(const engine::RenderProgram& program) -> Rgba
{
    const std::string top = program.Top() != nullptr ? program.Top()->presetPath.string() : "";
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, top, engine::LanePlanOf(program, "scene")).ok);
    return lane.CentreOf(1);
}

} // namespace

TEST_CASE("text node: ink in its colour, transparent black everywhere else", "[gl][text]")
{
    REQUIRE_GL();
    TextChain chain;
    chain.DrawLettersNow(BigH());
    const Pixels pixels = chain.Draw(StepsOf(BigH()), 0.0f);

    CHECK(At(pixels, kWidth / 2, kHeight / 2) == Rgba{255, 0, 0, 255}); // the H's bar
    CHECK(At(pixels, 2, 2) == Rgba{0, 0, 0, 0});
    CHECK(At(pixels, kWidth / 2, kHeight / 2 + 15) == Rgba{0, 0, 0, 0}); // between its legs
}

TEST_CASE("text node: effects change its ink and keep its transparency", "[gl][text]")
{
    REQUIRE_GL();
    TextChain chain;
    chain.DrawLettersNow(BigH());
    const Pixels pixels = chain.Draw(StepsOf(BigH(), {NodeType::Invert}), 0.0f);

    CHECK(At(pixels, kWidth / 2, kHeight / 2) == Rgba{0, 255, 255, 255});
    CHECK(At(pixels, 2, 2)[3] == 0);
}

TEST_CASE("text node: a new size is drawn sharp once it settles", "[gl][text]")
{
    REQUIRE_GL();
    TextChain fresh;
    fresh.DrawLettersNow(BigH());
    const Pixels sharp = fresh.Draw(StepsOf(BigH()), 0.0f);

    // From letters a little smaller, so they're scaled up at first rather than drawn at once.
    TextChain chain;
    chain.DrawLettersNow(BigH(0.34f));
    chain.Draw(StepsOf(BigH(0.34f)), 0.0f);
    const auto steps = StepsOf(BigH());
    CHECK(CountSoftPixels(chain.Draw(steps, 1.0f)) > CountSoftPixels(sharp));

    Pixels settled;

    for (int tries = 0; tries < 100 && settled != sharp; ++tries)
    {
        settled = chain.Draw(steps, 2.0f);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    CHECK(settled == sharp);
}

TEST_CASE("text node: a lane has its letters on the scene's first frame", "[gl][text]")
{
    REQUIRE_GL();
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string text = model::AddNode(graph, NodeType::Text, 0.f, 0.f);
    model::ParamsOf<model::TextParams>(*graph.Find(text)) = BigH();
    REQUIRE(model::Connect(graph, text, "viewport", 0));

    test::TestLane lane;
    const auto plan = engine::LanePlanOf(engine::CompileProgram(graph), "scene");
    REQUIRE(lane.Prepare(1, "", plan).ok);
    CHECK(lane.CentreOf(1) == Rgba{255, 0, 0, 255});
}

TEST_CASE("text node: a cut to it on a Switcher has its letters on the first frame", "[gl][text]")
{
    REQUIRE_GL();
    model::Scene scene = TwoTexts();
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", PlanOn(scene, 0)).ok);
    CHECK(lane.CentreOf(1) == Rgba{255, 0, 0, 255});

    lane.lane->SetPlan(1, PlanOn(scene, 1));
    auto frame = lane.FrameOfTick(10);
    CHECK(test::CentrePixel(frame.texture, frame.fence) == Rgba{0, 255, 255, 255});

    // Cut back, and edit the one that waits: its new letters are ready for the next cut.
    lane.lane->SetPlan(1, PlanOn(scene, 0));
    model::ParamsOf<model::TextParams>(*scene.graph.Find("text-2")).text = " "; // no ink
    lane.lane->SetPlan(1, PlanOn(scene, 0));
    lane.CentreOf(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(300)); // longer than drawing them takes
    lane.CentreOf(1);
    lane.lane->SetPlan(1, PlanOn(scene, 1));
    frame = lane.FrameOfTick(20);
    CHECK(test::CentrePixel(frame.texture, frame.fence) == Rgba{0, 0, 0, 255}); // not the old "H"
}

TEST_CASE("text node: through an effect into a preset's On top, only its ink covers the preset",
          "[gl][text]")
{
    REQUIRE_GL();
    test::TestLane lane;
    const std::string red = test::kPresets + "red.milk";
    REQUIRE(lane.Prepare(1, red, InvertedOverRed(BigH())).ok);
    const Rgba ink = lane.CentreOf(1);
    CHECK(ink[0] < 10);
    CHECK(ink[1] > 245);

    model::TextParams inTheCorner = BigH(0.1f);
    inTheCorner.anchorX = inTheCorner.anchorY = 0.0f;
    REQUIRE(lane.Prepare(2, red, InvertedOverRed(inTheCorner)).ok);
    const Rgba around = lane.CentreOf(2);
    CHECK(around[0] > 245);
    CHECK(around[1] < 10);
}

TEST_CASE("text node: an edit elsewhere in the scene keeps its letters", "[gl][text]")
{
    // A lane drops what it keeps for the nodes a new plan doesn't draw.
    const engine::LanePlan plan = InvertedOverRed(BigH());
    CHECK(engine::DrawsNode(plan, "text-1"));
    CHECK_FALSE(engine::DrawsNode(plan, "text-2"));

    const engine::RenderProgram blended = BlendedOverRed(BigH());
    CHECK(engine::DrawsNode(engine::LanePlanOf(blended, "scene"), "text-1"));
}

TEST_CASE("text node: a render waits for new letters, so they always change on the same frame",
          "[gl][text]")
{
    REQUIRE_GL();
    TextChain fresh;
    fresh.DrawLettersNow(BigH());
    const Pixels sharp = fresh.Draw(StepsOf(BigH()), 0.0f);

    TextChain render;
    render.chain.WaitForLetters(true);
    render.DrawLettersNow(BigH(0.34f));
    render.Draw(StepsOf(BigH(0.34f)), 0.0f);
    const auto steps = StepsOf(BigH());
    CHECK(render.Draw(steps, 1.0f) != sharp); // still moving
    CHECK(render.Draw(steps, 2.0f) == sharp); // the first frame at rest
}

TEST_CASE("text node: on a Blend's B, On top, A shows around the letters", "[gl][text]")
{
    REQUIRE_GL();
    model::TextParams green = BigH();
    green.red = 0.0f;
    green.green = 1.0f;
    const Rgba ink = CentreOf(BlendedOverRed(green));
    CHECK(ink[0] < 10);
    CHECK(ink[1] > 245);

    green.size = 0.1f;
    green.anchorX = green.anchorY = 0.0f; // out of the centre
    const Rgba around = CentreOf(BlendedOverRed(green));
    CHECK(around[0] > 245);
    CHECK(around[1] < 10);
}
