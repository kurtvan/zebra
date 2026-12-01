#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

constexpr const char* kKinds[] = {"Sun", "Point"}; // by LightKind

} // namespace

auto LightUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Light;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;

    Control kind;
    kind.kind = Control::Kind::Choice;
    kind.id = "##kind";
    kind.options = kKinds;
    kind.radio = true;
    kind.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<model::LightParams>(node).kind); };
    kind.set = [](model::Node& node, double value) {
        model::ParamsOf<model::LightParams>(node).kind = value >= 0.5 ? model::LightKind::Point : model::LightKind::Sun;
    };
    kind.undo = "Change Light Kind";
    kind.tooltip = "Sun: parallel light from a direction, as from far away. Point: light shining every way from one place.";

    ui.controls = {kind, {Control::Kind::Params}};
    ui.addItems = {{"Sun light", nullptr, "A 3D object that gives off light from a direction, as the sun does. Wire it into a Camera."},
                   {"Point light", [](model::Node& node) { model::ParamsOf<model::LightParams>(node).kind = model::LightKind::Point; },
                    "A 3D object that gives off light every way from one place. Wire it into a Camera."}};
    return ui;
}

} // namespace gv::app::nodes
