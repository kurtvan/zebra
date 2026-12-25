#include "scene3d/Scene3d.hpp"

#include "model/SceneObjects.hpp"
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

/// `light` seen through `place`: a point light moved, a sun turned.
auto PlaceLight(SceneLight light, const Matrix& place) -> SceneLight
{
    light.position = MovePoint(place, light.position);
    light.direction = TurnDirection(place, light.direction);
    return light;
}

/// Material `node` with its settings as they are this frame, and the picture wired into it.
auto MaterialOf(const model::Graph& graph, const Node& node) -> Material
{
    const auto& params = model::ParamsOf<model::MaterialParams>(node);
    const Node* picture = graph.Upstream(node.id, model::kMaterialPictureInput);

    return {.colour = {params.red, params.green, params.blue},
            .glow = params.glow,
            .unlit = params.unlit,
            .picture = picture != nullptr ? picture->id : std::string(),
            .tile = {params.tileX, params.tileY},
            .offset = {params.offsetX, params.offsetY}};
}

/// What the nodes between an object and the Camera do to it.
struct Surroundings {
    Matrix place{kIdentity}; //!< From there to the world.
    Material material{};     //!< The nearest Material's so far: one nearer the object replaces it.
};

/// Adds the 3D objects that reach a Camera to its scene, each where the Transforms on its way put it
/// and painted by the Material nearest to it.
struct SceneBuilder {
    const model::Graph& graph;
    const model::SignalValues& signals;
    Scene& scene;

    /// Nodes that hand objects on but had none. A Camera's limit counts objects, so nothing else stops
    /// empty Join objects, wired many times into each other, from being walked for ever.
    std::set<std::string> knownEmpty{};

    /// Adds every object wired into `node`, within `around`.
    void AddObjectsWiredInto(const Node& node, const Surroundings& around)
    {
        for (const Node* wired : model::WiredObjects(graph, node))
        {
            if (knownEmpty.contains(wired->id))
                continue;

            const size_t before = CountAdded();
            AddObject(model::ModulatedNode(graph, *wired, signals), around);

            if (CountAdded() == before)
                knownEmpty.insert(wired->id);
        }
    }

    auto CountAdded() const -> size_t
    {
        return scene.objects.size() + scene.lights.size();
    }

    void AddObject(const Node& object, const Surroundings& around)
    {
        if (model::HandsOnObjects(object))
        {
            AddObjectsWiredInto(object, Within(around, object));
            return;
        }

        if (model::Def(object.type).glows)
        {
            scene.lights.push_back(PlaceLight(LightOf(object), around.place));
            return;
        }

        DrawnObject drawn{object.type, object.id, {}, around.place, around.material};
        for (const auto& param : model::ParamsFor(object))
            drawn.params[param.name] = param.get(object, param);
        if (object.type == model::NodeType::Particles)
        {
            // Dots have no surface: their colours are their own.
            drawn.particles = model::ParamsOf<model::ParticlesParams>(object);
            drawn.material = {};
        }
        scene.objects.push_back(std::move(drawn));
    }

    /// `around`, for the objects that `node` hands on: moved by a Transform, painted by a Material.
    [[nodiscard]] auto Within(Surroundings around, const Node& node) const -> Surroundings
    {
        if (node.type == model::NodeType::Transform)
        {
            const auto& params = model::ParamsOf<model::TransformParams>(node);
            around.place = Multiply(around.place, TransformMatrix(params));
        }

        if (node.type == model::NodeType::Material)
            around.material = MaterialOf(graph, node);

        return around;
    }
};

/// Every node whose 3D objects reach `camera`, and the Camera: what's wired into it, and into those.
auto NodesReaching(const model::Graph& graph, const Node& camera) -> std::set<std::string>
{
    std::set<std::string> reached{camera.id};
    std::vector<const Node*> toVisit{&camera};

    while (!toVisit.empty())
    {
        const Node* node = toVisit.back();
        toVisit.pop_back();

        for (const Node* object : model::WiredObjects(graph, *node))
        {
            if (reached.insert(object->id).second)
                toVisit.push_back(object);
        }
    }
    return reached;
}

} // namespace

auto SceneOf(const model::Graph& graph,
             const model::Node& camera,
             const model::SignalValues& signals) -> Scene
{
    Scene scene;
    const Node seen = model::ModulatedNode(graph, camera, signals);
    const auto& params = model::ParamsOf<model::CameraParams>(seen);
    scene.camera = {{params.x, params.y, params.z},
                    params.turn,
                    params.tilt,
                    params.fieldOfView,
                    params.speed,
                    {params.red, params.green, params.blue}};

    SceneBuilder{graph, signals, scene}.AddObjectsWiredInto(seen, {});

    if (scene.lights.empty())
    {
        Node sun{.type = model::NodeType::Light, .params = model::LightParams{}};
        scene.lights.push_back(LightOf(sun));
    }
    return scene;
}

auto PicturesOn(const Scene& scene) -> std::vector<std::string>
{
    std::vector<std::string> pictures;

    for (const DrawnObject& object : scene.objects)
    {
        const std::string& picture = object.material.picture;
        const bool isNew = std::ranges::find(pictures, picture) == pictures.end();

        if (!picture.empty() && isNew)
            pictures.push_back(picture);
    }
    return pictures;
}

auto CameraGraph(const model::Graph& graph, const model::Node& camera) -> model::Graph
{
    // The Camera and its objects, then whatever is wired into them.
    const std::set<std::string> seen = NodesReaching(graph, camera);
    std::set<std::string> kept = seen;
    model::Graph part;

    for (const auto& wire : graph.wires)
    {
        if (seen.contains(wire.toNode))
        {
            part.wires.push_back(wire);
            kept.insert(wire.fromNode);
        }
    }

    const auto isKept = [&](const Node& node) { return kept.contains(node.id); };
    std::ranges::copy_if(graph.nodes, std::back_inserter(part.nodes), isKept);
    return part;
}

} // namespace gv::scene3d
