// The Noise node: smooth randomness as a field, value or gradient noise, 2D or 3D, with a Scale and a saved
// Seed. Its maths is compiled to a shader (field/FieldNoise.hpp), not worked out here.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

constexpr const char* kKinds[] = {"value", "gradient"}; // by NoiseKind

constexpr ParamDef kParams[] = {
    {.name = "scale",
     .label = "Scale",
     .low = 0.01f,
     .high = 10.0f,
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<NoiseParams>(node).scale; },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<NoiseParams>(node).scale = value; },
     .format = "scale %.2f",
     .logarithmic = true,
     .tooltip = "The size of its blobs: about this far from one bump to the next.",
     .undo = "Change Noise Scale"},
    {.name = "seed",
     .label = "Seed",
     .low = 0.0f,
     .high = 9999.0f,
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<NoiseParams>(node).seed; },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<NoiseParams>(node).seed = value; },
     .format = "seed %.0f",
     .integer = true,
     .tooltip = "Which noise. The same seed always gives the same noise, on every computer.",
     .undo = "Change Noise Seed"},
};

auto KnownKind(NoiseKind kind) -> bool
{
    return kind == NoiseKind::Value || kind == NoiseKind::Gradient;
}

void ReadKind(const nlohmann::json& object, NoiseParams& params, const std::string& path, std::vector<Issue>& issues)
{
    std::string kind = kKinds[static_cast<size_t>(params.kind)];
    ReadField(object, "kind", kind, path, issues);
    if (const auto* it = std::ranges::find(kKinds, kind); it != std::end(kKinds))
        params.kind = static_cast<NoiseKind>(it - std::begin(kKinds));
    else
        issues.push_back(JsonError(path + "/kind", "unknown noise \"" + kind + "\" (expected value or gradient)"));
}

} // namespace

constexpr NodeHelp kHelpByKind[] = {
    {.what = "Soft random blobs: a field that is different everywhere, but never jumps.",
     .next = "Wire it into Draw field to see it, or into Octaves for fine detail.",
     .outputs = kFieldOutputHelp},
    {.what = "Smooth random hills and dips, like clouds.",
     .next = "Wire it into Draw field to see it, or into Octaves for fine detail.",
     .outputs = kFieldOutputHelp},
};

auto HelpOfKind(const Node& node) -> NodeHelp
{
    return kHelpByKind[static_cast<size_t>(ParamsOf<NoiseParams>(node).kind)];
}

/// Smooth randomness, -1..1 at every point: value or gradient noise, 2D or 3D.
auto NoiseDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Noise;
    def.jsonName = "noise";
    def.idPrefix = "noise";
    def.displayName = "Noise";
    def.helpFor = HelpOfKind;
    def.defaults = NoiseParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Field; };
    def.params = kParams;
    def.label = [](const Node& node) -> std::string {
        const auto* params = std::get_if<NoiseParams>(&node.params);
        if (params == nullptr || !KnownKind(params->kind))
            return "Noise";
        return std::string(params->kind == NoiseKind::Value ? "Value noise" : "Gradient noise") + (params->threeD ? " 3D" : "");
    };
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        if (!KnownKind(ParamsOf<NoiseParams>(node).kind))
            errors.push_back({node.id, Label(node) + ": it's value or gradient noise."});
        CheckParamRanges(kParams, node, errors);
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<NoiseParams>(node);
        object["kind"] = kKinds[static_cast<size_t>(params.kind)];
        object["threeD"] = params.threeD;
        WriteParams(kParams, node, object);
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadKind(object, ParamsOf<NoiseParams>(node), path, issues);
        ReadField(object, "threeD", ParamsOf<NoiseParams>(node).threeD, path, issues);
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
