// The headings a node's less used settings fold under: which rows go where, and the heading's own
// row. Which headings are open is the canvas's to keep (NodeContext::IsFoldOpen).

#include "app/nodes/SettingFolds.hpp"

#include "app/Widgets.hpp"
#include "model/nodes/NodeDef.hpp"

#include <imgui.h>

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace gv::app::nodes {

namespace {

/// What NodeDef::folds calls `control`'s setting; empty: it isn't one. A colour's row goes by the
/// first setting it's made of.
auto SettingName(const model::Node& node, const Control& control) -> std::string_view
{
    const bool isColour = control.kind == Control::Kind::Colour;
    const int param = isColour ? control.colour->channels[0] : control.param;
    if (param >= 0)
        return model::ParamsFor(node)[static_cast<size_t>(param)].name;

    return control.setting != nullptr ? control.setting : "";
}

auto IsUnder(const model::SettingFold& fold, std::string_view setting) -> bool
{
    return std::ranges::any_of(fold.settings, [&](const char* name) { return setting == name; });
}

/// A node of `node`'s type as it's added.
auto AsAdded(const model::Node& node) -> model::Node
{
    model::Node added;
    added.type = node.type;
    added.params = model::Def(node.type).defaults;
    return added;
}

auto IsWired(const model::Node& node, const Control& control, NodeContext& context) -> bool
{
    if (control.param < 0)
        return false;

    const int input = model::ParamInput(node, control.param);
    return context.SceneGraph().WireInto(node.id, input) != nullptr;
}

/// Whether `control`'s setting isn't as it was added. A colour counts as one, so its parts don't.
auto IsChanged(const model::Node& node, const model::Node& added, const Control& control) -> bool
{
    if (control.kind == Control::Kind::Colour)
        return ReadColour(node, *control.colour) != ReadColour(added, *control.colour);

    const bool hasValue = static_cast<bool>(control.get); // not one only a wire moves
    const bool isPartOfColour = control.colour.has_value();
    return hasValue && !isPartOfColour && control.get(node) != control.get(added);
}

/// Takes those of `fold`'s settings out of `controls` that show under `heading`, and counts the
/// changed ones on it. `added`: the node as it's added. Nullopt: the node has none of them now.
auto TakeFoldedRows(const model::SettingFold& fold,
                    Control& heading,
                    std::vector<Control>& controls,
                    const model::Node& node,
                    const model::Node& added,
                    NodeContext& context) -> std::optional<std::vector<Control>>
{
    std::vector<Control> rows;
    bool isThere = false;

    for (const char* setting : fold.settings)
    {
        for (Control& control : controls)
        {
            if (SettingName(node, control) != setting)
                continue;

            isThere = true;
            if (IsChanged(node, added, control))
                ++heading.changed;

            if (heading.open || IsWired(node, control, context))
                rows.push_back(control);
        }
    }

    if (!isThere)
        return std::nullopt;

    return rows;
}

/// Appends `fold`'s heading and the rows that show under it, if the node has any of its settings.
void AppendFold(std::vector<Control>& folded,
                const model::SettingFold& fold,
                std::vector<Control>& controls,
                const model::Node& node,
                const model::Node& added,
                NodeContext& context)
{
    Control heading;
    heading.kind = Control::Kind::Fold;
    heading.id = fold.heading;
    heading.label = fold.heading;
    heading.open = !context.FoldsCanClose() || context.IsFoldOpen(node, fold.heading);

    auto rows = TakeFoldedRows(fold, heading, controls, node, added, context);
    if (!rows)
        return;

    folded.push_back(std::move(heading));
    folded.insert(folded.end(), std::make_move_iterator(rows->begin()),
                  std::make_move_iterator(rows->end()));
}

/// "Shadows", or "Shadows (2 changed)" while closed over settings that aren't as they were added.
auto HeadingText(const Control& heading) -> std::string
{
    std::string text = heading.label;

    if (!heading.open && heading.changed > 0)
        text += " (" + std::to_string(heading.changed) + " changed)";

    return text;
}

} // namespace

auto FoldSettings(const model::Node& node, std::vector<Control> controls, NodeContext& context)
    -> std::vector<Control>
{
    const auto folds = model::Def(node.type).folds;

    if (folds.empty())
        return controls;

    std::vector<Control> folded;

    for (Control& control : controls)
    {
        const std::string_view setting = SettingName(node, control);
        const bool foldsAway = std::ranges::any_of(
            folds, [&](const model::SettingFold& fold) { return IsUnder(fold, setting); });

        if (!foldsAway)
            folded.push_back(std::move(control));
    }

    const model::Node added = AsAdded(node);

    for (const model::SettingFold& fold : folds)
        AppendFold(folded, fold, controls, node, added, context);

    return folded;
}

void DrawFoldArrow(ImVec2 centre, bool open, ImU32 colour)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float x = centre.x;
    const float y = centre.y;

    if (open)
    {
        draw->AddTriangleFilled({x - 4.f, y - 2.f}, {x + 4.f, y - 2.f}, {x, y + 3.f}, colour);
        return;
    }

    draw->AddTriangleFilled({x - 2.f, y - 4.f}, {x + 3.f, y}, {x - 2.f, y + 4.f}, colour);
}

void DrawFoldHeading(const model::Node& node, const Control& heading, NodeContext& context)
{
    const bool canClose = context.FoldsCanClose();
    const float height = ImGui::GetFrameHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();

    const bool clicked = ImGui::InvisibleButton("##fold", ImVec2(context.width, height));
    const bool pointedAt = canClose && ImGui::IsItemHovered();
    const ImU32 colour =
        ImGui::GetColorU32(pointedAt ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim);
    const float textLeft = canClose ? 14.f : 0.f;
    const float textTop = (height - ImGui::GetTextLineHeight()) * 0.5f;

    if (canClose)
        DrawFoldArrow({at.x + 5.f, at.y + height * 0.5f}, heading.open, colour);

    const std::string text = HeadingText(heading);
    ImGui::GetWindowDrawList()->AddText({at.x + textLeft, at.y + textTop}, colour, text.c_str());

    if (!canClose)
        return;

    context.Tooltip(heading.open ? "Click to hide these settings."
                                 : "Click to show these settings.");

    if (!heading.open)
        context.NoteClosedFoldRow(node, heading.label);

    if (clicked)
        context.ToggleFold(node, heading.label);
}

} // namespace gv::app::nodes
