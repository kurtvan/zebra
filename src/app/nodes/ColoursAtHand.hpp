// Colours to pick again with a click, in the colour picker (ColourPicker.hpp): those used lately,
// and those the scene has already.
#pragma once

#include "app/nodes/NodeUi.hpp"
#include "model/Colour.hpp"

#include <optional>
#include <vector>

namespace gv::app {

/// Not saved: the ones used lately are this session's.
struct ColoursAtHand {
    std::vector<model::Rgb> lately;  //!< The newest first.
    std::vector<model::Rgb> inScene; //!< As the last edit left it: they'd jump about in a drag.
};

/// Puts `colour` first in `lately`. One that's there already stays where it is, so nothing moves
/// under the hand.
void RememberColour(std::vector<model::Rgb>& lately, const model::Rgb& colour);

/// A row or two of small swatches, `width` wide, for each list that isn't empty. Returns the one
/// that's clicked.
auto DrawColoursAtHand(const ColoursAtHand& colours, float width, NodeContext& context)
    -> std::optional<model::Rgb>;

} // namespace gv::app
