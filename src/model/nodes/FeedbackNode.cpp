// The Feedback node: the picture wired into it, from one frame ago, so a loop of nodes can build
// trails, tunnels and melting. The engine keeps the picture (engine/KeptPicture); its canvas UI is
// app/nodes/FeedbackNode.cpp.

#include "model/nodes/NodeDef.hpp"

namespace gv::model::nodes {

namespace {

constexpr const char* kInputHelp[] = {
    "The picture to give back on the next frame. It can be made from this node's own picture."};

constexpr const char* kOutputHelp[] = {
    "The picture from one frame ago. Change it a little, then blend it with a new one."};

} // namespace

constexpr NodeHelp kHelp{
    .what = "Gives you the picture from one frame ago, to build trails, tunnels and melting.",
    .next = "Wire this into an Opacity at 0.95 and a Blend, and the Blend back into this.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
};

/// One Picture input, and that picture a frame later. The only node a loop may go through
/// (ValidateGraph).
auto FeedbackDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Feedback;
    def.jsonName = "feedback";
    def.idPrefix = "feedback";
    def.displayName = "Feedback";
    def.help = kHelp;
    def.defaults = FeedbackParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Picture; };
    return def;
}

} // namespace gv::model::nodes
