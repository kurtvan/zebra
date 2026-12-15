// When the engine ticks in each window frame (app/TickTiming.hpp): the display's refresh period
// learned from refreshes seen, and a tick started just in time for the next refresh.

#include "app/TickTiming.hpp"

#include <catch2/catch_test_macros.hpp>

using gv::app::RefreshClock;
using gv::app::TickScheduler;

namespace {

constexpr std::uint64_t kMs = 1'000'000;

} // namespace

TEST_CASE("the refresh clock predicts the next refresh from the period it learned")
{
    RefreshClock clock;
    CHECK(clock.NextAfter(50 * kMs) == 50 * kMs); // nothing seen yet: now

    clock.NoteRefresh(1, 100 * kMs);
    clock.NoteRefresh(3, 120 * kMs); // a refresh missed: 10 ms apart
    for (std::uint64_t i = 4; i < 40; ++i)
        clock.NoteRefresh(i, 120 * kMs + (i - 3) * 10 * kMs);

    const std::uint64_t lastNs = 120 * kMs + 36 * 10 * kMs;
    CHECK(clock.PeriodNs() > 9 * kMs);
    CHECK(clock.PeriodNs() < 11 * kMs);
    CHECK(clock.NextAfter(lastNs + 3 * kMs) == lastNs + clock.PeriodNs());
    CHECK(clock.NextAfter(lastNs + clock.PeriodNs() + kMs) == lastNs + 2 * clock.PeriodNs());
}

TEST_CASE("the refresh clock ignores a stalled display's gap as a period")
{
    RefreshClock clock;
    clock.NoteRefresh(1, 100 * kMs);
    clock.NoteRefresh(2, 900 * kMs);

    CHECK(clock.PeriodNs() == RefreshClock::kSixtyHzNs);
}

TEST_CASE("a tick starts a slow recent tick and a margin before the refresh")
{
    TickScheduler scheduler;
    CHECK(scheduler.StartNs(100 * kMs) == 0); // nothing measured: start now

    scheduler.NoteTickReady(3.0);
    scheduler.NoteTickReady(5.0);
    scheduler.NoteTickReady(2.0);

    CHECK(scheduler.BudgetMs() == 5.0 + TickScheduler::kMarginMs);
    CHECK(scheduler.StartNs(100 * kMs) == 92 * kMs);
    CHECK(scheduler.StartNs(5 * kMs) == 0); // no time left: start now
}

TEST_CASE("one tick in ten may be slower than the budget")
{
    TickScheduler scheduler;
    for (int i = 0; i < 20; ++i)
        scheduler.NoteTickReady(i % 10 == 0 ? 15.0 : 2.0);

    CHECK(scheduler.BudgetMs() == 15.0 + TickScheduler::kMarginMs);

    scheduler.NoteTickReady(2.0); // now one in 21
    CHECK(scheduler.BudgetMs() == 2.0 + TickScheduler::kMarginMs);
}

TEST_CASE("a slow tick is forgotten once enough faster ones follow")
{
    TickScheduler scheduler;
    scheduler.NoteTickReady(12.0);

    for (std::size_t i = 0; i < TickScheduler::kTicksRemembered; ++i)
        scheduler.NoteTickReady(2.0);

    CHECK(scheduler.BudgetMs() == 2.0 + TickScheduler::kMarginMs);
}
