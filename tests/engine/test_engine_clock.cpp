// The engine clock (engine/EngineClock.hpp): live or stepped frame by frame, and what reads it — signals, ISF
// time and switcher intervals — giving the same answers either way.
#include "engine/EngineClock.hpp"
#include "engine/SwitcherClock.hpp"
#include "nodes/NodeTestKit.hpp"

#include "model/nodes/LfoNode.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>
#include <set>
#include <vector>

using namespace gv;
using engine::EngineClock;
using engine::ShaderTime;
using engine::SwitcherClock;

namespace {

/// A scene with two LFOs counting seconds (no MIDI clock): a sine every 2 s and a saw every 0.3 s.
struct LfoScene
{
    test::NodeScene scene;
    LfoScene()
    {
        for (const double period : {2.0, 0.3})
        {
            scene.Add(model::NodeType::Lfo, [&](model::Node& node) {
                auto& params = model::ParamsOf<model::LfoParams>(node);
                params.shape = period == 2.0 ? model::LfoShape::Sine : model::LfoShape::Saw;
                params.periodSeconds = period;
            });
        }
    }
    auto At(const EngineClock& clock) -> model::SignalValues
    {
        model::SignalInputs inputs;
        inputs.seconds = clock.Seconds();
        return model::EvaluateSignals(scene.Graph(), inputs);
    }
};

auto EverySeconds(double seconds, bool shuffle = false) -> model::SwitcherParams
{
    model::SwitcherParams params;
    params.unit = model::IntervalUnit::Seconds;
    params.intervalSeconds = seconds;
    params.shuffle = shuffle;
    return params;
}

/// What a running switcher does on one tick: the input passing after it.
auto TickSwitcher(SwitcherClock& switcher, const model::SwitcherParams& params, double now, std::mt19937& random) -> int
{
    switcher.PlanNext(params, {0, 1, 2, 3}, random);
    switcher.Tick(params, true, now, {});
    return switcher.Current();
}

} // namespace

TEST_CASE("engine clock: 60 steps of 1/60 s give the same signals, ISF time and switcher changes as 1 s live")
{
    double wall = 1000.0;
    auto live = EngineClock::Live([&] { return wall; });
    auto stepped = EngineClock::Stepped();
    CHECK(live.IsLive());
    CHECK_FALSE(stepped.IsLive());
    LfoScene lfos;
    std::mt19937 random(1);
    const auto params = EverySeconds(1.0);

    // Stepped: tick 0 at 0 s, then 60 steps.
    SwitcherClock steppedSwitcher;
    steppedSwitcher.Start(0, stepped.Seconds());
    ShaderTime steppedShader;
    steppedShader.Restart(stepped.Seconds());
    int switchedAt = -1;
    for (int step = 1; step <= 60; ++step)
    {
        stepped.Advance(1.0 / 60.0);
        steppedShader.Advance(stepped.Seconds());
        if (TickSwitcher(steppedSwitcher, params, stepped.Seconds(), random) != 0 && switchedAt < 0)
            switchedAt = step;
    }
    CHECK(stepped.Frame() == 60);
    CHECK(stepped.Seconds() == 1.0);
    CHECK(switchedAt == 60); // on the step that reaches 1 s, not a frame early or late

    // Live (simulated): uneven frames that add up to the same second.
    SwitcherClock liveSwitcher;
    liveSwitcher.Start(0, live.Seconds());
    ShaderTime liveShader;
    liveShader.Restart(live.Seconds());
    bool switchedEarly = false;
    for (const double frame : {0.0171, 0.0158, 0.2, 0.33, 0.0166})
    {
        wall += frame;
        live.Advance();
        liveShader.Advance(live.Seconds());
        switchedEarly = switchedEarly || TickSwitcher(liveSwitcher, params, live.Seconds(), random) != 0;
    }
    wall = 1001.0;
    live.Advance(123.0); // live ignores the step
    liveShader.Advance(live.Seconds());
    const int liveInput = TickSwitcher(liveSwitcher, params, live.Seconds(), random);
    CHECK_FALSE(switchedEarly);
    CHECK(live.Seconds() == 1.0);

    CHECK(lfos.At(live) == lfos.At(stepped));
    CHECK(liveShader.Time() == steppedShader.Time());
    CHECK(steppedShader.Delta() == stepped.Delta());
    CHECK(liveInput == steppedSwitcher.Current());
    CHECK(liveInput == 1);
}

