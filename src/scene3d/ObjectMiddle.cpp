// The middle of wired-in 3D objects (see ObjectMiddle.hpp). Each node is worked out once, as a sum
// and a count, so objects joined again and again don't take forever to walk.

#include "scene3d/ObjectMiddle.hpp"

#include "model/SceneObjects.hpp"
#include "scene3d/Geometry.hpp"

#include <map>
#include <string>

namespace gv::scene3d {

namespace {

using model::Node;

/// The centres of some objects added up, and how many there are.
struct Centres {
    WorldPoint sum{};
    double count{0.0};

    void Add(const Centres& other)
    {
        for (size_t axis = 0; axis < 3; ++axis)
            sum[axis] += other.sum[axis];

        count += other.count;
    }

    auto Middle() const -> std::optional<WorldPoint>
    {
        if (count <= 0.0)
            return std::nullopt;

        return WorldPoint{sum[0] / count, sum[1] / count, sum[2] / count};
    }
};

auto OneAt(double x, double y, double z) -> Centres
{
    return {{x, y, z}, 1.0};
}

/// `centres`, each moved by `transform`.
auto Moved(const Centres& centres, const Matrix& transform) -> Centres
{
    const auto middle = centres.Middle();

    if (!middle)
        return centres;

    const WorldPoint turned = DirectionThrough(transform, *middle);
    Centres moved{{}, centres.count};

    for (size_t axis = 0; axis < 3; ++axis)
        moved.sum[axis] = (turned[axis] + transform[12 + axis]) * centres.count;

    return moved;
}

struct CentreWalk {
    const model::Graph& graph;
    const model::SignalValues& signals;
    std::map<std::string, Centres> known{};

    /// The centres of the objects wired into `node`.
    auto CentresWiredInto(const Node& node) -> Centres
    {
        Centres centres;

        for (const Node* wired : model::WiredObjects(graph, node))
            centres.Add(CentresOf(*wired));

        return centres;
    }

    auto CentresOf(const Node& object) -> Centres
    {
        const auto found = known.find(object.id);

        if (found != known.end())
            return found->second;

        const Centres centres = WorkOutCentres(model::ModulatedNode(graph, object, signals));
        known[object.id] = centres;
        return centres;
    }

    auto WorkOutCentres(const Node& object) -> Centres
    {
        if (object.type == model::NodeType::Transform)
        {
            const auto& params = model::ParamsOf<model::TransformParams>(object);
            return Moved(CentresWiredInto(object), TransformMatrix(params));
        }

        if (model::HandsOnObjects(object))
            return CentresWiredInto(object);

        if (model::Def(object.type).glows)
        {
            const auto& light = model::ParamsOf<model::LightParams>(object);
            return OneAt(light.x, light.y, light.z);
        }

        if (object.type == model::NodeType::Particles)
            return CentreOfParticles(object);

        const bool isUnmade =
            object.type == model::NodeType::FieldShape && graph.WireInto(object.id, 0) == nullptr;
        if (object.type == model::NodeType::FieldGround || isUnmade)
            return {};

        return OneAt(0.0, 0.0, 0.0); // every other object is built round its own origin
    }

    /// Where dots start: on the objects they're emitted from, else the middle of their shape.
    auto CentreOfParticles(const Node& node) -> Centres
    {
        const auto emitting = CentresWiredInto(node).Middle();

        if (emitting)
            return OneAt((*emitting)[0], (*emitting)[1], (*emitting)[2]);

        const auto& params = model::ParamsOf<model::ParticlesParams>(node);
        return OneAt(params.x, params.y, params.z);
    }
};

} // namespace

auto MiddleOfWired(const model::Graph& graph,
                   const model::Node& node,
                   int input,
                   const model::SignalValues& signals) -> std::optional<WorldPoint>
{
    const Node* wired = graph.Upstream(node.id, input);

    if (wired == nullptr || model::OutputKind(*wired) != model::PortKind::Scene3D)
        return std::nullopt;

    return CentreWalk{graph, signals}.CentresOf(*wired).Middle();
}

} // namespace gv::scene3d
