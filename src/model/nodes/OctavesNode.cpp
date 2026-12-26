// The Octaves node: the field wired into it, added up at finer and finer scales, each copy fainter and
// turned. It works on any field (noise, shapes, sines). Its maths is compiled to a shader (field/FieldOctaves.hpp).

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template <float OctavesParams::*Member>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<OctavesParams>(node).*Member; };
template <float OctavesParams::*Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<OctavesParams>(node).*Member = value; };

constexpr ParamDef kParams[] = {
    {.name = "count", .label = "Octaves", .low = 0.0f, .high = 12.0f, .get = Get<&OctavesParams::count>, .set = Set<&OctavesParams::count>,
     .format = "%.1f octaves", .tooltip = "How many copies are added. More gives finer detail. "
                                          "Part of a number fades the last one in.", .undo = "Change Octaves"},
    {.name = "scaleStep", .label = "Scale step", .low = 1.0f, .high = 4.0f, .get = Get<&OctavesParams::scaleStep>,
     .set = Set<&OctavesParams::scaleStep>, .format = "finer x%.2f", .tooltip = "How much finer each copy is "
                                                                                "than the one before. 2 is "
                                                                                "twice as fine.",
     .undo = "Change Octaves Scale Step"},
    {.name = "gain", .label = "Gain", .low = 0.0f, .high = 1.0f, .get = Get<&OctavesParams::gain>, .set = Set<&OctavesParams::gain>,
     .format = "fainter x%.2f", .tooltip = "How strong each copy is next to the one before. "
                                           "Higher looks rougher, lower looks smoother.",
     .undo = "Change Octaves Gain"},
    {.name = "first", .label = "First octave", .low = 0.0f, .high = 8.0f, .get = Get<&OctavesParams::first>, .set = Set<&OctavesParams::first>,
     .format = "from octave %.0f", .integer = true,
     .tooltip = "Leaves out this many of the biggest copies, so only the finer detail is left.",
     .undo = "Change Octaves First Octave"},
};

} // namespace

constexpr const char* kInputHelp[] = {
    "The field to add detail to, such as Noise.",
};

constexpr NodeHelp kHelp{
    .what = "Adds smaller, fainter copies of a field to itself, so soft shapes get fine, rough "
            "detail.",
    .next = "Wire Noise in for clouds or mountains.",
    .inputs = kInputHelp,
    .outputs = kFieldOutputHelp,
};

/// The field wired in, added up again and again, each copy finer, fainter and turned: fractal detail.
auto OctavesDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Octaves;
    def.jsonName = "octaves";
    def.idPrefix = "octaves";
    def.displayName = "Octaves";
    def.help = kHelp;
    def.defaults = OctavesParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Field; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Field; };
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) { CheckParamRanges(kParams, node, errors); };
    def.write = [](const Node& node, nlohmann::json& object) { WriteParams(kParams, node, object); };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
