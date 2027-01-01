// The Material node: how the 3D objects wired into it look, with any picture on them.
// scene3d/Scene3d.cpp gives it to them on their way to a Camera, and scene3d/MaterialUniforms.cpp
// says what its settings do to a surface.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <iterator>
#include <span>

namespace gv::model::nodes {

namespace {

/// A slider for one member of MaterialParams, from 0 to 1 unless changed below.
template<float MaterialParams::* Field>
constexpr auto Setting(const char* name,
                       const char* label,
                       const char* format,
                       const char* tooltip,
                       const char* undo) -> ParamDef
{
    return {.name = name,
            .label = label,
            .get = [](const Node& node,
                      const ParamDef&) { return ParamsOf<MaterialParams>(node).*Field; },
            .set = [](Node& node, const ParamDef&,
                      float value) { ParamsOf<MaterialParams>(node).*Field = value; },
            .format = format,
            .tooltip = tooltip,
            .undo = undo};
}

constexpr auto UpTo(float high, ParamDef setting) -> ParamDef
{
    setting.high = high;
    return setting;
}

constexpr auto Tiling(ParamDef setting) -> ParamDef
{
    setting.low = 0.1f;
    setting.high = 100.0f;
    setting.logarithmic = true;
    return setting;
}

constexpr auto Offset(ParamDef setting) -> ParamDef
{
    setting.low = -1.0f;
    return setting;
}

constexpr ParamDef kUnlit{
    .name = "unlit",
    .label = "Unlit",
    .get = [](const Node& node,
              const ParamDef&) { return ParamsOf<MaterialParams>(node).unlit ? 1.0f : 0.0f; },
    .set = [](Node& node,
              const ParamDef&,
              float value) { ParamsOf<MaterialParams>(node).unlit = value >= 0.5f; },
    .tooltip = "No light or shade falls on it: it shows its own colours evenly, like a screen.",
    .undo = "Turn On Unlit",
    .kind = ParamKind::Checkbox,
    .undoOff = "Turn Off Unlit"};

constexpr ParamDef kParams[] = {
    Setting<&MaterialParams::red>("red",
                                  "Red",
                                  "red %.2f",
                                  "How much red is in its colour.",
                                  "Change Material Colour"),
    Setting<&MaterialParams::green>("green",
                                    "Green",
                                    "green %.2f",
                                    "How much green is in its colour.",
                                    "Change Material Colour"),
    Setting<&MaterialParams::blue>("blue",
                                   "Blue",
                                   "blue %.2f",
                                   "How much blue is in its colour.",
                                   "Change Material Colour"),
    UpTo(5.0f,
         Setting<&MaterialParams::glow>(
             "glow",
             "Glow",
             "glow %.2f",
             "Adds its own colour on top of the light that falls on it. At 1 it shows in full even "
             "in the dark. It doesn't light other objects.",
             "Change Material Glow")),
    Tiling(Setting<&MaterialParams::tileX>(
        "tileX",
        "Tile X",
        "tile x %.2f",
        "How many times the picture fits across the shape, side by side.",
        "Change Picture Tiling")),
    Tiling(Setting<&MaterialParams::tileY>("tileY",
                                           "Tile Y",
                                           "tile y %.2f",
                                           "How many times the picture fits up the shape.",
                                           "Change Picture Tiling")),
    Offset(Setting<&MaterialParams::offsetX>(
        "offsetX",
        "Offset X",
        "offset x %.2f",
        "Slides the picture right, or left below 0. 1 is a whole picture along, where it looks "
        "the same again, so a saw LFO scrolls it for ever.",
        "Move Picture on Shape")),
    Offset(Setting<&MaterialParams::offsetY>(
        "offsetY",
        "Offset Y",
        "offset y %.2f",
        "Slides the picture up, or down below 0; 1 is a whole picture along.",
        "Move Picture on Shape")),
    kUnlit, // last: Sliders()
};

/// The settings saved as numbers: all but Unlit.
constexpr auto Sliders() -> std::span<const ParamDef>
{
    return std::span(kParams).first(std::size(kParams) - 1);
}

/// By input, in show files: named, so another input can go anywhere between them later.
constexpr const char* kInputNames[] = {"object", "picture"};

/// True if a Light, moved by Transforms or not, is all that's wired into `material`. Lights joined
/// to other objects are fine: they pass through as they are.
auto PaintsOnlyALight(const Graph& graph, const Node& material) -> bool
{
    const Node* from = graph.Upstream(material.id, kMaterialObjectInput);

    while (from != nullptr && from->type == NodeType::Transform)
        from = graph.Upstream(from->id, 0);

    return from != nullptr && Def(from->type).glows;
}

constexpr ColourDef kColours[] = {
    {.tooltip = "The colour of the object.", .brightness = "glow"},
};

} // namespace

constexpr const char* kInputHelp[] = {
    "The 3D object to paint, or several from Join objects. If it goes through two Materials, "
    "the one nearest an object wins.",
    "A picture to cover the object with: a video, a preset, an image or any other.",
};

constexpr const char* kOutputHelp[] = {
    "The painted object. Wire it into a Camera, or into a Transform first to move it.",
};

constexpr NodeHelp kHelp{
    .what = "Paints a 3D object: its colour, its glow, or a picture wrapped over it.",
    .next = "Wire a Box in, and this into a Camera.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
};

/// Hands on the 3D objects wired into it, painted. One with a Material nearer to it keeps that one.
auto MaterialDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Material;
    def.jsonName = "material";
    def.idPrefix = "material";
    def.displayName = "Material";
    def.help = kHelp;
    def.defaults = MaterialParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.inputCount = [](const Node&) { return static_cast<int>(std::size(kInputNames)); };
    def.inputKind = [](const Node&, int input) {
        return input == kMaterialPictureInput ? PortKind::Picture : PortKind::Scene3D;
    };
    def.inputNames = kInputNames;
    def.params = kParams;
    def.colours = kColours;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
    };
    def.checkInGraph = [](const Graph& graph, const Node& node, std::vector<GraphError>& errors) {
        if (PaintsOnlyALight(graph, node))
            errors.push_back({node.id, Label(node) +
                                           ": a Light has no surface to paint. Its colour is a "
                                           "setting of the Light."});
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        WriteParams(Sliders(), node, object);
        object["unlit"] = ParamsOf<MaterialParams>(node).unlit;
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) {
        ReadParams(Sliders(), object, node, path, issues);
        ReadField(object, "unlit", ParamsOf<MaterialParams>(node).unlit, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
