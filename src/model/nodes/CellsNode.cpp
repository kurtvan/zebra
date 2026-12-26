// The Cells node: a grid with one point in each cell, as fields to make cracks and mosaics from. Its settings and its saving. The maths is compiled to a shader
// (field/FieldCells.hpp), not worked out here.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <iterator>
#include <span>

namespace gv::model::nodes {

namespace {

/// By CellsOutput.
constexpr OutputDef kOutputs[] = {
    {"to point", PortKind::Field},
    {"to edge", PortKind::Field},
    {"random 1", PortKind::Field},
    {"random 2", PortKind::Field},
};
static_assert(std::size(kOutputs) == static_cast<size_t>(CellsOutput::Random2) + 1);

constexpr const char* kOutputHelp[] = {
    "How far it is to the nearest point: 0 on the point, higher further away.",
    "How far it is to the nearest edge between two cells: 0 on the edge. Use it for cracks.",
    "A random number from 0 to 1 for each cell, the same all over it. Use it for its colour or "
    "height.",
    "Another random number from 0 to 1 for each cell, nothing like the first.",
};
static_assert(std::size(kOutputHelp) == std::size(kOutputs));

template<float CellsParams::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<CellsParams>(node).*Member; };
template<float CellsParams::* Member>
constexpr auto Set =
    [](Node& node, const ParamDef&, float value) { ParamsOf<CellsParams>(node).*Member = value; };

constexpr ParamDef kParams[] = {
    {.name = "cellSize",
     .label = "Cell size",
     .low = 0.01f,
     .high = 10.0f,
     .get = Get<&CellsParams::cellSize>,
     .set = Set<&CellsParams::cellSize>,
     .format = "size %.2f",
     .logarithmic = true,
     .tooltip = "How big each cell is. Higher is bigger, so there are fewer.",
     .undo = "Change Cell Size"},
    {.name = "jitter",
     .label = "Jitter",
     .low = 0.0f,
     .high = 1.0f,
     .get = Get<&CellsParams::jitter>,
     .set = Set<&CellsParams::jitter>,
     .format = "jitter %.2f",
     .tooltip = "How uneven the cells are. 0 is a neat grid of squares, 1 is the most uneven.",
     .undo = "Change Cell Jitter"},
    {.name = "seed",
     .label = "Seed",
     .low = 0.0f,
     .high = 9999.0f,
     .get = Get<&CellsParams::seed>,
     .set = Set<&CellsParams::seed>,
     .format = "seed %.0f",
     .integer = true,
     .tooltip = "Which random cells you get. The same number always gives the same ones.",
     .undo = "Change Cell Seed"},
};

void WriteCells(const Node& node, nlohmann::json& object)
{
    object["threeD"] = ParamsOf<CellsParams>(node).threeD;
    WriteParams(kParams, node, object);
}

void ReadCells(const nlohmann::json& object,
               Node& node,
               const std::string& path,
               std::vector<Issue>& issues)
{
    ReadField(object, "threeD", ParamsOf<CellsParams>(node).threeD, path, issues);
    ReadParams(kParams, object, node, path, issues);
}

} // namespace

/// Space split into cells, each the space nearest to one of a grid's points: how far every place is
/// from its point and its edge, and two random numbers for each cell.
auto CellsDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Cells;
    def.jsonName = "cells";
    def.idPrefix = "cells";
    def.displayName = "Cells";
    def.help = {
        .what = "Splits space into cells, like cracked mud or a honeycomb.",
        .next =
            "Wire to edge into Smoothstep, then Draw field, for cracks. Random 1 makes a mosaic.",
        .outputs = kOutputHelp,
    };
    def.defaults = CellsParams{};

    def.outputsFor = [](const Node&) -> std::span<const OutputDef> { return kOutputs; };
    def.params = kParams;
    def.label = [](const Node& node) -> std::string {
        const auto* params = std::get_if<CellsParams>(&node.params);
        return params != nullptr && params->threeD ? "Cells 3D" : "Cells";
    };
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
    };
    def.write = WriteCells;
    def.read = ReadCells;
    return def;
}

} // namespace gv::model::nodes
