// The Speed node: model/nodes/SpeedNode.cpp, app/nodes/SpeedNode.cpp, engine/SpeedPlaces.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/SpeedPlaces.hpp"
#include "model/nodes/SpeedNode.hpp"

#include <catch2/catch_approx.hpp>

#include <cmath>

using namespace gv;
using Catch::Approx;
using model::NodeType;
using model::SpeedEnd;
using model::SpeedParams;
using model::Travel;

namespace {

/// Where `from` is after `seconds` at `speed`, in `steps` equal steps.
auto After(Travel from, double speed, double seconds, int steps, SpeedEnd end) -> Travel
{
    for (int step = 0; step < steps; ++step)
        from = model::MoveOn(from, speed, seconds / steps, end);

    return from;
}

auto SetSpeedOf(model::Node& node) -> SpeedParams&
{
    return model::ParamsOf<SpeedParams>(node);
}

/// The engine's frames for a scene: the places move on after the frame's numbers are known.
struct Live {
    auto Frame(double seconds, const std::string& node, const std::string& id = "scene") -> float
    {
        model::SignalInputs inputs;
        inputs.seconds = seconds;
        places.AddTo(id, inputs);
        inputs.previous = model::EvaluateSignals(scene.Graph(), inputs);
        places.Advance(id, scene.Graph(), inputs);

        model::SignalInputs after = inputs;
        places.AddTo(id, after);
        last = model::EvaluateSignals(scene.Graph(), after);

        return last.at(node);
    }

    test::NodeScene scene;
    engine::SpeedPlaces places;
    model::SignalValues last;
};

} // namespace

TEST_CASE("speed: a steady speed, and each ending, forwards and backwards", "[node:speed]")
{
    const auto after = [](double place, double speed, SpeedEnd end) {
        return model::MoveOn({place, false, 0.0}, speed, 1.0, end).place;
    };

    CHECK(after(0.25, 0.5, SpeedEnd::GoRound) == Approx(0.75));
    CHECK(after(0.75, 0.5, SpeedEnd::GoRound) == Approx(0.25));
    CHECK(after(0.25, -0.5, SpeedEnd::GoRound) == Approx(0.75));
    CHECK(after(0.25, 3.5, SpeedEnd::GoRound) == Approx(0.75)); // past the end four times

    CHECK(after(0.75, 0.5, SpeedEnd::ThereAndBack) == Approx(0.75));
    CHECK(after(0.25, -0.5, SpeedEnd::ThereAndBack) == Approx(0.25));
    CHECK(after(0.25, 3.5, SpeedEnd::ThereAndBack) == Approx(0.25));
    CHECK(after(0.25, -3.5, SpeedEnd::ThereAndBack) == Approx(0.75));

    CHECK(after(0.75, 0.5, SpeedEnd::Stop) == 1.0);
    CHECK(after(0.25, -0.5, SpeedEnd::Stop) == 0.0);
    CHECK(after(0.25, 4.0, SpeedEnd::Stop) == 1.0);
}

TEST_CASE("speed: one long step lands where many short ones do", "[node:speed]")
{
    for (const auto end : {SpeedEnd::GoRound, SpeedEnd::ThereAndBack, SpeedEnd::Stop})
    {
        for (const double speed : {3.7, -3.7, 0.3, -0.3})
        {
            const Travel start{0.4, false, 0.0};
            const Travel one = model::MoveOn(start, speed, 2.3, end);
            const Travel many = After(start, speed, 2.3, 997, end);

            CHECK(one.place == Approx(many.place).margin(1e-9));
            CHECK(one.turnedBack == many.turnedBack);
        }
    }
}

TEST_CASE("speed: there and back keeps its direction as the speed changes", "[node:speed]")
{
    const Travel back = model::MoveOn({}, 1.0, 1.25, SpeedEnd::ThereAndBack);
    CHECK(back.place == Approx(0.75));
    CHECK(back.turnedBack);

    // Slower: on downwards from there. Backwards: the way it came.
    CHECK(model::MoveOn(back, 0.1, 1.0, SpeedEnd::ThereAndBack).place == Approx(0.65));
    CHECK(model::MoveOn(back, -0.1, 1.0, SpeedEnd::ThereAndBack).place == Approx(0.85));
}

TEST_CASE("speed: 0 stands still exactly", "[node:speed]")
{
    for (const auto end : {SpeedEnd::GoRound, SpeedEnd::ThereAndBack, SpeedEnd::Stop})
    {
        const Travel still = model::MoveOn({0.1, true, 0.0}, 0.0, 1.0 / 60.0, end);

        CHECK(still.place == 0.1);
        CHECK(still.turnedBack);
    }
}

TEST_CASE("speed: a changing speed never jumps, and Stop backwards starts at the top",
          "[node:speed]")
{
    SpeedParams params{.speed = 0.5f};
    Travel at = model::TravelOn({}, params, 10.0);
    CHECK(at.place == 0.0);
    at = model::TravelOn(at, params, 10.5);
    CHECK(at.place == Approx(0.25));

    params.speed = -4.f;
    CHECK(model::TravelOn(at, params, 10.5).place == at.place);
    CHECK(model::TravelOn(at, params, 10.51).place == Approx(0.21));

    params.atEnd = SpeedEnd::Stop;
    CHECK(model::TravelOn({}, params, 0.0).place == 1.0);
}

