// The Group node on the canvas: an input row per pin, named after the inner node it leads to, and the inner
// settings it shows as sliders. Groups are made by grouping nodes (model/Groups.hpp), not from the Add menu.

#include "app/nodes/NodeUi.hpp"
#include "model/Groups.hpp"

namespace gv::app::nodes {

namespace {

/// An input row per pin, named after the inner node it leads to.
auto GroupInputs(const model::Node& node, NodeContext&) -> std::vector<InputSpec>
{
    const auto& pins = model::ParamsOf<model::GroupParams>(node).inputs;
    std::vector<InputSpec> inputs;

    for (int input = 0; input < static_cast<int>(pins.size()); ++input)
    {
        const model::Node* inner = model::InnerNode(node, pins[static_cast<size_t>(input)].node);
        const std::string label = inner != nullptr ? model::Label(*inner) : "Missing";
        inputs.push_back({input, {}, *model::InputKind(node, input), label});
    }
    return inputs;
}

} // namespace

auto GroupUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Group;
    ui.width = 200.f;
    ui.folder = AddFolder::Routing;
    ui.inputs = GroupInputs;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    // Never offered: a group is made by grouping nodes.
    ui.addItems = {{"Group", nullptr, nullptr, false, [](const model::Graph&) { return false; }}};
    return ui;
}

} // namespace gv::app::nodes
