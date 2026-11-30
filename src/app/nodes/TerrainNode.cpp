#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto TerrainUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Terrain;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Terrain", nullptr, "Endless fractal mountains along a winding valley. Wire it into a 3D View's Shape."}};
    return ui;
}

} // namespace gv::app::nodes
