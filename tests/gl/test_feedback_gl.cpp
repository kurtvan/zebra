// What a Feedback node draws on a lane (engine/KeptPicture, VideoChain::KeepPicture): its input one
// frame later, trails that get all the way to black, and a loop that can't run away.

#include "engine/VideoChain.hpp"
#include "gl/TestLane.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <limits>
#include <vector>

using namespace gv;
using model::NodeType;

namespace {

/// A red preset through an Opacity a signal moves ("light": how much of it there is this frame),
/// into a Feedback that a test wires up further.
struct FeedbackPatch {
    FeedbackPatch()
    {
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        const std::string preset = Add(NodeType::MilkdropPreset);
        const std::string signal = Add(NodeType::Lfo);
        model::ParamsOf<model::MilkdropPresetParams>(*graph.Find(preset)).path =
            test::kPresets + "red.milk";
        SetOpacity(light, 0.5f); // in the middle, the signal is the opacity
        Connect(preset, light, 0);
        Connect(signal, light, model::ParamInput(*graph.Find(light), 0));
        lightSignal = signal;
    }

    auto Add(NodeType type) -> std::string
    {
        return model::AddNode(graph, type, 0.f, 0.f);
    }

    void Connect(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(graph, from, to, input));
    }

    void SetOpacity(const std::string& node, float opacity)
    {
        graph.Find(node)->params = model::OpacityParams{opacity};
    }

    /// What the Feedback gives, `fade` of it, goes under the light and back in.
    void WireTrail(float fade, model::BlendMode mode)
    {
        const std::string opacity = Add(NodeType::Opacity);
        const std::string blend = Add(NodeType::Blend);
        SetOpacity(opacity, fade);
        graph.Find(blend)->params = model::BlendParams{mode, 1.f};
        Connect(feedback, opacity, 0);
        Connect(opacity, blend, 0);
        Connect(light, blend, 1);
        Connect(blend, feedback, 0);
        Connect(blend, "viewport", 0);
    }

    auto Plan() const -> engine::LanePlan
    {
        REQUIRE(model::ValidateGraph(graph).empty());
        return engine::LanePlanOf(engine::CompileProgram(graph), "scene");
    }

    model::Graph graph;
    std::string light = Add(NodeType::Opacity);
    std::string feedback = Add(NodeType::Feedback);
    std::string lightSignal;
};

/// `patch` live on a lane, a frame at a time.
struct LivePatch {
    explicit LivePatch(const FeedbackPatch& patch)
        : signal(patch.lightSignal)
    {
        REQUIRE(lane.Prepare(1, "", patch.Plan()).ok);
        lane.lane->SetLive(1);
    }

    /// How red the next frame is, 0..255, with this much light in it.
    auto RedWith(float light) -> int
    {
        const auto frame =
            lane.FrameOfTick(tick, static_cast<double>(tick) / 60.0, {{signal, light}});
        ++tick;
        return test::CentrePixel(frame.texture, frame.fence)[0];
    }

    test::TestLane lane;
    std::string signal;
    long long tick{0};
};

} // namespace

TEST_CASE("feedback: each frame shows its input from the frame before, the first one nothing",
          "[gl][feedback]")
{
    REQUIRE_GL();
    FeedbackPatch patch;
    patch.Connect(patch.light, patch.feedback, 0);
    patch.Connect(patch.feedback, "viewport", 0);
    LivePatch live(patch);

    CHECK(live.RedWith(1.f) == 0);
    CHECK(live.RedWith(0.f) > 250);
    CHECK(live.RedWith(0.5f) == 0);
    CHECK(std::abs(live.RedWith(1.f) - 128) <= 3);
    CHECK(live.RedWith(0.f) > 250);
}

TEST_CASE("feedback: a trail fades all the way to black, through an ISF shader too",
          "[gl][feedback]")
{
    REQUIRE_GL();
    FeedbackPatch patch;
    patch.WireTrail(0.9f, model::BlendMode::OnTop);

    if (GENERATE(false, true))
    {
        const std::string shader = patch.Add(NodeType::IsfShader);
        model::ParamsOf<model::IsfShaderParams>(*patch.graph.Find(shader)).path =
            std::string(GV_TEST_FIXTURES_DIR) + "/isf/passthrough.fs";
        const std::string blend = patch.graph.Upstream("viewport", 0)->id;
        patch.Connect(blend, shader, 0);
        patch.Connect(shader, patch.feedback, 0);
    }

    LivePatch live(patch);
    CHECK(live.RedWith(1.f) > 250);
    CHECK(std::abs(live.RedWith(0.f) - 230) <= 3);

    int red = 0;
    for (int frame = 0; frame < 80; ++frame)
        red = live.RedWith(0.f);

    CHECK(red == 0); // bytes stop at 5, where 0.9 of it rounds back up
}

TEST_CASE("feedback: a loop that adds up stops at white, and fades as soon as it's fed less",
          "[gl][feedback]")
{
    REQUIRE_GL();
    FeedbackPatch patch;
    patch.WireTrail(0.5f, model::BlendMode::Add);
    LivePatch live(patch);

    for (int frame = 0; frame < 20; ++frame)
        live.RedWith(1.f);

    CHECK(live.RedWith(1.f) > 250);
    CHECK(std::abs(live.RedWith(0.f) - 128) <= 3);
}

TEST_CASE("feedback: an edit while it's live keeps its picture", "[gl][feedback]")
{
    REQUIRE_GL();
    FeedbackPatch patch;
    patch.WireTrail(1.f, model::BlendMode::OnTop);
    LivePatch live(patch);
    live.RedWith(1.f);
    CHECK(live.RedWith(0.f) > 250);

    const std::string contrast = patch.Add(NodeType::Contrast);
    patch.Connect(patch.graph.Upstream("viewport", 0)->id, contrast, 0);
    patch.Connect(contrast, "viewport", 0);
    live.lane.lane->SetPlan(1, patch.Plan());

    CHECK(live.RedWith(0.f) > 250);
}

TEST_CASE("feedback: what isn't a number, or is past white, doesn't stay in the loop",
          "[gl][feedback]")
{
    REQUIRE_GL();
    constexpr float kInfinity = std::numeric_limits<float>::infinity();
    constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
    using Pixel = std::array<float, 4>;

    const auto shown = [](const Pixel& kept) {
        engine::VideoChain chain;
        engine::IsfNodeBuffers buffers;
        engine::TargetStack targets(engine::TexelFormat::HalfFloats);
        const engine::RenderTarget target = targets.Take(4, 4);

        glBindFramebuffer(GL_FRAMEBUFFER, buffers.kept["feedback"].ThisFrame(4, 4).fbo);
        glClearBufferfv(GL_COLOR, 0, kept.data());
        buffers.kept["feedback"].EndFrame();

        chain.RunSteps(0, {{.feedback = engine::FeedbackStep{"feedback"}}}, {}, buffers, {}, target,
                       {}, 4, 4);

        Pixel pixel{};
        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
        glReadPixels(1, 1, 1, 1, GL_RGBA, GL_FLOAT, pixel.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return pixel;
    };

    CHECK(shown({kInfinity, 5.f, -1.f, 1.f}) == Pixel{1.f, 1.f, 0.f, 1.f});
    CHECK(shown({kNan, 0.5f, 0.5f, 1.f}) == Pixel{0.f, 0.f, 0.f, 0.f});
}
