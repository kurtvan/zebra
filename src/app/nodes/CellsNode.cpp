// The Cells node's canvas UI: 2D or 3D, then its Cell size, Jitter and Seed sliders.
// Its model: model/nodes/CellsNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

constexpr const char* kDimensions[] = {"2D", "3D"};

auto DimensionsChoice() -> Control
{
    Control dimensions;
    dimensions.kind = Control::Kind::Choice;
    dimensions.id = "##dimensions";
    dimensions.options = kDimensions;
    dimensions.radio = true;
    dimensions.get = [](const model::Node& node) {
        return model::ParamsOf<model::CellsParams>(node).threeD ? 1.0 : 0.0;
    };
    dimensions.set = [](model::Node& node, double value) {
        model::ParamsOf<model::CellsParams>(node).threeD = value >= 0.5;
    };
    dimensions.undo = "Change Cell Dimensions";
    dimensions.tooltip = "2D cells are flat: use them for pictures and for Field ground. 3D cells "
                         "are different at every depth too: use them inside 3D shapes.";
    return dimensions;
}

} // namespace

auto CellsUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Cells;
    ui.width = 210.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.controls = {DimensionsChoice(), {Control::Kind::Params}};
    ui.addItems = {{"Cells"}};
    return ui;
}

} // namespace gv::app::nodes
