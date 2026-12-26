// The Smooth node: model/nodes/SmoothNode.cpp, app/nodes/SmoothNode.cpp, engine/SmoothGlides.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/SmoothGlides.hpp"
#include "model/nodes/SmoothNode.hpp"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>

using namespace gv;
using Catch::Approx;
using model::Glide;
using model::NodeType;
using model::SmoothParams;

namespace {

/// A Smooth heading for 1, from 0 at rest.
auto Rising(float timeUp, float bounce = 0.f) -> SmoothParams
{
    return {.input = 1.f, .timeUp = timeUp, .timeDown = timeUp, .bounce = bounce};
}

/// Where the glide is after `seconds` more, in `steps` equal steps.
auto After(Glide glide, const SmoothParams& params, double seconds, int steps) -> Glide
{
    const double start = glide.seconds;

    for (int step = 1; step <= steps; ++step)
        glide = model::GlideOn(glide, params, start + seconds * step / steps);

    return glide;
}

/// The engine's frames for a scene: each sees where the last one left the glides.
struct Live {
    auto Frame(double seconds, const std::string& node, std::optional<double> beats = {}) -> float
    {
        model::SignalInputs inputs;
        inputs.seconds = seconds;
        inputs.beats = beats;
        inputs.previous = last;
        glides.AddTo("scene", inputs);
        last = model::EvaluateSignals(scene.Graph(), inputs);
        glides.Advance("scene", scene.Graph(), inputs);
        return last.at(node);
    }

    test::NodeScene scene;
    engine::SmoothGlides glides;
    model::SignalValues last;
};

void SetInput(model::Node& node, float input)
{
    model::ParamsOf<SmoothParams>(node).input = input;
}

} // namespace

TEST_CASE("smooth: arrives in the time set, up and down, without overshooting", "[node:smooth]")
{
    const SmoothParams params{.input = 1.f, .timeUp = 0.5f, .timeDown = 2.f};
    Glide glide{0.0, 0.0, 0.0};
    double highest = 0.0;

    for (int frame = 1; frame <= 30; ++frame)
    {
        glide = model::GlideOn(glide, params, frame / 60.0);
        highest = std::max(highest, glide.value);
    }

    CHECK(glide.value == Approx(0.99).margin(0.001)); // half a second
    CHECK(highest <= 1.0);
    CHECK(After(Glide{}, params, 0.25, 15).value < 0.9);

    SmoothParams down = params;
    down.input = 0.f;
    CHECK(After(Glide{1.0, 0.0, 0.0}, down, 0.5, 30).value > 0.4); // still falling
    CHECK(After(Glide{1.0, 0.0, 0.0}, down, 2.0, 120).value == Approx(0.01).margin(0.001));
}

TEST_CASE("smooth: bounce swings past and back, more of it the higher it is", "[node:smooth]")
{
    double before = 1.0;

    for (float bounce : {0.3f, 0.6f, 1.f})
    {
        const SmoothParams params = Rising(1.f, bounce);
        Glide glide{};
        double highest = 0.0;

        for (int frame = 1; frame <= 60; ++frame)
        {
            glide = model::GlideOn(glide, params, frame / 60.0);
            highest = std::max(highest, glide.value);
        }

        CHECK(highest > before);
        CHECK(glide.value == Approx(1.0).margin(0.012)); // there by the time set
        before = highest;
    }
}

TEST_CASE("smooth: 30 and 60 steps a second agree, and a long step can't blow it up",
          "[node:smooth]")
{
    for (float bounce : {0.f, 0.7f})
    {
        const SmoothParams params = Rising(1.f, bounce);
        const Glide slow = After(Glide{}, params, 0.6, 18);
        const Glide fast = After(Glide{}, params, 0.6, 36);
        CHECK(slow.value == Approx(fast.value).margin(1e-9));
        CHECK(slow.speed == Approx(fast.speed).margin(1e-9));
        CHECK(After(Glide{}, params, 1000.0, 1).value == Approx(1.0));
    }
}

TEST_CASE("smooth: a target that moves half way never jumps or jerks", "[node:smooth]")
{
    SmoothParams params{.input = 1.f, .timeUp = 1.f, .timeDown = 0.3f};
    const Glide half = After(Glide{}, params, 0.3, 18);
    params.input = 0.f; // back, on the other time

    const Glide same = model::GlideOn(half, params, half.seconds);
    CHECK(same.value == half.value);
    CHECK(same.speed == half.speed);

    const Glide next = model::GlideOn(half, params, half.seconds + 1e-5);
    CHECK(next.value > half.value); // carries on the way it was going
    CHECK(next.speed == Approx(half.speed).epsilon(0.01));
}

TEST_CASE("smooth: time 0 follows at once; no glide yet starts on the input, at rest",
          "[node:smooth]")
{
    const Glide at = model::GlideOn(Glide{0.2, 3.0, 1.0}, Rising(0.f), 1.0);
    CHECK(at.value == 1.0);
    CHECK(at.speed == 0.0);

    const Glide first = model::GlideOn(std::nullopt, Rising(1.f), 5.0);
    CHECK(first.value == 1.0);
    CHECK(first.speed == 0.0);
}

