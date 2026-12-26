#include "scene3d/Scene3d.hpp"

#include "model/SceneObjects.hpp"
#include "scene3d/FieldSurfaces.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ObjectMiddle.hpp"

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

/// The field wired into input `input` of Particles node `node`, which a stream keeps in `kept`:
/// `compiled`'s if it was compiled before. Nullopt when nothing is wired in, or it doesn't compile.
auto ParticleProgramOf(const model::Graph& graph,
                       const Node& node,
                       int input,
                       std::optional<ParticleField> ParticleStream::* kept,
                       const Scene* compiled) -> std::optional<field::FieldProgram>
{
    if (compiled != nullptr)
    {
        const auto before =
            std::ranges::find(compiled->particles, node.id, &ParticleStream::nodeId);
        const bool hadOne = before != compiled->particles.end() && (*before).*kept;
        return hadOne ? std::optional(((*before).*kept)->program) : std::nullopt;
    }

    const model::Wire* wire = graph.WireInto(node.id, input);
    if (wire == nullptr)
        return std::nullopt;

    auto program = field::Compile(graph, wire->fromNode, wire->fromOutput);
    return program.error.empty() ? std::optional(std::move(program)) : std::nullopt;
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
            .maxDistance = params.maxDistance,
            .lookAtAmount = params.lookAtAmount};
}

