#include "engine/PresetClock.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using gv::engine::PresetClock;

namespace {

// Never dereferenced: the clock only keys on the handle.
auto Handle(std::uintptr_t n) -> projectm_handle
{
    return reinterpret_cast<projectm_handle>(n);
}

} // namespace

TEST_CASE("A preset's frame time counts from when it was created", "[preset-clock]")
{
    PresetClock clock;
    clock.Start(Handle(1), 10.0);
    clock.Start(Handle(2), 12.5);

    CHECK(clock.FrameTime(Handle(1), 10.0) == Catch::Approx(0.0));
    CHECK(clock.FrameTime(Handle(1), 11.25) == Catch::Approx(1.25));
    CHECK(clock.FrameTime(Handle(2), 13.0) == Catch::Approx(0.5));
}

TEST_CASE("A stepped clock moves a preset exactly one step a frame", "[preset-clock]")
{
    PresetClock clock;
    clock.Start(Handle(1), 2.0);
    for (int frame = 1; frame <= 60; ++frame)
        CHECK(clock.FrameTime(Handle(1), 2.0 + frame / 60.0) == Catch::Approx(frame / 60.0));
}

TEST_CASE("A preset's frame time never runs before it was created", "[preset-clock]")
{
    PresetClock clock;
    clock.Start(Handle(1), 5.0);
    CHECK(clock.FrameTime(Handle(1), 4.0) == 0.0);
}

TEST_CASE("A preset the clock doesn't know keeps projectM's own clock", "[preset-clock]")
{
    PresetClock clock;
    CHECK(clock.FrameTime(Handle(1), 3.0) < 0.0);

    clock.Start(Handle(1), 1.0);
    clock.Forget(Handle(1));
    CHECK(clock.FrameTime(Handle(1), 3.0) < 0.0);

    clock.Start(Handle(1), 2.0); // a new instance at a reused address starts afresh
    CHECK(clock.FrameTime(Handle(1), 3.0) == Catch::Approx(1.0));
}