TEST_CASE("smooth: goes round takes the short way, forwards on Time up, and stays from 0 to 1",
          "[node:smooth]")
{
    const SmoothParams forwards{.input = 0.1f, .timeUp = 1.f, .timeDown = 0.f, .goesRound = true};
    Glide glide{0.9, 0.0, 0.0};

    for (int frame = 1; frame <= 60; ++frame)
    {
        glide = model::GlideOn(glide, forwards, frame / 60.0);
        CHECK(glide.value >= 0.0);
        CHECK(glide.value < 1.0);
        CHECK((glide.value > 0.89 || glide.value < 0.11)); // never back through the middle
    }

    CHECK(glide.value == Approx(0.1).margin(0.003));

    const SmoothParams halfWay{.input = 0.5f, .timeUp = 1.f, .timeDown = 0.f, .goesRound = true};
    CHECK(After(Glide{}, halfWay, 0.2, 12).speed > 0.0); // as short both ways: forwards
}

TEST_CASE("smooth: follows the number wired in on the same frame, and only the live scene glides",
          "[node:smooth]")
{
    Live live;
    const std::string smooth = live.scene.Add(NodeType::Smooth, [](model::Node& n) {
        SetInput(n, 0.25f);
        model::ParamsOf<SmoothParams>(n).timeUp = 1.f;
    });
    CHECK(live.Frame(0.0, smooth) == 0.25f); // the scene's first frame: on its input

    SetInput(live.scene.Node(smooth), 0.75f);
    const float moving = live.Frame(0.1, smooth);
    CHECK(moving > 0.25f); // no frame of lag
    CHECK(moving < 0.75f);

    model::SignalInputs inputs;
    live.glides.AddTo("another scene", inputs);
    CHECK(inputs.glides.empty());
}

TEST_CASE("smooth: a Counter's quarters turn a Camera a smooth quarter turn on each beat",
          "[node:smooth]")
{
    Live live;
    auto& scene = live.scene;
    const std::string beat = scene.Add(NodeType::Lfo); // stands in for a beat: one pulse a second
    auto& pulse = model::ParamsOf<model::LfoParams>(scene.Node(beat));
    pulse.shape = model::LfoShape::Square;
    pulse.periodSeconds = 1.0;
    const std::string counter = scene.Add(NodeType::Logic, [](model::Node& n) {
        n.params = model::LogicParams{.op = model::LogicOp::Counter, .values = {0.f}, .count = 4};
    });
    const std::string quarters = scene.Add(NodeType::Math, [](model::Node& n) {
        n.params = model::MathParams{.op = model::MathOp::Multiply, .values = {0.f, 0.75f, 1.f}};
    });
    const std::string smooth = scene.Add(NodeType::Smooth, [](model::Node& n) {
        n.params = SmoothParams{.timeUp = 0.35f, .timeDown = 0.35f, .goesRound = true};
    });
    const std::string camera = scene.Add(NodeType::Camera);
    auto& graph = scene.Graph();
    REQUIRE(model::Connect(graph, beat, counter, 0));
    REQUIRE(model::Connect(graph, counter, quarters, 0));
    REQUIRE(model::Connect(graph, quarters, smooth, 0));
    const int turn = model::ParamIndex(scene.Node(camera), "turn");
    REQUIRE(model::Connect(graph, smooth, camera, model::ParamInput(scene.Node(camera), turn)));

    float before = live.Frame(0.0, smooth);
    double turned = 0.0;

    for (int frame = 1; frame <= 8 * 60; ++frame)
    {
        const float now = live.Frame(frame / 60.0, smooth);
        double step = now - before;
        step -= std::floor(step + 0.5);
        CHECK(step >= -1e-6); // always the same way round
        CHECK(step < 0.03);   // and never jumping
        turned += step;
        before = now;
    }

    CHECK(turned == Approx(2.0).margin(0.26)); // a quarter a pulse, eight pulses
    const model::Node moved = model::ModulatedNode(graph, scene.Node(camera), live.last);
    CHECK(model::ParamsOf<model::CameraParams>(moved).turn ==
          Approx((before - 0.5f) * 360.f).margin(0.01));
}

TEST_CASE("smooth: saved and read back; settings out of range are reported", "[node:smooth]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Smooth, [](model::Node& n) {
        n.params = SmoothParams{0.2f, 1.5f, 0.25f, 0.4f, true};
    });
    CHECK(scene.Node(id).id == "smooth-1");
    CHECK(test::RoundTrip(scene.Node(id)).params == scene.Node(id).params);
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    model::ParamsOf<SmoothParams>(scene.Node(id)).timeUp = 9.f;
    CHECK(test::Messages(model::ValidateGraph(scene.Graph())) ==
          std::vector<std::string>{"Smooth: the time up must be between 0 and 5 seconds."});
}
