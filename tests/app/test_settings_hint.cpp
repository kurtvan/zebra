// The line the Node settings pane shows when there isn't one node to show (SettingsHint.hpp).

#include "app/SettingsHint.hpp"

#include <catch2/catch_test_macros.hpp>

using gv::app::DescribeSettingsSelection;

TEST_CASE("node settings pane: with nothing selected it says what to do")
{
    CHECK(DescribeSettingsSelection(0) == "Select a node to see its settings here.");
}

TEST_CASE("node settings pane: with several selected it says how many")
{
    CHECK(DescribeSettingsSelection(3) == "3 nodes are selected. Select one to see its settings.");
}
