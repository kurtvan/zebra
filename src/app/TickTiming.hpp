#pragma once

// When the engine ticks in each window frame: just in time for the display's next refresh, so the
// audio and signals the tick reads are as fresh as they can be when its frame reaches the screen.
// Pure, with times passed in on the profiler's clock (ns); App::WaitToTickJustInTime sleeps.
// Tested in tests/app/test_tick_timing.cpp.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace gv::app {

/// Learns the display's refresh period from the refreshes seen, and says when the next one comes.
class RefreshClock
{
public:
    static constexpr std::uint64_t kSixtyHzNs = 16'666'667;

    /// Refresh number `count` arrived at `arrivedNs`.
    void NoteRefresh(std::uint64_t count, std::uint64_t arrivedNs)
    {
        const bool newer =
            m_lastArrivedNs != 0 && count > m_lastCount && arrivedNs > m_lastArrivedNs;

        if (newer)
            LearnPeriod((arrivedNs - m_lastArrivedNs) / (count - m_lastCount));

        m_lastCount = count;
        m_lastArrivedNs = arrivedNs;
    }

    /// When the first refresh after `nowNs` arrives; `nowNs` itself before any was seen.
    auto NextAfter(std::uint64_t nowNs) const -> std::uint64_t
    {
        if (m_lastArrivedNs == 0 || nowNs < m_lastArrivedNs)
            return nowNs;

        const std::uint64_t periodsPassed = (nowNs - m_lastArrivedNs) / m_periodNs + 1;
        return m_lastArrivedNs + periodsPassed * m_periodNs;
    }

    auto PeriodNs() const -> std::uint64_t
    {
        return m_periodNs;
    }

private:
    /// Periods outside these bounds are a stalled or restarted display link, not a refresh rate.
    static constexpr std::uint64_t kShortestPeriodNs = 4'000'000;
    static constexpr std::uint64_t kLongestPeriodNs = 50'000'000;

    void LearnPeriod(std::uint64_t periodNs)
    {
        const bool plausible = periodNs >= kShortestPeriodNs && periodNs <= kLongestPeriodNs;
        if (!plausible)
            return;

        m_periodNs = (m_periodNs * 7 + periodNs) / 8;
    }

    std::uint64_t m_periodNs{kSixtyHzNs};
    std::uint64_t m_lastCount{0};
    std::uint64_t m_lastArrivedNs{0};
};

/// When to start a tick so its window frame is ready to swap just before the refresh it's for:
/// the slow end of recent ticks (start to ready) plus a margin. The lane's GPU work overlaps the
/// window's drawing, and a GPU that falls behind slows that drawing, so it's counted in "ready".
class TickScheduler
{
public:
    static constexpr std::size_t kTicksRemembered = 60;
    static constexpr double kMarginMs = 3.0;

    /// A tick took `ms` from its start until its window frame was ready to swap.
    void NoteTickReady(double ms)
    {
        m_recentMs[m_next] = ms;
        m_next = (m_next + 1) % kTicksRemembered;
        m_count = std::min(m_count + 1, kTicksRemembered);
    }

    /// How long before the refresh to start the tick.
    auto BudgetMs() const -> double
    {
        if (m_count == 0)
            return 0.0;

        return SlowTickMs() + kMarginMs;
    }

    /// When to start the tick for the refresh at `refreshNs`. 0 (start now) until a tick has
    /// been measured, or when the budget is longer than the time left.
    auto StartNs(std::uint64_t refreshNs) const -> std::uint64_t
    {
        if (m_count == 0)
            return 0;

        const auto budgetNs = static_cast<std::uint64_t>(BudgetMs() * 1e6);
        return refreshNs > budgetNs ? refreshNs - budgetNs : 0;
    }

private:
    /// One recent tick in ten is slower than this: rare hitches (a busy GPU, a job on the lane)
    /// don't move every tick earlier.
    auto SlowTickMs() const -> double
    {
        auto recent = m_recentMs;
        const auto end = recent.begin() + static_cast<std::ptrdiff_t>(m_count);
        const auto slow = recent.begin() + static_cast<std::ptrdiff_t>(m_count * 9 / 10);

        std::nth_element(recent.begin(), slow, end);
        return *slow;
    }

    std::array<double, kTicksRemembered> m_recentMs{};
    std::size_t m_next{0};
    std::size_t m_count{0};
};

} // namespace gv::app
