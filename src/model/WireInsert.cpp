// Dropping a node onto a wire (WireInsert.hpp): the choice of pins, checked with the same
// ValidateGraph that wiring by hand uses.

#include "model/WireInsert.hpp"

#include "model/Groups.hpp"
#include "model/nodes/NodeDef.hpp"

#include <algorithm>

namespace gv::model {

namespace {

auto InputIsFree(const Graph& graph, const std::string& id, int input) -> bool
{
    return std::ranges::none_of(graph.wires, [&](const Wire& wire) {
        return wire.toNode == id && WireInput(graph, wire) == input;
    });
}

auto OutputIsFree(const Graph& graph, const std::string& id, int output) -> bool
{
    return std::ranges::none_of(graph.wires, [&](const Wire& wire) {
        return wire.fromNode == id && wire.fromOutput == output;
    });
}

/// The scene, and the groups in it that a node is in.
struct NodePlace {
    const Graph& scene;
    std::span<const std::string> path;
};

/// Whether putting the node in with `pins` leaves a scene with nothing wrong in it.
auto Fits(const NodePlace& place, const std::string& id, const Wire& wire, const Insertion& pins)
    -> bool
{
    Graph trial = place.scene;
    InsertOnWire(*GraphInside(trial, place.path), id, wire, pins);
    return ValidateGraph(trial).empty();
}

/// The first input and output of `node` that fit, wired or not.
auto FirstFit(const NodePlace& place, const Node& node, const Wire& wire)
    -> std::optional<Insertion>
{
    const Graph& graph = *GraphInside(place.scene, place.path);
    const Node* from = graph.Find(wire.fromNode);
    const Node* to = graph.Find(wire.toNode);

    if (from == nullptr || to == nullptr)
        return std::nullopt;

    const auto carried = OutputKind(*from, wire.fromOutput);
    const auto wanted = InputKind(*to, WireInput(graph, wire));
    const int textureInput = Def(node.type).textureInput;
    const int outputs = static_cast<int>(Outputs(node).size());

    for (int input = 0; input < InputCount(node); ++input)
    {
        // A texture input needs a texture's name, so it's only wired by hand.
        if (input == textureInput || InputKind(node, input) != carried)
            continue;

        for (int output = 0; output < outputs; ++output)
        {
            const Insertion pins{input, output};

            if (OutputKind(node, output) == wanted && Fits(place, node.id, wire, pins))
                return pins;
        }
    }
    return std::nullopt;
}

} // namespace

auto CanTakeWire(const Graph& graph, const std::string& id) -> bool
{
    const Node* node = graph.Find(id);

    if (node == nullptr)
        return false;

    bool freeOutput = false;

    for (int output = 0; output < static_cast<int>(Outputs(*node).size()); ++output)
        freeOutput = freeOutput || OutputIsFree(graph, id, output);

    bool freeInput = false;

    for (int input = 0; input < InputCount(*node); ++input)
        freeInput = freeInput || InputIsFree(graph, id, input);

    return freeOutput && freeInput;
}

auto FindInsertion(const Graph& graph, const std::string& id, const Wire& wire)
    -> std::optional<Insertion>
{
    return FindInsertion(graph, {}, id, wire);
}

auto FindInsertion(const Graph& scene,
                   std::span<const std::string> path,
                   const std::string& id,
                   const Wire& wire) -> std::optional<Insertion>
{
    const Graph* graph = GraphInside(scene, path);
    const Node* node = graph != nullptr ? graph->Find(id) : nullptr;
    const bool ownWire = wire.fromNode == id || wire.toNode == id;

    if (node == nullptr || ownWire)
        return std::nullopt;

    const auto pins = FirstFit({scene, path}, *node, wire);

    if (!pins || !InputIsFree(*graph, id, pins->input) || !OutputIsFree(*graph, id, pins->output))
        return std::nullopt;

    return pins;
}

void InsertOnWire(Graph& graph, const std::string& id, const Wire& wire, const Insertion& pins)
{
    const Wire old = wire; // `wire` may be the graph's own, erased below
    const auto found = std::ranges::find(graph.wires, old);

    if (found == graph.wires.end())
        return;

    const int destinationInput = WireInput(graph, old);

    // Erased without FollowWires, so the destination keeps its inputs until the new wire is in.
    graph.wires.erase(found);
    Connect(graph, id, old.toNode, destinationInput, old.textureName, pins.output);
    Connect(graph, old.fromNode, id, pins.input, {}, old.fromOutput);
}

} // namespace gv::model