TEST_CASE("speed: 30 and 60 frames a second agree, and a night is as exact as a minute",
          "[node:speed]")
{
    const Travel thirty = After({}, 0.37, 60.0, 30 * 60, SpeedEnd::GoRound);
    const Travel sixty = After({}, 0.37, 60.0, 60 * 60, SpeedEnd::GoRound);
    CHECK(thirty.place == Approx(sixty.place).margin(1e-9));

    const int frames = 8 * 3600 * 60;
    const Travel night = After({}, 0.37, 8 * 3600.0, frames, SpeedEnd::GoRound);
    const double exact = 0.37 * 8 * 3600.0;
    const double off = night.place - exact;
    CHECK(std::abs(off - std::round(off)) < 1e-6); // round the circle, so 1 is 0
}

TEST_CASE("speed: only the live scene moves, and a scene going live starts at the start",
          "[node:speed]")
{
    Live live;
    const std::string speed = live.scene.Add(NodeType::Speed);

    CHECK(live.Frame(5.0, speed) == 0.f);
    CHECK(live.Frame(6.0, speed) == Approx(0.25f));
    CHECK(live.Frame(7.0, speed, "another") == 0.f);
    CHECK(live.Frame(8.0, speed) == 0.f);
}

TEST_CASE("speed: Start again goes back as its wire turns on, not while it stays on",
          "[node:speed]")
{
    Live live;
    const std::string button = live.scene.Add(NodeType::Threshold);
    const std::string speed = live.scene.Add(NodeType::Speed);
    auto& graph = live.scene.Graph();
    const int startAgain = model::ParamIndex(live.scene.Node(speed), "startAgain");
    REQUIRE(model::Connect(graph, button, speed,
                           model::ParamInput(live.scene.Node(speed), startAgain)));
    auto press = [&](float value) {
        model::ParamsOf<model::ThresholdParams>(live.scene.Node(button)).input = value;
    };

    live.Frame(0.0, speed);
    CHECK(live.Frame(1.0, speed) == Approx(0.25f));

    press(1.f);
    CHECK(live.Frame(2.0, speed) == 0.f); // on the same frame
    CHECK(live.Frame(3.0, speed) == Approx(0.25f));

    press(0.f);
    CHECK(live.Frame(4.0, speed) == Approx(0.5f));
}

TEST_CASE("speed: a wired number moves the speed: loud is faster, silence stands still",
          "[node:speed]")
{
    test::NodeScene scene;
    const std::string speed = scene.Add(NodeType::Speed, [](model::Node& n) {
        SetSpeedOf(n).speed = 1.f;
        n.depths["speed"] = 0.25f;
    });
    const int param = model::ParamIndex(scene.Node(speed), "speed");

    CHECK(model::Modulate(scene.Node(speed), param, 0.f) == 0.f);
    CHECK(model::Modulate(scene.Node(speed), param, 0.5f) == 1.f);
    CHECK(model::Modulate(scene.Node(speed), param, 1.f) == 2.f);
}

TEST_CASE("speed: a wire into Speed changes the rate from where the place is", "[node:speed]")
{
    Live live;
    const std::string loudness = live.scene.Add(NodeType::Threshold); // 0 or 1
    const std::string speed = live.scene.Add(NodeType::Speed, [](model::Node& n) {
        SetSpeedOf(n).speed = 1.f;
        n.depths["speed"] = 0.125f;
    });
    auto& graph = live.scene.Graph();
    const int param = model::ParamIndex(live.scene.Node(speed), "speed");
    REQUIRE(
        model::Connect(graph, loudness, speed, model::ParamInput(live.scene.Node(speed), param)));

    live.Frame(0.0, speed);
    CHECK(live.Frame(0.5, speed) == Approx(0.25f)); // quiet: half a turn a second

    model::ParamsOf<model::ThresholdParams>(live.scene.Node(loudness)).input = 1.f;
    CHECK(live.Frame(0.6, speed) == Approx(0.4f)); // loud: one and a half, with no jump
}

TEST_CASE("speed: one can drive a Lissajous through two Sines without a seam", "[node:speed]")
{
    Live live;
    auto& scene = live.scene;
    const std::string speed = scene.Add(NodeType::Speed);
    const auto sine = [&](float turns) {
        const std::string id = scene.Add(NodeType::Math, [&](model::Node& n) {
            n.params =
                model::MathParams{.op = model::MathOp::Sine, .values = {0.f}, .turns = turns};
        });
        REQUIRE(model::Connect(scene.Graph(), speed, id, 0));

        return id;
    };
    const std::string across = sine(3.f);
    const std::string up = sine(2.f);

    live.Frame(0.0, speed);
    float lastAcross = live.last.at(across);
    float lastUp = live.last.at(up);

    for (int frame = 1; frame <= 9 * 60; ++frame) // more than two times round
    {
        live.Frame(frame / 60.0, speed);
        CHECK(std::abs(live.last.at(across) - lastAcross) < 0.05f);
        CHECK(std::abs(live.last.at(up) - lastUp) < 0.05f);
        lastAcross = live.last.at(across);
        lastUp = live.last.at(up);
    }
}

TEST_CASE("speed: saved and read back; a speed out of range is reported", "[node:speed]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Speed, [](model::Node& n) {
        n.params = SpeedParams{.speed = -1.5f, .atEnd = SpeedEnd::ThereAndBack};
    });
    CHECK(scene.Node(id).id == "speed-1");
    CHECK(test::RoundTrip(scene.Node(id)).params == scene.Node(id).params);
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    SetSpeedOf(scene.Node(id)).speed = 9.f;
    CHECK(test::Messages(model::ValidateGraph(scene.Graph())) ==
          std::vector<std::string>{"Speed: the speed must be between -4 and 4 turns a second."});
}
