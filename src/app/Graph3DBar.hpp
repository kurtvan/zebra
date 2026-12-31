#pragma once

// The buttons of the bar beside what's selected in the 3D graph. What they do is
// Graph3DSelection's, as for the keys, and Graph3DControls puts the bar in its place.

#include "graphview/Wishes.hpp"

#include <optional>
#include <vector>

namespace gv::app {

/// A button for each, side by side. Returns the one that was pressed.
auto DrawBarButtons(const std::vector<graphview::PickedAct>& acts)
    -> std::optional<graphview::PickedAct>;

} // namespace gv::app
