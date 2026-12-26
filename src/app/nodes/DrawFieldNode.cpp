// The Draw field node on the canvas: its field input, window sliders, colour ramp and resolution.
// Its model side (ports, params, saving) is model/nodes/DrawFieldNode.cpp.

#include "app/nodes/NodeUi.hpp"
#include "app/nodes/ValueSlider.hpp"

#include <algorithm>
#include <string>

namespace gv::app::nodes {

namespace {

using model::ColourStop;
using model::DrawFieldParams;

constexpr const char* kResolutions[] = {"Full", "½", "¼"}; // by IsfResolution

/// `stops` with one more colour, halfway between the last two in order, mixed from both.
auto WithStopAdded(std::vector<ColourStop> stops) -> std::vector<ColourStop>
{
    std::ranges::sort(stops, {}, &ColourStop::at);
    const ColourStop a = stops[stops.size() - 2], b = stops.back();
    const auto half = [](float x, float y) { return (x + y) * 0.5f; };
    stops.insert(stops.end() - 1, {half(a.at, b.at), half(a.red, b.red), half(a.green, b.green), half(a.blue, b.blue)});
    return stops;
}

/// A ramp colour's red, green and blue.
void DrawStopColour(const model::Node& node,
                    size_t index,
                    const ColourStop& stop,
                    NodeContext& context)
{
    constexpr ImGuiColorEditFlags kFlags =
        ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoOptions |
        ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_Float;
    float colour[3] = {stop.red, stop.green, stop.blue};

    ImGui::SetNextItemWidth(context.width);
    if (ImGui::ColorEdit3("##colour", colour, kFlags))
    {
        const std::string field = "stop-colour-" + std::to_string(index);
        context.Edit(node, "Change Ramp Colour", field.c_str(), [&](model::Node& n) {
            model::ParamsOf<DrawFieldParams>(n).stops[index] = {stop.at, colour[0], colour[1],
                                                                colour[2]};
        });
    }
    context.EndEditIfReleased();
    context.Tooltip("One of the colours it draws with: how much red, green and blue is in it.");
}

/// Where a ramp colour sits, in a row `width` wide.
void DrawStopPlace(const model::Node& node,
                   size_t index,
                   const ColourStop& stop,
                   float width,
                   NodeContext& context)
{
    float at = stop.at;

    ImGui::SetNextItemWidth(width);
    const bool changed = DrawValueSlider("##at", at, 0.f, 1.f, "at %.2f");

    if (changed)
    {
        const std::string field = "stop-at-" + std::to_string(index);
        context.Edit(node, "Move Ramp Colour", field.c_str(), [&](model::Node& n) {
            model::ParamsOf<DrawFieldParams>(n).stops[index].at = at;
        });
    }

    context.EndEditIfReleased();
    context.Tooltip("Which numbers get this colour: 0 is the Low number, 1 is the High one. "
                    "Between two colours they blend.");
}

/// The button that takes colour `index` out of the ramp.
void DrawRemoveStop(const model::Node& node, size_t index, NodeContext& context)
{
    if (ImGui::Button("×", ImVec2(ImGui::GetFrameHeight(), 0.f)))
    {
        context.EditOnce(node, "Remove Ramp Colour", [&](model::Node& n) {
            auto& list = model::ParamsOf<DrawFieldParams>(n).stops;
            list.erase(list.begin() + static_cast<long>(index));
        });
    }
    context.Tooltip("Takes this colour out.");
}

/// One colour of the ramp: its colour, where it sits, and a button to remove it while there are more
/// than two.
void DrawStop(const model::Node& node, size_t index, NodeContext& context)
{
    // Copied first: an edit may replace the node.
    const auto& stops = model::ParamsOf<DrawFieldParams>(node).stops;
    const ColourStop stop = stops[index];
    const bool removable = stops.size() > 2;
    const float button = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;

    ImGui::PushID(static_cast<int>(index));
    DrawStopColour(node, index, stop, context);
    DrawStopPlace(node, index, stop, removable ? context.width - button : context.width, context);

    if (removable)
    {
        ImGui::SameLine();
        DrawRemoveStop(node, index, context);
    }
    ImGui::PopID();
}

/// The colour ramp: each colour in turn, then a button to add one.
void DrawRamp(const model::Node& node, NodeContext& context)
{
    const size_t count =
        model::ParamsOf<DrawFieldParams>(node).stops.size(); // an edit may replace the node

    for (size_t i = 0; i < count; ++i)
        DrawStop(node, i, context);

    if (count >= static_cast<size_t>(model::kMaxColourStops))
        return;

    if (ImGui::Button("Add colour", ImVec2(context.width, 0.f)))
    {
        context.EditOnce(node, "Add Ramp Colour", [](model::Node& n) {
            auto& params = model::ParamsOf<DrawFieldParams>(n);
            params.stops = WithStopAdded(params.stops);
        });
    }
    context.Tooltip("Adds a colour halfway between the last two.");
}

auto ResolutionControl() -> Control
{
    Control resolution;
    resolution.kind = Control::Kind::Choice;
    resolution.id = "##resolution";
    resolution.label = "Resolution";
    resolution.options = kResolutions;
    resolution.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<DrawFieldParams>(node).resolution); };
    resolution.set = [](model::Node& node, double value) {
        model::ParamsOf<DrawFieldParams>(node).resolution = static_cast<model::IsfResolution>(std::clamp(static_cast<int>(value), 0, 2));
    };
    resolution.undo = "Change Resolution";
    resolution.tooltip = "Draws a smaller picture and enlarges it. ½ is a little softer, and "
                         "about four times less work for the Mac than Full.";
    return resolution;
}

} // namespace

auto DrawFieldUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::DrawField;
    ui.width = 220.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{{0, {}, model::PortKind::Field, "Field"}};
    };

    Control ramp;
    ramp.kind = Control::Kind::Custom;
    ramp.id = "##ramp";
    ramp.draw = DrawRamp;

    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}, ramp, ResolutionControl()};
    ui.addItems = {{"Draw field"}};
    return ui;
}

} // namespace gv::app::nodes
