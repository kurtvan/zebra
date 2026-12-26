#include "model/nodes/NodeDef.hpp"

namespace gv::model::nodes {

constexpr const char* kInputHelp[] = {
    "The picture to put on the screen.",
};

constexpr NodeHelp kHelp{
    .what = "The finished picture. Whatever you wire in here is what the audience sees.",
    .next = "Wire in a preset, a video or a Camera.",
    .inputs = kInputHelp,
};

/// What the scene shows: one picture input, no output. Every graph has exactly one, with the id "viewport".
auto ViewportDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Viewport;
    def.jsonName = "viewport";
    def.idPrefix = "viewport";
    def.displayName = "Viewport";
    def.help = kHelp;
    def.defaults = ViewportParams{};
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Picture; };
    return def;
}

} // namespace gv::model::nodes