/// What `camera`, its settings moved by their wires, rides this frame; nullopt: nothing.
auto RideOf(const model::Graph& graph, const Node& camera, const model::SignalValues& signals)
    -> std::optional<Mount>
{
    auto mount = MountOfWired(graph, camera, model::kCameraRideOnInput, signals);

    if (mount && !model::ParamsOf<model::CameraParams>(camera).turnWithIt)
        mount->axes = kSceneAxes;

    return mount;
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

/// What of `material` shows on `object`.
auto PaintOn(const DrawnObject& object, const Material& material) -> Material
{
    if (object.particles)
        return {}; // dots have no surface: their colours are their own

    if (object.field)
        return {.colour =
                    material.colour}; // its rays draw no more of it, and a ground's not even that

    return material;
}

/// How many dots Particles node `node` starts at once now: its burst size for each time its Burst wire
/// has turned on since the last frame drawn, as the size was then.
auto BurstNow(const model::Graph& graph,
              const Node& node,
              const model::SignalValues& signals,
              const EarlierSignals& earlier) -> int
{
    const auto wired = model::WiredParams(graph, node);
    const model::SignalValues* before = earlier.drawn;
    float started = 0.0f;

    const auto addIfTurnedOn = [&](const model::SignalValues& now) {
        const Node moved = model::ModulatedNode(node, wired, now, before);
        const auto& settings = model::ParamsOf<model::ParticlesParams>(moved);

        started += settings.burst >= 0.5f ? settings.burstSize : 0.0f;
        before = &now;
    };

    for (const model::SignalValues& missed : earlier.missed)
        addIfTurnedOn(missed);

    addIfTurnedOn(signals);
    return static_cast<int>(std::min(started, static_cast<float>(model::kMostParticles)));
}

/// Adds the 3D objects that reach a Camera to its scene, each where the Transforms on its way put it
/// and painted by the Material nearest to it.
struct SceneBuilder {
    const model::Graph& graph;
    const model::SignalValues& signals;
    const Scene* compiled; //!< SceneOf's: an earlier scene, whose fields are compiled.
    const EarlierSignals& earlier;
    Scene& scene;
    int fieldObjects{0}; //!< How many of the scene's objects fields make.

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

        AddDrawnObject(object, around);
    }

    void AddDrawnObject(const Node& object, const Surroundings& around)
    {
        const bool isMadeByField = model::IsMadeByField(object);
        if (isMadeByField && fieldObjects == model::kMaxCameraFieldObjects)
            return;

        auto drawn = DrawnObjectOf(graph, object, signals, compiled);
        if (!drawn)
            return;

        if (drawn->particles)
            AddStreamOf(object, around.place);

        drawn->transform = around.place;
        drawn->material = PaintOn(*drawn, around.material);

        scene.objects.push_back(std::move(*drawn));
        fieldObjects += isMadeByField ? 1 : 0;
    }

    /// Adds what moves Particles node `node`, its settings already moved by their wires, unless it
    /// has reached the scene another way too. `place` is where its dots are drawn.
    void AddStreamOf(const Node& node, const Matrix& place)
    {
        const bool added = std::ranges::any_of(scene.particles, [&](const ParticleStream& stream) {
            return stream.nodeId == node.id;
        });
        if (added)
            return;

        ParticleStream stream{node.id, model::ParamsOf<model::ParticlesParams>(node)};
        stream.burst = BurstNow(graph, *graph.Find(node.id), signals, earlier);

        stream.push = FieldInto(node, model::kPushInput, &ParticleStream::push, place);
        stream.where = FieldInto(node, model::kWhereInput, &ParticleStream::where, place);

        // Placed by the Transforms on their way to the node, not by those after it: these carry the
        // whole stream.
        Scene emitting;
        SceneBuilder{graph, signals, compiled, earlier, emitting}.AddObjectsWiredInto(node, {});
        stream.emitsFrom = std::move(emitting.objects);
        scene.particles.push_back(std::move(stream));
    }

    /// The field wired into input `input` of Particles node `node`, with its numbers this frame.
    [[nodiscard]] auto FieldInto(const Node& node,
                                 int input,
                                 std::optional<ParticleField> ParticleStream::* kept,
                                 const Matrix& place) const -> std::optional<ParticleField>
    {
        auto program = ParticleProgramOf(graph, node, input, kept, compiled);
        if (!program)
            return std::nullopt;

        auto uniforms = field::UniformValues(*program, graph, signals);
        return ParticleField{std::move(*program), std::move(uniforms), place};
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

/// The nodes wired into `node` that matter to `camera`: what makes its 3D objects and, for the
/// Camera itself, its Look at target and what it rides (not drawn, but where they are matters).
auto NodesFeeding(const model::Graph& graph, const Node& node, const Node& camera)
    -> std::vector<const Node*>
{
    std::vector<const Node*> feeding = WiredObjectsAndFields(graph, node);

    if (node.id != camera.id)
        return feeding;

    for (const int input : {model::kCameraLookAtInput, model::kCameraRideOnInput})
    {
        const Node* followed = graph.Upstream(camera.id, input);

        if (followed != nullptr)
            feeding.push_back(followed);
    }

    return feeding;
}

/// Every node whose 3D objects reach `camera`, that it looks at or that it rides, those objects'
/// fields, and the Camera: what's wired into it, and into those.
auto NodesReaching(const model::Graph& graph, const Node& camera) -> std::set<std::string>
{
    std::set<std::string> reached{camera.id};
    std::vector<const Node*> toVisit{&camera};

    while (!toVisit.empty())
    {
        const Node* node = toVisit.back();
        toVisit.pop_back();

        for (const Node* feeder : NodesFeeding(graph, *node, camera))
        {
            const bool isNew = reached.insert(feeder->id).second;

            if (isNew)
                toVisit.push_back(feeder);
        }
    }

    return reached;
}

} // namespace

auto SceneOf(const model::Graph& graph,
             const model::Node& camera,
             const model::SignalValues& signals,
             const Scene* compiled,
             const EarlierSignals& earlier) -> Scene
{
    Scene scene;
    const Node seen = model::ModulatedNode(graph, camera, signals);
    scene.camera = CameraViewOf(model::ParamsOf<model::CameraParams>(seen));
    scene.camera.lookAt = MiddleOfWired(graph, camera, model::kCameraLookAtInput, signals);

    scene.camera.ride = RideOf(graph, seen, signals);

    SceneBuilder{graph, signals, compiled, earlier, scene}.AddObjectsWiredInto(seen, {});

    if (scene.lights.empty())
    {
        Node sun{.type = model::NodeType::Light, .params = model::LightParams{}};
        scene.lights.push_back(LightOf(sun));
    }

    scene.surfacesGlsl = compiled != nullptr ? compiled->surfacesGlsl : SurfacesGlsl(scene.objects);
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
