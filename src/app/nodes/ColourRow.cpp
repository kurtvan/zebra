// A colour's row and swatch. See ColourRow.hpp.

#include "app/nodes/ColourRow.hpp"

#include "app/Widgets.hpp"
#include "app/nodes/SettingFolds.hpp"

#include <imgui.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

namespace gv::app::nodes {

namespace {

auto IsPartOf(const model::NodeColour& colour, const Control& control) -> bool
{
    return control.param >= 0 &&
           std::ranges::find(colour.channels, control.param) != colour.channels.end();
}

auto IsWired(const model::Node& node, const Control& control, NodeContext& context) -> bool
{
    const int input = model::ParamInput(node, control.param);
    return context.SceneGraph().WireInto(node.id, input) != nullptr;
}

auto RowOf(const model::Node& node, const model::NodeColour& colour, NodeContext& context)
    -> Control
{
    Control row;
    row.kind = Control::Kind::Colour;
    row.id = "##colour";
    row.colour = colour;
    row.open = context.IsFoldOpen(node, colour.label);
    return row;
}

/// Puts the row of `colour` where its first slider is, with those that stay after it.
void GatherColour(std::vector<Control>& controls,
                  const model::Node& node,
                  const model::NodeColour& colour,
                  NodeContext& context)
{
    const auto isPart = [&](const Control& control) { return IsPartOf(colour, control); };
    const auto first = std::ranges::find_if(controls, isPart);
    if (first == controls.end())
        return;

    const auto at = first - controls.begin();
    std::vector<Control> rows{RowOf(node, colour, context)};
    const bool isOpen = rows.front().open;

    for (Control& control : controls)
    {
        if (!isPart(control) || (!isOpen && !IsWired(node, control, context)))
            continue;

        control.colour = colour;
        rows.push_back(control);
    }
    std::erase_if(controls, isPart);
    controls.insert(controls.begin() + at, std::make_move_iterator(rows.begin()),
                    std::make_move_iterator(rows.end()));
}

/// The colour's name after a triangle, `width` wide. A click opens the row up or closes it.
void DrawName(const model::Node& node, const Control& row, float width, NodeContext& context)
{
    constexpr float kArrowRoom = 14.f;
    const float height = ImGui::GetFrameHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const std::string& label = row.colour->label;

    const bool isClicked = ImGui::InvisibleButton("##name", ImVec2(width, height));
    const ImU32 colour = ImGui::GetColorU32(ImGuiCol_Text);
    const float textTop = at.y + (height - ImGui::GetTextLineHeight()) * 0.5f;
    const char* what = row.open ? "Click to hide what it's made of."
                                : "Click to show what it's made of, to wire a part of it.";
    context.Explain({.name = label, .what = what});

    DrawFoldArrow({at.x + 5.f, at.y + height * 0.5f}, row.open, colour);
    ImGui::PushClipRect(at, {at.x + width, at.y + height}, true);
    ImGui::GetWindowDrawList()->AddText({at.x + kArrowRoom, textTop}, colour, label.c_str());
    ImGui::PopClipRect();

    if (isClicked)
        context.ToggleFold(node, label);
}

} // namespace

auto ColourNow(const model::Node& node, const model::NodeColour& colour, NodeContext& context)
    -> model::Rgb
{
    const model::Graph& graph = context.SceneGraph();
    const bool isUnwired = UnwiredChannels(graph, node, colour) == model::kEveryChannel;

    if (isUnwired)
        return ReadColour(node, colour);

    return ReadColour(ModulatedNode(graph, node, context.Signals()), colour);
}

auto GatherColours(const model::Node& node, std::vector<Control> controls, NodeContext& context)
    -> std::vector<Control>
{
    for (const model::NodeColour& colour : ColoursOf(node))
    {
        if (colour.inList < 0) // the node's own control shows those
            GatherColour(controls, node, colour, context);
    }
    return controls;
}

void DrawColourRow(const model::Node& node, const Control& row, NodeContext& context)
{
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float swatch = std::clamp(context.width * 0.35f, 40.f, 120.f);

    ImGui::BeginGroup();
    DrawName(node, row, context.width - swatch - spacing, context);
    ImGui::SameLine(0.f, spacing);
    DrawColourSwatch(node, *row.colour, swatch, context);
    ImGui::EndGroup();

    if (!row.open)
        context.NoteClosedFoldRow(node, row.colour->label);
}

void DrawColourSwatch(const model::Node& node,
                      const model::NodeColour& colour,
                      float width,
                      NodeContext& context)
{
    const model::Rgb now = ColourNow(node, colour, context);
    const bool isClicked = ImGui::InvisibleButton("##swatch", {width, ImGui::GetFrameHeight()});
    const bool isPointedAt = ImGui::IsItemHovered();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec4 shown(now.red, now.green, now.blue, 1.f);
    draw->AddRectFilled(min, max, ImGui::GetColorU32(shown));
    draw->AddRect(min, max, ImGui::GetColorU32(isPointedAt ? ImGuiCol_Text : ImGuiCol_Border));
    context.Explain({.name = colour.label,
                     .what = colour.tooltip,
                     .next = "Click it for its red, green and blue."});

    if (isClicked)
        context.ToggleFold(node, colour.label);
}

} // namespace gv::app::nodes
