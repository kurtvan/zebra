#include "engine/RenderPlan.hpp"
#include "engine/SwitcherClock.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using gv::engine::ClockInput;
using gv::engine::SwitcherClock;
using gv::model::IntervalUnit;
using gv::model::SwitcherParams;
using Step = SwitcherClock::Step;

namespace {

/// `seconds` on the engine clock.
auto At(double seconds) -> double
{
    return seconds;
}

auto Running(long long songPulses) -> ClockInput
{
    return {true, true, true, songPulses, songPulses};
}

auto Seconds(double seconds, bool shuffle = false) -> SwitcherParams
{
    SwitcherParams params;
    params.unit = IntervalUnit::Seconds;
    params.intervalSeconds = seconds;
    params.shuffle = shuffle;
    return params;
}

auto Counting(IntervalUnit unit, int count) -> SwitcherParams
{
    SwitcherParams params;
    params.unit = unit;
    params.intervalCount = count;
    return params;
}

} // namespace

TEST_CASE("switcher clock: goes through its inputs in order, around, skipping ones it can't use")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Seconds(10);
    clock.Start(0, At(0));
    CHECK(clock.Current() == 0);
    // Inputs 1 and 3 are free (unwired), so they aren't offered.
    const std::vector<int> inputs{0, 2, 4};
    CHECK(clock.PlanNext(params, inputs, random) == 2);
    CHECK(clock.Tick(params, true, At(10), {}) == Step::Switch);
    CHECK(clock.Current() == 2);
    CHECK(clock.Next() == -1);
    CHECK(clock.PlanNext(params, inputs, random) == 4);
    CHECK(clock.Tick(params, true, At(20), {}) == Step::Switch);
    CHECK(clock.PlanNext(params, inputs, random) == 0); // around
}

TEST_CASE("switcher clock: one input, or none, never switches")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    clock.Start(0, At(0));
    CHECK(clock.PlanNext(Seconds(1), {0}, random) == -1);
    CHECK(clock.Tick(Seconds(1), true, At(100), {}) == Step::Stay);
    CHECK(clock.PlanNext(Seconds(1), {}, random) == -1);
    CHECK(clock.Current() == 0);
}

TEST_CASE("switcher clock: shuffled, it never plays the same input twice in a row, and reaches every other")
{
    std::mt19937 random(7);
    SwitcherClock clock;
    const auto params = Seconds(1, true);
    const std::vector<int> inputs{0, 1, 2, 3};
    clock.Start(1, At(0));
    std::set<int> seen;
    for (int i = 1; i <= 200; ++i)
    {
        const int before = clock.Current();
        const int next = clock.PlanNext(params, inputs, random);
        CHECK(next != before);
        REQUIRE(clock.Tick(params, true, At(i), {}) == Step::Switch);
        seen.insert(clock.Current());
    }
    CHECK(seen == std::set<int>{0, 1, 2, 3});
}

TEST_CASE("switcher clock: the planned input stays planned until it's unwired")
{
    std::mt19937 random(3);
    SwitcherClock clock;
    clock.Start(0, At(0));
    const int planned = clock.PlanNext(Seconds(5, true), {0, 1, 2, 3}, random);
    for (int i = 0; i < 20; ++i)
        CHECK(clock.PlanNext(Seconds(5, true), {0, 1, 2, 3}, random) == planned);
    // Unwired: planned again among what's left.
    std::vector<int> left{0, 1, 2, 3};
    std::erase(left, planned);
    const int replanned = clock.PlanNext(Seconds(5, true), left, random);
    CHECK(replanned != planned);
    CHECK(replanned != 0);
}

