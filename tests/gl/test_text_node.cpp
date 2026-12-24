// A Text node drawn by a lane and by its video chain: its letters on the first frame, transparent
// where there's no ink (through effects too), and sharp again once a new size has settled.

#include "gl/TestLane.hpp"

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
