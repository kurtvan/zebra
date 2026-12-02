#include "app/DuplicateKey.hpp"

#include <catch2/catch_test_macros.hpp>

using gv::app::DuplicateTarget;
using gv::app::KeyFocus;
using gv::app::RouteDuplicateKey;

TEST_CASE("Cmd+D duplicates what has focus")
{
    CHECK(RouteDuplicateKey(KeyFocus::NodeCanvas, true, false, false, false) == DuplicateTarget::Nodes);
    CHECK(RouteDuplicateKey(KeyFocus::SceneList, true, false, false, false) == DuplicateTarget::Scene);
    CHECK(RouteDuplicateKey(KeyFocus::Other, true, false, false, false) == DuplicateTarget::None);
}

TEST_CASE("Cmd+D does nothing while typing, without Cmd, or with other modifiers")
{
    for (KeyFocus focus : {KeyFocus::NodeCanvas, KeyFocus::SceneList, KeyFocus::Other})
    {
        CHECK(RouteDuplicateKey(focus, true, false, false, true) == DuplicateTarget::None);  // typing
        CHECK(RouteDuplicateKey(focus, false, false, false, false) == DuplicateTarget::None); // plain D
        CHECK(RouteDuplicateKey(focus, true, true, false, false) == DuplicateTarget::None);   // Shift+Cmd+D: the menu's
        CHECK(RouteDuplicateKey(focus, true, false, true, false) == DuplicateTarget::None);
    }
}