TEST_CASE("switcher clock: seconds count from the last change, and an edited interval applies straight away")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const std::vector<int> inputs{0, 1};
    clock.Start(0, At(100));
    clock.PlanNext(Seconds(10), inputs, random);
    CHECK(clock.SecondsToNext(Seconds(10), At(104)) == 6.0);
    CHECK(clock.Tick(Seconds(10), true, At(105), {}) == Step::Stay);
    CHECK(clock.Tick(Seconds(10), true, At(110.02), {}) == Step::Switch);
    clock.PlanNext(Seconds(10), inputs, random);
    CHECK(clock.Tick(Seconds(10), true, At(119), {}) == Step::Stay);
    CHECK(clock.Tick(Seconds(2), true, At(119), {}) == Step::Switch); // shortened: due already
}

TEST_CASE("switcher clock: waits for the next input to be ready")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const std::vector<int> inputs{0, 1};
    clock.Start(0, At(0));
    clock.PlanNext(Seconds(10), inputs, random);
    CHECK(clock.Tick(Seconds(10), false, At(10), {}) == Step::Stay);
    CHECK(clock.Tick(Seconds(10), false, At(15), {}) == Step::Stay);
    CHECK(clock.Current() == 0);
    CHECK(clock.Tick(Seconds(10), true, At(16), {}) == Step::Switch);
    // The next interval counts from the change itself.
    clock.PlanNext(Seconds(10), inputs, random);
    CHECK(clock.Tick(Seconds(10), true, At(25), {}) == Step::Stay);
    CHECK(clock.Tick(Seconds(10), true, At(26), {}) == Step::Switch);
}

TEST_CASE("switcher clock: beats and bars change on bar lines and hold while the clock is stopped")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const std::vector<int> inputs{0, 1};
    clock.Start(0, At(0));
    const auto sixBeats = Counting(IntervalUnit::Beats, 6);
    clock.PlanNext(sixBeats, inputs, random);
    // Entered a moment after bar 2 (pulse 96 + 3): counts from that bar line; 6 beats round up to 2 bars.
    CHECK(clock.Tick(sixBeats, true, At(0), Running(99)) == Step::Stay);
    CHECK(clock.BeatsToNext() == (96.0 * 3 - 99) / 24);
    CHECK(clock.Tick(sixBeats, true, At(0), Running(96 * 3 - 1)) == Step::Stay);
    CHECK(clock.Tick(sixBeats, true, At(0), Running(96 * 3)) == Step::Switch);
    clock.PlanNext(sixBeats, inputs, random);
    CHECK(clock.Tick(sixBeats, true, At(0), Running(96 * 4)) == Step::Stay);
    // Stopped: nothing happens, even well past the next change.
    CHECK(clock.Tick(sixBeats, true, At(0), {true, false, true, 96 * 6, 96 * 6}) == Step::Stay);
    CHECK(clock.Tick(sixBeats, true, At(0), {}) == Step::Stay);
    CHECK(clock.Tick(sixBeats, true, At(0), Running(96 * 5)) == Step::Switch);

    // Ableton restarts from the top: the cycle anchors again; one bar changes on the next bar line.
    clock.PlanNext(Counting(IntervalUnit::Bars, 1), inputs, random);
    CHECK(clock.Tick(Counting(IntervalUnit::Bars, 1), true, At(0), Running(0)) == Step::Stay);
    CHECK(clock.Tick(Counting(IntervalUnit::Bars, 1), true, At(0), Running(96)) == Step::Switch);
}

TEST_CASE("switcher clock: before the clock runs, beats and bars have nothing to count")
{
    SwitcherClock clock;
    clock.Start(0, At(0));
    CHECK(clock.BeatsToNext() == -1.0);
    std::mt19937 random(1);
    clock.PlanNext(Counting(IntervalUnit::Bars, 1), {0, 1}, random);
    CHECK(clock.Tick(Counting(IntervalUnit::Bars, 1), true, At(1000), {}) == Step::Stay);
    CHECK(clock.Current() == 0);
}

