#include "model/SceneObjects.hpp"

#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <map>
#include <string>

namespace gv::model {

namespace {

/// Each node's count, once worked out: objects joined again and again would take forever to walk.
using KnownCounts = std::map<std::string, ObjectCount>;

auto CountInto(const Graph& graph, const Node& node, KnownCounts& known) -> ObjectCount
{
    const auto found = known.find(node.id);

    if (found != known.end())
        return found->second;

    ObjectCount count;

    for (const Node* object : WiredObjects(graph, node))
    {
        if (HandsOnObjects(*object))
        {
            const ObjectCount inner = CountInto(graph, *object, known);
            count.drawn += inner.drawn;
            count.lights += inner.lights;
            count.madeByFields += inner.madeByFields;
        }
        else if (Def(object->type).glows)
            ++count.lights;
        else
        {
            ++count.drawn;
            const bool hasField =
                IsMadeByField(*object) && graph.WireInto(object->id, 0) != nullptr;
            count.madeByFields += hasField ? 1 : 0;
        }

        count.drawn = std::min(count.drawn, kMaxSeenObjects + 1);
        count.lights = std::min(count.lights, kMaxSeenObjects + 1);
        count.madeByFields = std::min(count.madeByFields, kMaxSeenObjects + 1);
    }

    known[node.id] = count;
    return count;
}

} // namespace

auto HandsOnObjects(const Node& node) -> bool
{
    return node.type == NodeType::Transform || node.type == NodeType::JoinObjects ||
           node.type == NodeType::Material;
}

auto IsMadeByField(const Node& node) -> bool
{
    return node.type == NodeType::FieldShape || node.type == NodeType::FieldGround;
}

auto WiredObjects(const Graph& graph, const Node& node) -> std::vector<const Node*>
{
    const NodeDef& def = Def(node.type);
    std::vector<const Node*> objects;

    if (def.inputCount == nullptr)
        return objects;

    for (int input = 0; input < def.inputCount(node); ++input)
    {
        const Node* from = graph.Upstream(node.id, input);

        if (from != nullptr && OutputKind(*from) == PortKind::Scene3D)
            objects.push_back(from);
    }
    return objects;
}

auto ObjectInputsWithOneFree(const Graph& graph, const Node& node) -> int
{
    int last = -1;

    for (const auto& wire : graph.wires)
    {
        const bool isObject = wire.toNode == node.id && wire.param.empty(); // not into a setting

        if (isObject)
            last = std::max(last, wire.toInput);
    }
    return last + 2;
}

auto CountObjects(const Graph& graph, const Node& node) -> ObjectCount
{
    KnownCounts known;
    return CountInto(graph, node, known);
}

} // namespace gv::model
