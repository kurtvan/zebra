// The Place picture node on the canvas: its picture input, then its sliders under headings. What
// they do: model/nodes/PlacePictureNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

constexpr SliderHeading kHeadings[] = {
    {"moveX", "##place", [](const model::Node&, NodeContext&) -> std::string { return "Place"; }},
    {"scale", "##size", [](const model::Node&, NodeContext&) -> std::string { return "Size"; }},
    {"angle", "##turn", [](const model::Node&, NodeContext&) -> std::string { return "Turn"; }},
    {"cropLeft", "##crop", [](const model::Node&, NodeContext&) -> std::string { return "Crop"; }},
};

auto PictureInput(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {{.input = 0,
             .label = "Picture",
             .tooltip = "The picture to place: a video, an image, a preset or any other. What's "
                        "see-through in it stays see-through."}};
}

auto AllControls() -> std::vector<Control>
{
    std::vector<Control> controls{{Control::Kind::Inputs}};
    AddSlidersUnderHeadings(controls, model::NodeType::PlacePicture, kHeadings);
    return controls;
}

} // namespace

auto PlacePictureUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::PlacePicture;
    ui.width = 240.f;
    ui.folder = AddFolder::Effects;
    ui.inputs = PictureInput;
    ui.controls = AllControls();
    ui.addItems = {{"Place picture", nullptr,
                    "Moves, scales, turns and crops a picture, see-through all round it. Wire it "
                    "into a Blend's B, On top, to lay it over another picture."}};
    return ui;
}

} // namespace gv::app::nodes