TEST_CASE("switcher clock: a next input that misses its bar line waits for the next bar line")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto bar = Counting(IntervalUnit::Bars, 1);
    clock.Start(0, At(0));
    clock.PlanNext(bar, {0, 1}, random);
    CHECK(clock.Tick(bar, false, At(0), Running(0)) == Step::Stay);
    CHECK(clock.Tick(bar, false, At(0), Running(96)) ==
          Step::Stay); // due, not ready, still on the line
    CHECK(clock.Tick(bar, false, At(0), Running(96 + 7)) == Step::MissedBarLine);
    CHECK(clock.Tick(bar, true, At(0), Running(96 + 30)) == Step::Stay); // ready now, but mid-bar
    CHECK(clock.Tick(bar, true, At(0), Running(192)) == Step::Switch);
    CHECK(clock.Current() == 1);
}

TEST_CASE("switcher clock: a jump starts over from the input jumped to, with a whole interval")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const std::vector<int> inputs{0, 1, 2};
    clock.Start(0, At(0));
    clock.PlanNext(Seconds(10), inputs, random);
    clock.Start(2, At(8)); // jumped to input 2 at 8 s
    CHECK(clock.Current() == 2);
    CHECK(clock.Next() == -1);
    CHECK(clock.PlanNext(Seconds(10), inputs, random) == 0);
    CHECK(clock.Tick(Seconds(10), true, At(12), {}) == Step::Stay);
    CHECK(clock.Tick(Seconds(10), true, At(18), {}) == Step::Switch);
}

TEST_CASE("switcher clock: two switchers in series each keep their own time, and the plan follows both")
{
    using namespace gv;
    using model::NodeType;
    // Two videos through a video switcher, into each of two presets, through a preset switcher.
    model::Graph graph;
    const auto videos = model::AddNode(graph, NodeType::Switcher, 0, 0);
    const auto frames = model::AddNode(graph, NodeType::Switcher, 0, 0);
    std::vector<std::string> sources;
    for (const char* id : {"a", "b"})
    {
        sources.push_back(model::AddNode(graph, NodeType::VideoSource, 0, 0));
        model::ParamsOf<model::VideoSourceParams>(*graph.Find(sources.back())).source.path = id;
        model::Connect(graph, sources.back(), videos, static_cast<int>(sources.size()) - 1);
    }
    for (int i = 0; i < 2; ++i)
    {
        const auto preset = model::AddNode(graph, NodeType::MilkdropPreset, 0, 0);
        model::ParamsOf<model::MilkdropPresetParams>(*graph.Find(preset)).path = "/" + std::to_string(i) + ".milk";
        model::Connect(graph, videos, preset, 0);
        model::Connect(graph, preset, frames, i);
    }
    model::Connect(graph, frames, model::AddNode(graph, NodeType::Viewport, 0, 0), 0);
    REQUIRE(model::ValidateGraph(graph).empty());

    std::mt19937 random(1);
    SwitcherClock frameClock;
    SwitcherClock videoClock;
    frameClock.Start(0, At(0));
    videoClock.Start(0, At(0));
    const auto presetsEvery = Seconds(10);
    const auto videosEvery = Seconds(4);
    auto program = [&] {
        return engine::CompileProgram(
            graph, {{frames, frameClock.Current()}, {videos, videoClock.Current()}});
    };
    std::vector<std::pair<std::string, std::string>> seen; // preset, video, at every whole second
    for (int second = 1; second <= 12; ++second)
    {
        frameClock.PlanNext(presetsEvery, {0, 1}, random);
        videoClock.PlanNext(videosEvery, {0, 1}, random);
        frameClock.Tick(presetsEvery, true, At(second), {});
        videoClock.Tick(videosEvery, true, At(second), {});
        seen.emplace_back(program().Top()->presetPath.string(), program().source.path);
    }
    CHECK(seen[2] == std::pair<std::string, std::string>{"/0.milk", "a"});  // 3 s
    CHECK(seen[3] == std::pair<std::string, std::string>{"/0.milk", "b"});  // 4 s: the video moves on
    CHECK(seen[7] == std::pair<std::string, std::string>{"/0.milk", "a"});  // 8 s: and again
    CHECK(seen[9] == std::pair<std::string, std::string>{"/1.milk", "a"});  // 10 s: the preset moves on, the video keeps going
    CHECK(seen[11] == std::pair<std::string, std::string>{"/1.milk", "b"}); // 12 s
}

