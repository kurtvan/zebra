#include "scene3d/Scene3d.hpp"

#include "model/SceneObjects.hpp"
#include "scene3d/FieldSurfaces.hpp"
#include "scene3d/Geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <set>

namespace gv::scene3d {

namespace {

using model::Node;

auto Radians(float degrees) -> float
{
    return degrees * std::numbers::pi_v<float> / 180.0f;
}

auto LightOf(const Node& node) -> SceneLight
{
    const auto& params = model::ParamsOf<model::LightParams>(node);
    SceneLight light;
    light.kind = params.kind;
    light.nodeId = node.id;
    light.colour = {params.red * params.brightness, params.green * params.brightness, params.blue * params.brightness};
    const float turn = Radians(params.turn);
    const float tilt = Radians(params.tilt);
    light.direction = {std::sin(turn) * std::cos(tilt), std::sin(tilt), -std::cos(turn) * std::cos(tilt)};
    light.position = {params.x, params.y, params.z};
    return light;
}

/// The field wired into `node`, with this frame's numbers: `compiled`'s if it was compiled before. Nullopt
/// when nothing is wired in, or it doesn't compile.
auto FieldOf(const model::Graph& graph,
             const Node& node,
             const model::SignalValues& signals,
             const Scene* compiled) -> std::optional<ObjectField>
{
    const model::Wire* wire = graph.WireInto(node.id, 0);
    if (wire == nullptr)
        return std::nullopt;

    std::optional<ObjectField> field;
    if (compiled != nullptr)
    {
        const auto before = std::ranges::find(compiled->objects, node.id, &DrawnObject::nodeId);
        if (before == compiled->objects.end())
            return std::nullopt; // it didn't compile then, and wouldn't now
        field = before->field;
    }
    else
        field = ObjectField{field::Compile(graph, wire->fromNode, wire->fromOutput), {}};

    if (!field || !field->program.error.empty())
        return std::nullopt;

    field->uniforms = field::UniformValues(field->program, graph, signals);
    return field;
}

auto GroundSurfaceOf(const model::FieldGroundParams& params) -> GroundSurface
{
    return {.heightScale = params.heightScale,
            .ceiling = params.ceiling,
            .low = params.low,
            .high = params.high,
            .lowColour = {params.lowRed, params.lowGreen, params.lowBlue},
            .highColour = {params.highRed, params.highGreen, params.highBlue},
            .steepColour = {params.steepRed, params.steepGreen, params.steepBlue},
            .steepness = params.steepness};
}

/// `node`, its settings already moved by their wires, as an object to draw; nullopt for one made by a field
/// with no field.
auto DrawnObjectOf(const model::Graph& graph,
                   const Node& node,
                   const model::SignalValues& signals,
                   const Scene* compiled) -> std::optional<DrawnObject>
{
    DrawnObject drawn;
    drawn.kind = node.type;
    drawn.nodeId = node.id;
    for (const auto& param : model::ParamsFor(node))
        drawn.params[param.name] = param.get(node, param);
    if (node.type == model::NodeType::Particles)
        drawn.particles = model::ParamsOf<model::ParticlesParams>(node);

    if (!model::IsMadeByField(node))
        return drawn;

    drawn.field = FieldOf(graph, node, signals, compiled);
    if (!drawn.field)
        return std::nullopt;

    if (node.type == model::NodeType::FieldGround)
    {
        drawn.field->ground = GroundSurfaceOf(model::ParamsOf<model::FieldGroundParams>(node));
        return drawn;
    }

    drawn.field->level = model::ParamsOf<model::FieldShapeParams>(node).level;
    return drawn;
}

auto CameraViewOf(const model::CameraParams& params) -> CameraView
{
    return {.position = {params.x, params.y, params.z},
            .turn = params.turn,
            .tilt = params.tilt,
            .fieldOfView = params.fieldOfView,
            .speed = params.speed,
            .background = {params.red, params.green, params.blue},
            .fog = params.fog,
            .shadowSteps = static_cast<int>(std::lround(params.shadowSteps)),
            .shadowSoftness = params.shadowSoftness,
            .maxSteps = static_cast<int>(std::lround(params.maxSteps)),
            .maxDistance = params.maxDistance};
}

/// `light` seen through `place`: a point light moved, a sun turned.
auto PlaceLight(SceneLight light, const Matrix& place) -> SceneLight
{
    light.position = MovePoint(place, light.position);
    light.direction = TurnDirection(place, light.direction);
    return light;
}

/// Adds the 3D objects that reach a Camera to its scene, each where the Transforms on its way put it.
struct SceneBuilder {
    const model::Graph& graph;
    const model::SignalValues& signals;
    const Scene* compiled; //!< SceneOf's: an earlier scene, whose fields are compiled.
    Scene& scene;
    int fieldObjects{0}; //!< How many of the scene's objects fields make.

