// IsValueOnlyEdit: the check behind the app's cheap engine update for slider drags.

#include "model/EditKind.hpp"

#include "model/nodes/NodeDef.hpp"

namespace gv::model {

namespace {

/// `base` with every setting value of `source` copied in. The values go through their setters,
/// which may round them, so a node compared this way is compared the same way it is set.
auto WithValuesOf(const Node& base, const Node& source) -> Node
{
    Node probe = base;
    const bool sameKind = base.type == source.type && base.params.index() == source.params.index();
    if (!sameKind)
        return probe;

    for (const ParamDef& param : ParamsFor(source))
    {
        const bool settable = param.get != nullptr && param.set != nullptr && !param.lost;
        if (settable)
            param.set(probe, param, param.get(source, param));
    }
    return probe;
}

auto SameButValues(const Graph& before, const Graph& after) -> bool
{
    const bool sameShape = before.wires == after.wires && before.nodes.size() == after.nodes.size();
    if (!sameShape)
        return false;

    for (size_t i = 0; i < before.nodes.size(); ++i)
    {
        const Node moved = WithValuesOf(before.nodes[i], after.nodes[i]);
        const Node same = WithValuesOf(after.nodes[i], after.nodes[i]);

        if (moved != same)
            return false;
    }
    return true;
}

auto SameSceneButValues(const Scene& before, const Scene& after) -> bool
{
    const bool sameName = before.id == after.id && before.name == after.name;
    const bool sameTiming = before.beatHit == after.beatHit && before.cc20Value == after.cc20Value;
    const bool sameFiles = before.missingFiles == after.missingFiles &&
                           before.graph.missingFiles == after.graph.missingFiles;
    const bool sameFields = sameName && sameTiming && sameFiles;

    return sameFields && SameButValues(before.graph, after.graph);
}

} // namespace

auto IsValueOnlyEdit(const Performance& before, const Performance& after) -> bool
{
    const bool sameShow = before.version == after.version && before.name == after.name &&
                          before.canvas == after.canvas && before.timeline == after.timeline &&
                          before.scenes.size() == after.scenes.size();
    if (!sameShow)
        return false;

    for (size_t i = 0; i < before.scenes.size(); ++i)
    {
        if (!SameSceneButValues(before.scenes[i], after.scenes[i]))
            return false;
    }
    return true;
}

} // namespace gv::model
