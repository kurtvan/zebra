// The canvas's cost badge (app/NodeCostBadge.hpp): shown over a millisecond, amber over four,
// and the preview's cost when that's the larger.

#include "app/NodeCostBadge.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::app;

TEST_CASE("cost badge: a node costing a millisecond or less gets none")
{
    CHECK_FALSE(BadgeForCosts(std::nullopt, std::nullopt));
    CHECK_FALSE(BadgeForCosts(1.0, 0.4));
}

TEST_CASE("cost badge: over a millisecond it shows, amber over four")
{
    const auto quiet = BadgeForCosts(2.5, std::nullopt);
    REQUIRE(quiet);
    CHECK(quiet->ms == 2.5);
    CHECK_FALSE(quiet->amber);
    CHECK_FALSE(quiet->preview);

    const auto loud = BadgeForCosts(4.5, std::nullopt);
    REQUIRE(loud);
    CHECK(loud->amber);
}

TEST_CASE("cost badge: a preview costing more than the live picture shows its own cost")
{
    const auto badge = BadgeForCosts(std::nullopt, 6.0);
    REQUIRE(badge);
    CHECK(badge->ms == 6.0);
    CHECK(badge->preview);
    CHECK(badge->amber);

    const auto live = BadgeForCosts(3.0, 2.0);
    REQUIRE(live);
    CHECK_FALSE(live->preview);
}

TEST_CASE("cost badge: zoomed far out only the amber warnings stay")
{
    const auto quiet = BadgeForCosts(2.5, std::nullopt);
    const auto loud = BadgeForCosts(4.5, std::nullopt);
    REQUIRE(quiet);
    REQUIRE(loud);

    CHECK(gv::app::ShowsBadgeAtZoom(*quiet, 0.6f));
    CHECK_FALSE(gv::app::ShowsBadgeAtZoom(*quiet, 0.3f));
    CHECK(gv::app::ShowsBadgeAtZoom(*loud, 0.3f));
}
