#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

template <float LightParams::*Field>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<LightParams>(node).*Field; };
template <float LightParams::*Field>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<LightParams>(node).*Field = value; };

constexpr const char* kKindNames[] = {"sun", "point"}; // by LightKind, in show files
constexpr auto IsSun = [](const Node& node) { return ParamsOf<LightParams>(node).kind == LightKind::Sun; };
constexpr auto IsPoint = [](const Node& node) { return ParamsOf<LightParams>(node).kind == LightKind::Point; };

constexpr ParamDef kParams[] = {
    {.name = "red", .label = "Red", .get = Get<&LightParams::red>, .set = Set<&LightParams::red>, .format = "red %.2f",
     .tooltip = "How much red is in its colour.", .undo = "Change Light Colour"},
    {.name = "green", .label = "Green", .get = Get<&LightParams::green>, .set = Set<&LightParams::green>, .format = "green %.2f",
     .tooltip = "How much green is in its colour.", .undo = "Change Light Colour"},
    {.name = "blue", .label = "Blue", .get = Get<&LightParams::blue>, .set = Set<&LightParams::blue>, .format = "blue %.2f",
     .tooltip = "How much blue is in its colour.", .undo = "Change Light Colour"},
    {.name = "brightness", .label = "Brightness", .high = 10.0f, .get = Get<&LightParams::brightness>, .set = Set<&LightParams::brightness>,
     .format = "brightness %.2f", .tooltip = "How strong the light is; 0 is off.", .undo = "Change Light Brightness"},
    {.name = "turn", .label = "Turn", .low = -180.0f, .high = 180.0f, .get = Get<&LightParams::turn>, .set = Set<&LightParams::turn>,
     .format = "turn %.0f°", .tooltip = "Which way round the sun is, from straight ahead.", .undo = "Change Light Direction", .visible = IsSun},
    {.name = "tilt", .label = "Tilt", .low = -90.0f, .high = 90.0f, .get = Get<&LightParams::tilt>, .set = Set<&LightParams::tilt>,
     .format = "tilt %.0f°", .tooltip = "How high the sun is above the horizon.", .undo = "Change Light Direction", .visible = IsSun},
    {.name = "positionX", .label = "X", .low = -100.0f, .high = 100.0f, .get = Get<&LightParams::x>, .set = Set<&LightParams::x>, .format = "x %.2f",
     .tooltip = "Where the light is: left (below 0) or right.", .undo = "Change Light Position", .visible = IsPoint},
    {.name = "positionY", .label = "Y", .low = -100.0f, .high = 100.0f, .get = Get<&LightParams::y>, .set = Set<&LightParams::y>, .format = "y %.2f",
     .tooltip = "Where the light is: down (below 0) or up.", .undo = "Change Light Position", .visible = IsPoint},
    {.name = "positionZ", .label = "Z", .low = -100.0f, .high = 100.0f, .get = Get<&LightParams::z>, .set = Set<&LightParams::z>, .format = "z %.2f",
     .tooltip = "Where the light is: ahead (below 0) or behind.", .undo = "Change Light Position", .visible = IsPoint},
};

constexpr ColourDef kColours[] = {
    {.tooltip = "The colour of the light.", .brightness = "brightness"},
};

} // namespace

constexpr const char* kOutputHelp[] = {
    "The light. Wire it into a Camera, or into a Transform first to move it.",
};

constexpr NodeHelp kHelpByKind[] = {
    {.what = "Shines from one direction, like the sun, on everything alike.",
     .next = "Wire it into the same Camera as the objects it should light.",
     .outputs = kOutputHelp},
    {.what = "Shines every way from one place, like a bare bulb.",
     .next = "Wire it into the same Camera as the objects it should light.",
     .outputs = kOutputHelp},
};

/// A 3D object that gives off light, as a sun or from a point, for the other objects a Camera sees.
auto LightDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Light;
    def.jsonName = "light";
    def.idPrefix = "light";
    def.displayName = "Light";
    def.helpFor = [](const Node& node) {
        return kHelpByKind[static_cast<size_t>(ParamsOf<LightParams>(node).kind)];
    };
    def.defaults = LightParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.glows = true;
    def.params = kParams;
    def.colours = kColours;
    def.label = [](const Node& node) -> std::string {
        return IsSun(node) ? "Sun light" : "Point light";
    };
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        const LightKind kind = ParamsOf<LightParams>(node).kind;
        if (kind != LightKind::Sun && kind != LightKind::Point)
            errors.push_back({node.id, Label(node) + ": it's a sun or a point."});
        CheckParamRanges(kParams, node, errors);
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        object["kind"] = kKindNames[static_cast<size_t>(ParamsOf<LightParams>(node).kind)];
        WriteParams(kParams, node, object);
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) {
        std::string kind = kKindNames[0];
        ReadField(object, "kind", kind, path, issues);
        const auto* known = std::ranges::find(kKindNames, kind);
        if (known != std::end(kKindNames))
            ParamsOf<LightParams>(node).kind =
                static_cast<LightKind>(known - std::begin(kKindNames));
        else
            issues.push_back(JsonError(path + "/kind",
                                       "unknown light \"" + kind + "\" (expected sun or point)"));
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
