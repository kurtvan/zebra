#include "app/nodes/NodeUi.hpp"

#include <algorithm>
#include <iterator>

namespace gv::app::nodes {

namespace {

using model::View3dParams;

constexpr const char* kLoops[] = {"Off", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars"}; // by kView3dLoopBars
constexpr const char* kResolutions[] = {"Full", "½", "¼"};                                   // by IsfResolution

} // namespace

auto View3dUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::View3d;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{
            {static_cast<int>(model::View3dInput::Shape), {}, model::PortKind::Scene3D, "Shape", false, "The shape it shows: a Terrain."},
            {static_cast<int>(model::View3dInput::Camera), {}, model::PortKind::Scene3D, "Camera", false,
             "The Camera it looks through. Nothing wired: a Camera with its default settings."},
        };
    };

    Control loop;
    loop.kind = Control::Kind::Choice;
    loop.id = "##loop";
    loop.label = "Loop every";
    loop.options = kLoops;
    loop.get = [](const model::Node& node) {
        const int bars = model::ParamsOf<View3dParams>(node).loopBars;
        return static_cast<double>(std::ranges::find(model::kView3dLoopBars, bars) - std::begin(model::kView3dLoopBars));
    };
    loop.set = [](model::Node& node, double value) { model::ParamsOf<View3dParams>(node).loopBars = model::kView3dLoopBars[static_cast<size_t>(value)]; };
    loop.undo = "Change 3D View Loop";
    loop.tooltip = "Repeats the scenery every few bars of the clock, so it cycles with the music. Off: it never repeats.";

    Control resolution;
    resolution.kind = Control::Kind::Choice;
    resolution.id = "##resolution";
    resolution.label = "Resolution";
    resolution.options = kResolutions;
    resolution.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<View3dParams>(node).resolution); };
    resolution.set = [](model::Node& node, double value) {
        model::ParamsOf<View3dParams>(node).resolution = static_cast<model::IsfResolution>(std::clamp(static_cast<int>(value), 0, 2));
    };
    resolution.undo = "Change Resolution";
    resolution.tooltip = "Renders smaller and scales it up: ½ is about four times lighter on the GPU than Full.";

    ui.controls = {{Control::Kind::Inputs}, loop, resolution};
    ui.addItems = {{"3D View", nullptr, "The picture of a 3D scene: wire a Terrain into its Shape and a Camera into its Camera."}};
    return ui;
}

} // namespace gv::app::nodes
