// The Join objects node: several 3D objects as one, so a whole arrangement goes down one wire. Not to be
// confused with a Group (GroupNode.cpp), which folds any nodes on the canvas together.

#include "model/SceneObjects.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

constexpr const char* kInputHelp[] = {
    "A 3D object to join to the others. Wiring one in makes room for another.",
};

constexpr const char* kOutputHelp[] = {
    "All the objects as one. Wire it into a Transform, a Material or a Camera.",
};

constexpr NodeHelp kHelp{
    .what = "Makes several 3D objects into one, so they move together.",
    .next = "Wire two shapes in, and this into a Transform.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
};

/// Takes any number of 3D objects, lights among them, and hands them on together.
auto JoinObjectsDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::JoinObjects;
    def.jsonName = "joinObjects";
    def.idPrefix = "join";
    def.displayName = "Join objects";
    def.help = kHelp;
    def.defaults = JoinObjectsParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.inputCount = [](const Node& node) { return ParamsOf<JoinObjectsParams>(node).slots; };
    def.inputKind = [](const Node&, int) { return PortKind::Scene3D; };
    def.followWires = [](const Graph& graph, Node& node) {
        auto* params = std::get_if<JoinObjectsParams>(&node.params);

        if (params != nullptr) // else wrong settings: ValidateGraph reports it
            params->slots = ObjectInputsWithOneFree(graph, node);
    };
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        const int slots = ParamsOf<JoinObjectsParams>(node).slots;

        if (slots < 1 || slots > kMaxCameraObjects + 1)
            errors.push_back({node.id, Label(node) + ": it takes at most " +
                                           std::to_string(kMaxCameraObjects) + " 3D objects."});
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        object["slots"] = ParamsOf<JoinObjectsParams>(node).slots;
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) {
        ReadField(object, "slots", ParamsOf<JoinObjectsParams>(node).slots, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
