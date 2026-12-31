// The headings a node's less used settings fold under (model::SettingFold), on the node and in the
// Node settings pane. NodeControls (NodeUi.cpp) sorts the settings under them; DrawNodeBody draws
// them.
#pragma once

#include "app/nodes/NodeUi.hpp"

#include <vector>

namespace gv::app::nodes {

/// `controls`, with each folded setting moved below the others, under its heading. Under a closed
/// one only the wired settings stay, so a wire's end always has a pin to go to.
auto FoldSettings(const model::Node& node, std::vector<Control> controls, NodeContext& context)
    -> std::vector<Control>;

/// A small triangle pointing down while open, right while closed, centred on `centre`.
void DrawFoldArrow(ImVec2 centre, bool open, ImU32 colour);

/// A heading's row, the node wide: click to open or close it. Closed, it says how many are changed.
void DrawFoldHeading(const model::Node& node, const Control& heading, NodeContext& context);

} // namespace gv::app::nodes