TEST_CASE("engine clock: two stepped runs give identical signal values and switcher changes")
{
    const auto run = [] {
        auto clock = EngineClock::Stepped();
        LfoScene lfos;
        std::mt19937 random(7);
        SwitcherClock switcher;
        switcher.Start(0, clock.Seconds());
        std::vector<model::SignalValues> signals;
        std::vector<int> inputs;
        for (int frame = 0; frame < 600; ++frame)
        {
            signals.push_back(lfos.At(clock));
            inputs.push_back(TickSwitcher(switcher, EverySeconds(0.7, true), clock.Seconds(), random));
            clock.Advance(1.0 / 30.0);
        }
        return std::make_pair(signals, inputs);
    };
    const auto first = run();
    const auto second = run();
    CHECK(first.first == second.first);
    CHECK(first.second == second.second);
    // The LFOs did move, and the switcher did change.
    CHECK(first.first.front() != first.first[7]);
    CHECK(std::set<int>(first.second.begin(), first.second.end()).size() > 2);
}

TEST_CASE("engine clock: a timed span takes exactly its length in steps, however many follow each other")
{
    for (const int fps : {24, 25, 30, 60})
    {
        for (const double length : {0.1, 0.5, 0.7, 1.3, 2.0, 4.1})
        {
            auto clock = EngineClock::Stepped();
            const double start = clock.Seconds();
            int steps = 0;
            while (!engine::Reached(clock.Seconds(), start, length))
            {
                clock.Advance(1.0 / fps);
                steps++;
            }
            INFO(fps << " fps, " << length << " s");
            // The first frame at or after its end: exactly length * fps when that's whole (0.7 s is 42 frames at
            // 60 fps, never 41 or 43), else rounded up (0.1 s at 24 fps is 2.4 frames: it ends on the third).
            CHECK(steps == static_cast<int>(std::ceil(length * fps - 1e-6)));
        }
    }

    // A switcher every 0.7 s at 60 fps changes every 42 frames, with no drift over a minute of changes.
    auto clock = EngineClock::Stepped();
    std::mt19937 random(1);
    SwitcherClock switcher;
    switcher.Start(0, 0.0);
    int last = switcher.Current();
    std::vector<long long> changes;
    for (int frame = 0; frame < 60 * 60; ++frame)
    {
        clock.Advance(1.0 / 60.0);
        const int now = TickSwitcher(switcher, EverySeconds(0.7), clock.Seconds(), random);
        if (now != last)
            changes.push_back(clock.Frame());
        last = now;
    }
    REQUIRE(changes.size() == 85);
    for (size_t i = 0; i < changes.size(); ++i)
        CHECK(changes[i] == 42 * static_cast<long long>(i + 1));
}

TEST_CASE("engine clock: stepped time moves only by its steps, in whole flicks")
{
    auto clock = EngineClock::Stepped();
    CHECK(clock.Seconds() == 0.0);
    CHECK(clock.Frame() == 0);
    clock.Advance(-1.0);
    CHECK(clock.Seconds() == 0.0);
    CHECK(clock.Frame() == 1);
    for (int i = 0; i < 48000; ++i)
        clock.Advance(1.0 / 48000.0); // one second of samples
    CHECK(clock.Seconds() == 1.0);
    clock.Advance(0.5);
    CHECK(clock.Delta() == 0.5);
    CHECK(clock.Seconds() == 1.5);

    // ISF TIME starts again on entry; TIMEDELTA is 0 only on the lane's very first frame.
    ShaderTime shader;
    shader.Advance(1.0);
    CHECK(shader.Delta() == 0.0);
    shader.Advance(1.25);
    CHECK(shader.Delta() == 0.25);
    shader.Restart(2.0);
    CHECK(shader.Time() == 0.0);
    shader.Advance(2.5);
    CHECK(shader.Time() == 0.5);
    CHECK(shader.Delta() == 0.5);
}
