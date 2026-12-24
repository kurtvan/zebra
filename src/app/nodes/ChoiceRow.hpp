// The row of an input its node chooses between (a switcher's): a marker and a bar for how much of the
// picture it is, its label, and what a click on it was. Apart from the canvas, so the tests can
// click it too.
#pragma once

#include "app/nodes/NodeUi.hpp"

namespace gv::app {

/// Draws `spec` (InputSpec::choice) from the cursor, `width` wide and `height` high. Its label is dim
/// when a wire being dragged can't go there (not `accepts`).
auto DrawChoiceRow(const InputSpec& spec, float width, float height, bool accepts) -> RowClick;

} // namespace gv::app
