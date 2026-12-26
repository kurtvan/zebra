#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

constexpr const char* kAxes[] = {"x", "y", "z"}; // by Axis

auto KnownAxis(Axis axis) -> bool
{
    return axis == Axis::X || axis == Axis::Y || axis == Axis::Z;
}

} // namespace

constexpr NodeHelp kHelpByAxis[] = {
    {.what = "A field that says how far left or right each point is. Below 0 is left.",
     .next = "For stripes, Multiply it by 10, then wire it into Sin, then Draw field.",
     .outputs = kFieldOutputHelp},
    {.what = "A field that says how far up or down each point is. Below 0 is down.",
     .next = "For stripes, Multiply it by 10, then wire it into Sin, then Draw field.",
     .outputs = kFieldOutputHelp},
    {.what = "A field that says how near or far each point is, for making 3D shapes.",
     .next = "For a ball, wire it into Length with Position x and y, then Field shape at "
             "Level 0.5.",
     .outputs = kFieldOutputHelp},
};

/// A field whose number at each point is that point's x, y or z: where every field starts.
auto PositionDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Position;
    def.jsonName = "position";
    def.idPrefix = "position";
    def.displayName = "Position";
    def.helpFor = [](const Node& node) {
        return kHelpByAxis[static_cast<size_t>(ParamsOf<PositionParams>(node).axis)];
    };
    def.defaults = PositionParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Field; };
    def.label = [](const Node& node) -> std::string {
        const auto* params = std::get_if<PositionParams>(&node.params);
        return params != nullptr && KnownAxis(params->axis) ? std::string("Position ") + kAxes[static_cast<size_t>(params->axis)] : "Position";
    };
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        if (!KnownAxis(ParamsOf<PositionParams>(node).axis))
            errors.push_back({node.id, Label(node) + ": it's x, y or z."});
    };
    def.write = [](const Node& node, nlohmann::json& object) { object["axis"] = kAxes[static_cast<size_t>(ParamsOf<PositionParams>(node).axis)]; };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        std::string axis = kAxes[0];
        ReadField(object, "axis", axis, path, issues);
        if (const auto* it = std::ranges::find(kAxes, axis); it != std::end(kAxes))
            ParamsOf<PositionParams>(node).axis = static_cast<Axis>(it - std::begin(kAxes));
        else
            issues.push_back(JsonError(path + "/axis", "unknown axis \"" + axis + "\" (expected x, y or z)"));
    };
    return def;
}

} // namespace gv::model::nodes