    /// Nodes that hand objects on but had none. A Camera's limit counts objects, so nothing else stops
    /// empty Join objects, wired many times into each other, from being walked for ever.
    std::set<std::string> knownEmpty{};

    /// Adds every object wired into `node`, within `place`: the transform from there to the world.
    void AddObjectsWiredInto(const Node& node, const Matrix& place)
    {
        for (const Node* wired : model::WiredObjects(graph, node))
        {
            if (knownEmpty.contains(wired->id))
                continue;

            const size_t before = CountAdded();
            AddObject(model::ModulatedNode(graph, *wired, signals), place);

            if (CountAdded() == before)
                knownEmpty.insert(wired->id);
        }
    }

    auto CountAdded() const -> size_t
    {
        return scene.objects.size() + scene.lights.size();
    }

    void AddObject(const Node& object, const Matrix& place)
    {
        if (object.type == model::NodeType::Transform)
        {
            const auto& params = model::ParamsOf<model::TransformParams>(object);
            AddObjectsWiredInto(object, Multiply(place, TransformMatrix(params)));
            return;
        }

        if (model::HandsOnObjects(object))
        {
            AddObjectsWiredInto(object, place);
            return;
        }

        if (model::Def(object.type).glows)
        {
            scene.lights.push_back(PlaceLight(LightOf(object), place));
            return;
        }

        AddDrawnObject(object, place);
    }

    void AddDrawnObject(const Node& object, const Matrix& place)
    {
        const bool isMadeByField = model::IsMadeByField(object);
        if (isMadeByField && fieldObjects == model::kMaxCameraFieldObjects)
            return;

        auto drawn = DrawnObjectOf(graph, object, signals, compiled);
        if (!drawn)
            return;

        drawn->transform = place;
        scene.objects.push_back(std::move(*drawn));
        fieldObjects += isMadeByField ? 1 : 0;
    }
};

/// The nodes that make what `node` shows a Camera: the 3D objects and the fields wired into it.
auto WiredObjectsAndFields(const model::Graph& graph, const Node& node) -> std::vector<const Node*>
{
    std::vector<const Node*> makers = model::WiredObjects(graph, node);

    for (const auto& wire : graph.wires)
    {
        const Node* from = wire.toNode == node.id ? graph.Find(wire.fromNode) : nullptr;

        if (from != nullptr && model::OutputKind(*from, wire.fromOutput) == model::PortKind::Field)
            makers.push_back(from);
    }
    return makers;
}

/// Every node whose 3D objects reach `camera`, those objects' fields, and the Camera: what's wired into it, and into those.
auto NodesReaching(const model::Graph& graph, const Node& camera) -> std::set<std::string>
{
    std::set<std::string> reached{camera.id};
    std::vector<const Node*> toVisit{&camera};

    while (!toVisit.empty())
    {
        const Node* node = toVisit.back();
        toVisit.pop_back();

        for (const Node* maker : WiredObjectsAndFields(graph, *node))
        {
            if (reached.insert(maker->id).second)
                toVisit.push_back(maker);
        }
    }
    return reached;
}

} // namespace

auto SceneOf(const model::Graph& graph,
             const model::Node& camera,
             const model::SignalValues& signals,
             const Scene* compiled) -> Scene
{
    Scene scene;
    const Node seen = model::ModulatedNode(graph, camera, signals);
    scene.camera = CameraViewOf(model::ParamsOf<model::CameraParams>(seen));

    SceneBuilder{graph, signals, compiled, scene}.AddObjectsWiredInto(seen, kIdentity);

    if (scene.lights.empty())
    {
        Node sun{.type = model::NodeType::Light, .params = model::LightParams{}};
        scene.lights.push_back(LightOf(sun));
    }

    scene.surfacesGlsl = compiled != nullptr ? compiled->surfacesGlsl : SurfacesGlsl(scene.objects);
    return scene;
}

auto CameraGraph(const model::Graph& graph, const model::Node& camera) -> model::Graph
{
    // The Camera and its objects, then whatever is wired into them.
    const std::set<std::string> seen = NodesReaching(graph, camera);
    std::set<std::string> kept = seen;
    model::Graph part;

    for (const auto& wire : graph.wires)
    {
        if (!seen.contains(wire.toNode))
            continue;

        part.wires.push_back(wire);
        kept.insert(wire.fromNode);
    }

    const auto isKept = [&](const Node& node) { return kept.contains(node.id); };
    std::ranges::copy_if(graph.nodes, std::back_inserter(part.nodes), isKept);
    return part;
}

} // namespace gv::scene3d
