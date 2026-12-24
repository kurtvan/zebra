#include "model/SceneObjects.hpp"

#include "model/nodes/NodeDef.hpp"

namespace gv::model {

auto HandsOnObjects(const Node& node) -> bool
{
    const NodeDef& def = Def(node.type);
    const bool takesObjects =
        def.inputKind != nullptr && def.inputKind(node, 0) == PortKind::Scene3D;

    return takesObjects && OutputKind(node) == PortKind::Scene3D;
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

auto CountObjects(const Graph& graph, const Node& node) -> ObjectCount
{
    ObjectCount count;

    for (const Node* object : WiredObjects(graph, node))
    {
        if (HandsOnObjects(*object))
        {
            const ObjectCount inner = CountObjects(graph, *object);
            count.drawn += inner.drawn;
            count.lights += inner.lights;
        }
        else if (Def(object->type).glows)
            ++count.lights;
        else
            ++count.drawn;
    }
    return count;
}

} // namespace gv::model
