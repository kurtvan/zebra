// The Invert node: an effect that flips a picture's colours (1 - rgb), its alpha kept, with an
// Amount mixing the picture into its inverse. Its canvas UI: app/nodes/InvertNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

constexpr ParamDef kParams[] = {
    {.name = "amount",
     .label = "Amount",
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<InvertParams>(node).amount; },
     .set = [](Node& node,
               const ParamDef&,
               float value) { ParamsOf<InvertParams>(node).amount = value; },
     .format = "amount %.2f",
     .tooltip = "1 flips every colour to its opposite; 0 leaves the picture as it is.",
     .undo = "Change Invert Amount"},
};

void WriteInvert(const Node& node, nlohmann::json& object)
{
    object["amount"] = ParamsOf<InvertParams>(node).amount;
}

void ReadInvert(const nlohmann::json& object,
                Node& node,
                const std::string& path,
                std::vector<Issue>& issues)
{
    ReadField(object, "amount", ParamsOf<InvertParams>(node).amount, path, issues);
}

auto PassOfInvert(const Node& node) -> EffectPass
{
    return EffectPass{NodeType::Invert, ParamsOf<InvertParams>(node).amount, 0.0f, false};
}

} // namespace

constexpr NodeHelp kHelp{
    .what = "Swaps every colour for its opposite: black turns white, blue turns yellow.",
    .next = "Set Amount to 0.5, then wire a Beat's Pulse into it to flash on the beat.",
    .inputs = kEffectInputHelp,
    .outputs = kEffectOutputHelp,
};

auto InvertDef() -> NodeDef
{
    NodeDef def = EffectBase(NodeType::Invert, "invert", "invert", "Invert", InvertParams{});
    def.help = kHelp;
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
    };
    def.write = WriteInvert;
    def.read = ReadInvert;
    def.pass = PassOfInvert;
    // The inverse of the colour as it shows (clamped, as passes don't clamp between them), so a
    // brighter-than-white pixel turns black, not negative; at Amount 0 the colour passes on untouched.
    def.shader = "color = mix(color, 1.0 - clamp(color, 0.0, 1.0), param.x);";
    return def;
}

} // namespace gv::model::nodes
