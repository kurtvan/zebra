// Missed display refreshes (app/RefreshMisses.hpp): each refresh that passed between two shown
// frames is blamed on the swap, the frame's work, or a late wake.

#include "app/RefreshMisses.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::app;

TEST_CASE("frames on consecutive refreshes miss none")
{
    const FrameRefreshes first{9, 10, 10};
    const FrameRefreshes second{10, 11, 11};

    CHECK(CountMissedRefreshes(first, second).Total() == 0);
}

TEST_CASE("a frame that starts waiting after a refresh but is shown on it misses none")
{
    // The refresh came while the frame worked; the wait takes it rather than the next one.
    const FrameRefreshes first{9, 10, 10};
    const FrameRefreshes late{11, 11, 11};

    CHECK(CountMissedRefreshes(first, late).Total() == 0);
}

TEST_CASE("refreshes missed are blamed on the swap, the work or the wake")
{
    const FrameRefreshes first{9, 10, 11}; // the swap ran past refresh 11

    SECTION("the swap")
    {
        const MissedRefreshes missed = CountMissedRefreshes(first, {11, 12, 12});
        CHECK(missed.swapBlocked == 1);
        CHECK(missed.busy == 0);
        CHECK(missed.wokeLate == 0);
    }

    SECTION("the swap, then the work")
    {
        const MissedRefreshes missed = CountMissedRefreshes(first, {13, 14, 14});
        CHECK(missed.swapBlocked == 1);
        CHECK(missed.busy == 2);
        CHECK(missed.Total() == 3);
    }

    SECTION("a late wake")
    {
        const MissedRefreshes missed = CountMissedRefreshes({9, 10, 10}, {10, 12, 12});
        CHECK(missed.wokeLate == 1);
        CHECK(missed.Total() == 1);
    }
}
