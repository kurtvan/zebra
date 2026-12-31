// A colour on a node: one row with its name and a swatch, which opens the picker (ColourPicker.hpp).
// Opened up, the row has the sliders of its red, green and blue under it, each with its pin.
#pragma once

#include "app/nodes/NodeUi.hpp"
#include "model/nodes/NodeColours.hpp"

#include <vector>

namespace gv::app::nodes {

/// `controls`, with a row for each colour of `node` in place of the sliders it's made of. Of those,
/// the ones it's opened up to stay under it, and a wired one always: its wire needs its pin.
auto GatherColours(const model::Node& node, std::vector<Control> controls, NodeContext& context)
    -> std::vector<Control>;

/// `colour` as it is now: a wired channel where its wire has it.
auto ColourNow(const model::Node& node, const model::NodeColour& colour, NodeContext& context)
    -> model::Rgb;

/// The row, the node wide: a click on the name opens it up or closes it, one on the swatch opens
/// the picker.
void DrawColourRow(const model::Node& node, const Control& row, NodeContext& context);

/// `colour` as it is now, also as wires move it, `width` wide. A click opens the picker.
void DrawColourSwatch(const model::Node& node,
                      const model::NodeColour& colour,
                      float width,
                      NodeContext& context);

} // namespace gv::app::nodes