TEST_CASE("switcher clock: a held input shows as soon as it's ready, and stays")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Seconds(10);
    const std::vector<int> inputs{0, 1, 2};
    clock.Start(0, At(0));
    CHECK(clock.PlanNext(params, inputs, random) == 1);

    clock.ToggleHold(2);
    CHECK(clock.PlanNext(params, inputs, random) == 2);
    CHECK(clock.Tick(params, false, At(1), {}) == Step::Stay); // still loading: input 0 stays on
    CHECK(clock.StateAt(At(1), params, {}).passing == 0);
    CHECK(clock.StateAt(At(1), params, {}).held == 2);

    CHECK(clock.Tick(params, true, At(2), {}) == Step::Switch);
    CHECK(clock.Current() == 2);
    CHECK(clock.PlanNext(params, inputs, random) == -1);
    CHECK(clock.Tick(params, true, At(500), {}) == Step::Stay);

    const auto state = clock.StateAt(At(500), params, {});
    CHECK(state.ShareOf(2) == 1.0);
    CHECK(state.secondsToNext == -1.0); // it isn't going anywhere
}

TEST_CASE("switcher clock: resumed, it carries on from the held input after a whole interval")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Seconds(10);
    const std::vector<int> inputs{0, 1, 2};
    clock.Start(0, At(0));
    clock.ToggleHold(1);
    clock.PlanNext(params, inputs, random);
    REQUIRE(clock.Tick(params, true, At(3), {}) == Step::Switch);

    clock.ToggleHold(1); // the held one again: as Resume
    CHECK(clock.Held() == -1);
    CHECK(clock.PlanNext(params, inputs, random) == 2);
    CHECK(clock.Tick(params, true, At(100), {}) == Step::Stay);
    CHECK(clock.StateAt(At(100), params, {}).secondsToNext == 10.0);
    CHECK(clock.Tick(params, true, At(109), {}) == Step::Stay);
    CHECK(clock.Tick(params, true, At(110), {}) == Step::Switch);
    CHECK(clock.Current() == 2);
}

TEST_CASE("switcher clock: a hold doesn't wait for the beat; resumed, bars count whole again")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto bar = Counting(IntervalUnit::Bars, 1);
    const std::vector<int> inputs{0, 1, 2};
    clock.Start(0, At(0));
    clock.PlanNext(bar, inputs, random);
    CHECK(clock.Tick(bar, true, At(0), Running(0)) == Step::Stay);

    clock.ToggleHold(2);
    clock.PlanNext(bar, inputs, random);
    CHECK(clock.Tick(bar, true, At(0), Running(40)) == Step::Switch); // mid-bar
    clock.PlanNext(bar, inputs, random);
    CHECK(clock.Tick(bar, true, At(0), Running(96 * 5)) == Step::Stay);

    // Resumed in the middle of bar 6: a whole bar from the next bar line.
    clock.Resume();
    CHECK(clock.PlanNext(bar, inputs, random) == 0);
    CHECK(clock.Tick(bar, true, At(0), Running(96 * 6 + 50)) == Step::Stay);
    CHECK(clock.Tick(bar, true, At(0), Running(96 * 7)) == Step::Stay);
    CHECK(clock.Tick(bar, true, At(0), Running(96 * 8)) == Step::Switch);
}

TEST_CASE("switcher clock: a hold works while the MIDI clock is stopped")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto bar = Counting(IntervalUnit::Bars, 1);
    clock.Start(0, At(0));
    clock.ToggleHold(1);
    clock.PlanNext(bar, {0, 1}, random);
    CHECK(clock.Tick(bar, true, At(0), {}) == Step::Switch);
    CHECK_FALSE(clock.StateAt(At(0), bar, {}).waitingForClock); // it isn't waiting for anything
}

