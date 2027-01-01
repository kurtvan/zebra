// Changing wires. See WireEdits.hpp.

#include "app/WireEdits.hpp"

namespace gv::app {

auto ConnectPins(const WireEnd& one, const WireEnd& other) -> WireEdit
{
    WireEdit edit{.label = "Connect"};
    if (one.isOutput == other.isOutput)
    {
        edit.refused.push_back(
            {"", one.isOutput
                     ? "Both ends are outputs: wire an output (right) to an input (left)."
                     : "Both ends are inputs: wire an output (right) to an input (left)."});
    }

    const WireEnd out = one.isOutput ? one : other;
    const WireEnd in = one.isOutput ? other : one;
    edit.change = [out, in](model::Graph& graph) {
        return model::Connect(graph, out.node, in.node, in.index, in.texture, out.index);
    };
    return edit;
}

auto MoveWire(const model::Wire& wire, const WireEnd& to) -> WireEdit
{
    WireEdit edit{.label = "Move Wire"};
    if (to.isOutput)
    {
        edit.refused.push_back(
            {"", "Drop the wire on an input, or on empty canvas to disconnect it."});
    }

    edit.change = [wire, to](model::Graph& graph) {
        model::Disconnect(graph, wire.toNode, wire.toInput, wire.textureName);
        return model::Connect(graph, wire.fromNode, to.node, to.index, to.texture, wire.fromOutput);
    };
    return edit;
}

auto DisconnectWire(const model::Wire& wire) -> WireEdit
{
    WireEdit edit{.label = "Disconnect Wire"};
    edit.change = [wire](model::Graph& graph) {
        return model::Disconnect(graph, wire.toNode, wire.toInput, wire.textureName);
    };
    return edit;
}

auto WhyNot(const WireEdit& edit, const model::Graph& graph) -> std::vector<model::GraphError>
{
    if (!edit.refused.empty())
        return edit.refused;

    model::Graph trial = graph;
    if (!edit.change(trial))
        return {{"", "That node isn't there any more."}};

    model::FollowWires(trial);
    return model::ValidateGraph(trial);
}

auto JoinErrorMessages(const std::vector<model::GraphError>& errors) -> std::string
{
    std::string text;
    for (const auto& error : errors)
        text += (text.empty() ? "" : "\n") + error.message;
    return text;
}

} // namespace gv::app
