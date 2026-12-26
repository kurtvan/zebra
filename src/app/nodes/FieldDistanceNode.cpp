// The distance shape node's canvas UI: its settings, and one Add-menu entry per shape, in the
// Shapes submenu of Fields. Its model: model/nodes/FieldDistanceNode.cpp.

#include "app/nodes/NodeUi.hpp"

#include "model/nodes/FieldDistanceNode.hpp"

namespace gv::app::nodes {

namespace {

using model::DistanceShape;

template<DistanceShape Shape>
void Configure(model::Node& node)
{
    node.params = model::FieldDistanceDefaults(Shape);
}

} // namespace

auto FieldDistanceUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldDistance;
    ui.width = 200.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::FieldShapes;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {
        {"Sphere distance", Configure<DistanceShape::Sphere>},
        {"Box distance", Configure<DistanceShape::Box>},
        {"Cylinder distance", Configure<DistanceShape::Cylinder>},
        {"Plane distance", Configure<DistanceShape::Plane>},
    };
    return ui;
}

} // namespace gv::app::nodes
