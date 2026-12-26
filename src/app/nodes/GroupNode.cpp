// The Group node on the canvas: an input row per pin, named after the inner node it leads to, the inner
// settings it shows as sliders, and a list to choose them from. Groups are made by grouping nodes
// (model/Groups.hpp; the canvas's Group command), not from the Add menu.

#include "app/Help.hpp"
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

void DrawSliderChoice(const model::Node& node, NodeContext& context)
{
    if (ImGui::Button("Choose sliders  v##sliders", ImVec2(context.width, 0.f)))
        context.OpenPopup(node, context.control);

    context.Tooltip("Pick which settings of the nodes inside show as sliders out here.\n"
                    "Moving one, by hand or with a wire, moves the setting inside.");
}

/// A checkbox for inner node `inner`'s param `def`: on while the group shows it as a slider.
void DrawSettingCheckbox(const model::Node& node,
                         const model::Node& inner,
                         const model::ParamDef& def,
                         NodeContext& context)
{
    bool shown = model::ShowsSetting(node, inner.id, def.name);
    ImGui::PushID(def.name);

    if (ImGui::Checkbox(def.label, &shown))
    {
        const std::string id = inner.id;
        const std::string param = def.name;
        context.EditOnce(node, shown ? "Show Slider on Group" : "Hide Slider on Group",
                         [&](model::Node& n) {
                             if (shown)
                                 model::ShowSetting(n, id, param);
                             else
                                 model::HideSetting(n, id, param);
                         });
    }
    const char* about = def.tooltip != nullptr ? def.tooltip : "";
    ExplainItemWithOption({.name = def.label,
                           .what = "Ticked, the group shows this setting as its own slider.",
                           .next = about});
    ImGui::PopID();
}

/// Every inner node's settings, each with its checkbox, under the node's name.
void DrawSettingList(const model::Node& node, NodeContext& context)
{
    for (const model::Node& inner : model::ParamsOf<model::GroupParams>(node).inner->nodes)
    {
        const auto params = model::ParamsFor(inner);
        if (params.empty())
            continue;

        ImGui::PushID(inner.id.c_str());
        ImGui::TextColored(CurrentTheme().dimText, "%s", model::Label(inner).c_str());
        for (const model::ParamDef& def : params)
        {
            if (!def.lost)
                DrawSettingCheckbox(node, inner, def, context);
        }
        ImGui::PopID();
    }
}

} // namespace

auto GroupUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Group;
    ui.width = 200.f;
    ui.folder = AddFolder::Routing;
    ui.inputs = GroupInputs;
    Control sliders;
    sliders.kind = Control::Kind::Custom;
    sliders.id = "##sliders";
    sliders.draw = DrawSliderChoice;
    sliders.popup = DrawSettingList;

    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}, sliders};
    // Never offered: a group is made by grouping nodes.
    ui.addItems = {{"Group", nullptr, [](const model::Graph&) { return false; }}};
    return ui;
}

} // namespace gv::app::nodes