TEST_CASE("switcher clock: unwiring the held input lets go of it")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Seconds(10, true);
    clock.Start(0, At(0));
    clock.ToggleHold(2);
    clock.PlanNext(params, {0, 1, 2}, random);

    // Still on its way: the switcher carries on from what's showing, for a whole interval.
    CHECK(clock.PlanNext(params, {0, 1}, random) == 1);
    CHECK(clock.Held() == -1);
    CHECK(clock.Tick(params, true, At(50), {}) == Step::Stay);
    CHECK(clock.Tick(params, true, At(60), {}) == Step::Switch);
}

TEST_CASE("switcher clock: the last click wins, and shuffle carries on after it")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Seconds(10, true);
    const std::vector<int> inputs{0, 1, 2, 3};
    clock.Start(0, At(0));
    clock.ToggleHold(1);
    clock.PlanNext(params, inputs, random);
    clock.ToggleHold(3); // before 1 was ready
    CHECK(clock.PlanNext(params, inputs, random) == 3);
    CHECK(clock.Tick(params, true, At(1), {}) == Step::Switch);
    CHECK(clock.Current() == 3);

    clock.Resume();
    const int next = clock.PlanNext(params, inputs, random);
    CHECK(next >= 0);
    CHECK(next != 3);
}

TEST_CASE(
    "switcher clock: a picture replaced by an edit keeps the hold; entering the scene doesn't")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    clock.Start(0, At(0));
    clock.ToggleHold(1);
    clock.Restart(0, At(5));
    CHECK(clock.Held() == 1);
    CHECK(clock.PlanNext(Seconds(10), {0, 1}, random) == 1);
    clock.Start(0, At(6));
    CHECK(clock.Held() == -1);
}

TEST_CASE("switcher clock: a lone input shows with no countdown")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    clock.Start(0, At(0));
    clock.PlanNext(Seconds(10), {0}, random);
    const auto state = clock.StateAt(At(3), Seconds(10), {});
    CHECK(state.ShareOf(0) == 1.0);
    CHECK(state.secondsToNext == -1.0);
}

namespace {

/// Seconds between changes, and a fade of `fade` seconds.
auto Fading(double interval, double fade) -> SwitcherParams
{
    SwitcherParams params = Seconds(interval);
    params.fadeSeconds = fade;
    return params;
}

} // namespace

TEST_CASE("switcher clock: a fade starts when the interval ends, eases, and the interval runs on")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Fading(10, 2);
    const std::vector<int> inputs{0, 1, 2};
    const auto tick = [&](double now) {
        clock.PlanNext(params, inputs, random);
        return clock.Tick(params, true, now, {});
    };
    clock.Start(0, At(0));

    CHECK(tick(9.9) == Step::Stay);
    CHECK_FALSE(clock.IsFading());
    CHECK(tick(10) == Step::Switch);
    auto state = clock.StateAt(At(10), params, {});
    CHECK(state.passing == 1);
    CHECK(state.fadingOut == 0);
    CHECK(state.ShareOf(0) == 1.0);
    CHECK(state.ShareOf(1) == 0.0);

    tick(10.5);
    CHECK(clock.FadeMix() < 0.25); // slow at first
    tick(11);
    state = clock.StateAt(At(11), params, {});
    CHECK(std::abs(state.ShareOf(1) - 0.5) < 1e-9);
    CHECK(std::abs(state.ShareOf(0) - 0.5) < 1e-9);
    CHECK(state.ShareOf(2) == 0.0);
    CHECK(state.secondsToNext == 9.0); // from one change to the next

    tick(12);
    state = clock.StateAt(At(12), params, {});
    CHECK(state.fadingOut == -1);
    CHECK(state.ShareOf(1) == 1.0);
    CHECK(tick(20) == Step::Switch);
}

