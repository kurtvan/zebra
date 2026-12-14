#pragma once

// Why the editor window missed a display refresh: from each frame's refresh counts, which part
// of the frame a passing refresh fell in. Pure, tested in tests/app/test_refresh_misses.cpp;
// WindowSwap feeds it and reports the totals to the metrics.

#include <algorithm>
#include <cstdint>

namespace gv::app {

/// The display's refresh count at three moments of one frame.
struct FrameRefreshes {
    std::uint64_t waitStarted{0}; //!< The newest refresh when the frame began waiting.
    std::uint64_t shownOn{0};     //!< The refresh it woke on and swapped after.
    std::uint64_t swapEnded{0};   //!< The newest refresh when its swap returned.
};

/// Refreshes that passed with no new frame, by where the time went.
struct MissedRefreshes {
    int busy{0};        //!< The frame's own work (events, engine, drawing) ran past one.
    int swapBlocked{0}; //!< The swap itself waited past one.
    int wokeLate{0};    //!< The wait woke after a later refresh than the one it waited for.

    auto Total() const -> int
    {
        return busy + swapBlocked + wokeLate;
    }
};

/// The refreshes missed between `previous` and `next`, the frame shown after it: those that
/// passed between the two frames' refreshes. Each is blamed on what the editor was doing when it
/// came: still swapping `previous`, working on `next`, or not yet awake from waiting.
inline auto CountMissedRefreshes(const FrameRefreshes& previous, const FrameRefreshes& next)
    -> MissedRefreshes
{
    const auto passedBetween = [](std::uint64_t from, std::uint64_t to) {
        return to > from ? static_cast<int>(to - from) : 0;
    };

    const int total = passedBetween(previous.shownOn + 1, next.shownOn);
    const int duringSwap = passedBetween(previous.shownOn, previous.swapEnded);
    const int duringWork = passedBetween(previous.swapEnded, next.waitStarted);

    MissedRefreshes missed;
    missed.swapBlocked = std::min(total, duringSwap);
    missed.busy = std::min(total - missed.swapBlocked, duringWork);
    missed.wokeLate = total - missed.swapBlocked - missed.busy;
    return missed;
}

} // namespace gv::app
