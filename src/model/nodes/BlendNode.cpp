// The Blend node: two pictures, A and B, made into one, by a mode and an amount. The engine draws it
// in one pass (engine/PictureBlender, which says what see-through pictures do); its canvas UI is
// app/nodes/BlendNode.cpp.

#include "model/nodes/BlendNode.hpp"

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gv::model {

namespace {

constexpr BlendModeDef kModes[] = {
    // by BlendMode
    {"crossfade", "Crossfade", nullptr},
    {"onTop", "On top", "b"},
    {"add", "Add", "a + b"},
    {"screen", "Screen", "a + b - a * b"},
    {"multiply", "Multiply", "a * b"},
    {"difference", "Difference", "abs(a - b)"},
    {"subtract", "Subtract", "a - b"},
    {"lighten", "Lighten", "max(a, b)"},
    {"darken", "Darken", "min(a, b)"},
    {"overlay", "Overlay", "mix(2.0 * a * b, 1.0 - 2.0 * (1.0 - a) * (1.0 - b), step(0.5, a))"},
};

constexpr size_t kModeCount = std::size(kModes);
static_assert(kModeCount == static_cast<size_t>(BlendMode::Overlay) + 1);

} // namespace

auto BlendModes() -> std::span<const BlendModeDef>
{
    return kModes;
}

namespace nodes {

namespace {

constexpr auto kModeLabels = [] {
    std::array<const char*, kModeCount> labels{};
    std::ranges::transform(kModes, labels.begin(), &BlendModeDef::label);
    return labels;
}();

auto GetMode(const Node& node, const ParamDef&) -> float
{
    return static_cast<float>(ParamsOf<BlendParams>(node).mode);
}

void SetMode(Node& node, const ParamDef& def, float value)
{
    const float nearest = std::round(std::clamp(value, def.low, def.high));
    ParamsOf<BlendParams>(node).mode = static_cast<BlendMode>(nearest);
}

auto GetAmount(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<BlendParams>(node).amount;
}

void SetAmount(Node& node, const ParamDef&, float value)
{
    ParamsOf<BlendParams>(node).amount = value;
}

constexpr ParamDef kParams[] = {
    {.name = "mode",
     .label = "Mode",
     .high = static_cast<float>(kModeCount - 1),
     .get = GetMode,
     .set = SetMode,
     .integer = true,
     .tooltip = "How B goes over A. Crossfade swaps one for the other, On top covers A, Add and "
                "Screen glow, Multiply darkens.",
     .undo = "Change Blend Mode",
     .kind = ParamKind::Choice,
     .options = kModeLabels},
    {.name = "amount",
     .label = "Amount",
     .get = GetAmount,
     .set = SetAmount,
     .format = "amount %.2f",
     .tooltip = "How much of B you see. At 0 there's only A. With Crossfade, 1 is only B.",
     .undo = "Change Blend Amount"},
};

void CheckBlend(const Node& node, std::vector<GraphError>& errors)
{
    const auto mode = static_cast<size_t>(ParamsOf<BlendParams>(node).mode);

    if (mode >= kModeCount)
        errors.push_back({node.id, Label(node) + ": it has a mode Zebra doesn't know."});

    CheckParamRanges(kParams, node, errors);
}

void WriteBlend(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<BlendParams>(node);
    object["mode"] = kModes[static_cast<size_t>(params.mode)].jsonName;
    object["amount"] = params.amount;
}

void ReadBlend(const nlohmann::json& object,
               Node& node,
               const std::string& path,
               std::vector<Issue>& issues)
{
    auto& params = ParamsOf<BlendParams>(node);
    ReadField(object, "amount", params.amount, path, issues);

    std::string name = kModes[static_cast<size_t>(params.mode)].jsonName;
    ReadField(object, "mode", name, path, issues);

    const auto* const mode = std::ranges::find(
        kModes, name, [](const BlendModeDef& def) { return std::string(def.jsonName); });

    if (mode == std::end(kModes))
    {
        issues.push_back(JsonError(path + "/mode", "unknown blend mode \"" + name + "\""));
        return;
    }

    params.mode = static_cast<BlendMode>(mode - std::begin(kModes));
}

} // namespace

constexpr const char* kInputHelp[] = {
    "The picture underneath.",
    "The picture that goes over A. With Mode On top, A shows where B is see-through.",
};

constexpr NodeHelp kHelp{
    .what = "Makes one picture out of two: fade from A to B, or lay B over A.",
    .next = "Wire an LFO into Amount to go back and forth.",
    .inputs = kInputHelp,
    .outputs = kPictureOutputHelp,
};

/// Two Picture inputs, A (0) and B (1), and the picture they make.
auto BlendDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Blend;
    def.jsonName = "blend";
    def.idPrefix = "blend";
    def.displayName = "Blend";
    def.help = kHelp;
    def.defaults = BlendParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return 2; };
    def.inputKind = [](const Node&, int) { return PortKind::Picture; };
    def.params = kParams;
    def.checkParams = CheckBlend;
    def.write = WriteBlend;
    def.read = ReadBlend;
    return def;
}

} // namespace nodes

} // namespace gv::model