TEST_CASE("switcher clock: a fade is never longer than the interval")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Fading(4, 30);
    const std::vector<int> inputs{0, 1};
    CHECK(gv::engine::LongestFade(params) == 4.0);
    clock.Start(0, At(0));
    int changes = 0;

    // Sixty frames a second: each fade is done right when the next is due, so none is late.
    for (int frame = 1; frame <= 60 * 40; ++frame)
    {
        clock.PlanNext(params, inputs, random);
        changes += clock.Tick(params, true, At(frame / 60.0), {}) == Step::Switch ? 1 : 0;
    }

    CHECK(changes >= 9);
    CHECK(clock.PlanNext(params, inputs, random) >= 0);
}

TEST_CASE("switcher clock: without a fade a change is a cut")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Seconds(10);
    clock.Start(0, At(0));
    clock.PlanNext(params, {0, 1}, random);
    CHECK(clock.Tick(params, true, At(10), {}) == Step::Switch);
    CHECK_FALSE(clock.IsFading());
    CHECK(clock.StateAt(At(10), params, {}).ShareOf(1) == 1.0);
}

TEST_CASE("switcher clock: a fade in beats follows the tempo, and ends if the clock stops")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    auto params = Counting(IntervalUnit::Bars, 1);
    params.fadeBeats = 2.0;
    params.fadeSeconds = 50.0; // for seconds only
    CHECK(gv::engine::LongestFade(params) == 4.0);
    const std::vector<int> inputs{0, 1, 2};
    const auto tick = [&](double now, long long pulses, double bpm) {
        ClockInput midi = Running(pulses);
        midi.bpm = bpm;
        clock.PlanNext(params, inputs, random);
        return clock.Tick(params, true, now, midi);
    };
    clock.Start(0, At(0));

    CHECK(tick(0, 0, 60) == Step::Stay);
    CHECK(tick(4, 96, 60) == Step::Switch); // on the bar line
    tick(5, 120, 60);                       // a beat later: half of the two
    CHECK(std::abs(clock.FadeMix() - 0.5) < 1e-9);

    ClockInput stopped = Running(120);
    stopped.running = false;
    stopped.bpm = 60;
    CHECK(clock.Tick(params, true, At(6), stopped) == Step::Stay);
    CHECK_FALSE(clock.IsFading());
}

TEST_CASE("switcher clock: a fade waits for the next input to be ready")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Fading(10, 2);
    clock.Start(0, At(0));
    clock.PlanNext(params, {0, 1}, random);
    CHECK(clock.Tick(params, false, At(11), {}) == Step::Stay);
    CHECK_FALSE(clock.IsFading());
    CHECK(clock.StateAt(At(11), params, {}).ShareOf(0) == 1.0);
    CHECK(clock.Tick(params, true, At(11.5), {}) == Step::Switch);
    CHECK(clock.IsFading());

    // It goes on without ticks (a triggered preset is loading), and no faster when asked twice.
    clock.AdvanceFade(params, At(12.5), {});
    clock.AdvanceFade(params, At(12.5), {});
    CHECK(std::abs(clock.FadeMix() - 0.5) < 1e-9);
}

TEST_CASE("switcher clock: a click fades too, and waits for a fade that's on")
{
    std::mt19937 random(1);
    SwitcherClock clock;
    const auto params = Fading(10, 2);
    std::vector<int> inputs{0, 1, 2};
    const auto tick = [&](double now) {
        clock.PlanNext(params, inputs, random);
        return clock.Tick(params, true, now, {});
    };
    clock.Start(0, At(0));

    clock.ToggleHold(1);
    CHECK(tick(3) == Step::Switch);
    CHECK(clock.IsFading());

    clock.ToggleHold(2); // half a second into it
    CHECK(tick(3.5) == Step::Stay);
    CHECK(clock.Current() == 1);
    CHECK(tick(5) == Step::Switch);
    CHECK(clock.StateAt(At(5), params, {}).fadingOut == 1);

    inputs = {0, 1}; // unwired while it fades in: let go, and the fade still ends
    tick(6);
    CHECK(clock.Held() == -1);
    tick(7);
    CHECK_FALSE(clock.IsFading());
}
