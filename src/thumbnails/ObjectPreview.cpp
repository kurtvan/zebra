// What a 3D object node's preview shows (ObjectPreview.hpp).

#include "thumbnails/ObjectPreview.hpp"

#include "model/SceneObjects.hpp"
#include "scene3d/Framing.hpp"
#include "scene3d/Geometry.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace gv::thumbnails {

namespace {

using model::NodeType;
using scene3d::Vec3;

// No node of a show has these ids.
constexpr const char* kCamera = "<preview camera>";
constexpr const char* kSphere = "<preview sphere>";

/// Behind the objects: lighter than black, so an unlit side still stands out from it.
constexpr float kBackground = 0.12f;
constexpr int kSphereDetail = 48;
/// From the middle of the point lights to the middle of the sphere they light, 1 in radius.
constexpr Vec3 kFromLight{-0.4f, -1.3f, -1.8f};

/// Adds a node that isn't in the show.
void AddOwnNode(model::Graph& part, const char* id, NodeType type, model::NodeParams params)
{
    model::Node node;
    node.id = id;
    node.type = type;
    node.params = std::move(params);
    part.nodes.push_back(std::move(node));
}

/// Adds a plain sphere for `scene`'s lights to light: at the origin for suns, and with point lights
/// in front of and above it. Lights far apart are brought together round it: where they are, none
/// would reach it.
void AddSphereToLight(scene3d::Scene& scene)
{
    std::vector<Vec3> points;
    for (const scene3d::SceneLight& light : scene.lights)
    {
        if (light.kind == model::LightKind::Point)
            points.push_back(light.position);
    }

    scene3d::DrawnObject sphere{.kind = NodeType::Sphere, .nodeId = kSphere};
    sphere.params = {{"radius", 1.0f}, {"detail", static_cast<float>(kSphereDetail)}};

    const std::optional<scene3d::Ball> around = scene3d::BallAround(points);
    if (around)
    {
        const float closer = 1.0f / std::max(1.0f, around->radius);
        for (scene3d::SceneLight& light : scene.lights)
        {
            for (size_t axis = 0; axis < 3; ++axis)
                light.position[axis] = (light.position[axis] - around->middle[axis]) * closer;
        }
        std::ranges::copy(kFromLight, sphere.transform.begin() + 12);
    }

    scene.objects.push_back(std::move(sphere));
}

/// `places`, of `object`'s dots, where its Transforms put them, but for the strays.
auto DotsInScene(const scene3d::DrawnObject& object, std::vector<Vec3> places) -> std::vector<Vec3>
{
    for (Vec3& place : places)
        place = scene3d::MovePoint(object.transform, place);

    return scene3d::WithoutStrays(std::move(places));
}

auto LargestDotRadius(const scene3d::DrawnObject& object) -> float
{
    const model::ParticlesParams& look = *object.particles;
    return 0.5f * std::max(look.startSize, look.endSize) * scene3d::DotScale(object.transform);
}

/// Whether a Camera would take what's wired into `camera`. Joined again and again, a few nodes can
/// make more objects than there's time to walk.
auto IsWithinReason(const model::Graph& part, const model::Node& camera) -> bool
{
    const model::ObjectCount count = model::CountObjects(part, camera);
    return count.drawn + count.lights <= model::kMaxSeenObjects;
}

} // namespace

auto PartForObjectPreview(const model::Graph& flat, const std::string& node) -> model::Graph
{
    model::Graph part = UpstreamPart(flat, node);
    const model::Node* shown = part.Find(node);
    if (shown == nullptr)
        return {};

    if (shown->type == NodeType::Material)
    {
        AddOwnNode(part, kSphere, NodeType::Sphere,
                   model::SphereParams{.radius = 1.0f, .detail = kSphereDetail});
        model::Connect(part, kSphere, node, model::kMaterialObjectInput);
    }

    AddOwnNode(part, kCamera, NodeType::Camera,
               model::CameraParams{.red = kBackground, .green = kBackground, .blue = kBackground});
    model::Connect(part, node, kCamera, 0, {}, ObjectOutput(*part.Find(node)));
    return part;
}

auto SceneForObjectPreview(const model::Graph& part,
                           const model::SignalValues& signals,
                           const scene3d::Scene* compiled,
                           const scene3d::DotsByNode& dots) -> std::optional<scene3d::Scene>
{
    const model::Node* camera = part.Find(kCamera);
    if (camera == nullptr || !IsWithinReason(part, *camera))
        return std::nullopt;

    scene3d::Scene scene = scene3d::SceneOf(part, *camera, signals, compiled);
    std::erase_if(scene.objects, [&](const scene3d::DrawnObject& object) {
        return object.particles && !dots.contains(object.nodeId);
    });
    scene.particles.clear();

    const bool hasOwnLights = !scene.lights.front().nodeId.empty();
    if (scene.objects.empty() && !hasOwnLights)
        return std::nullopt;

    if (scene.objects.empty())
        AddSphereToLight(scene);

    return scene;
}

auto BallAroundAll(const scene3d::Scene& scene, const DotPlaces& places)
    -> std::optional<scene3d::Ball>
{
    std::vector<Vec3> points;
    float dotRadius = 0.0f;
    for (const scene3d::DrawnObject& object : scene.objects)
    {
        const auto found = places.find(object.nodeId);
        const bool hasDots = object.particles && found != places.end();
        const auto own = hasDots ? DotsInScene(object, found->second) : scene3d::OutlineOf(object);
        points.insert(points.end(), own.begin(), own.end());
        if (hasDots)
            dotRadius = std::max(dotRadius, LargestDotRadius(object));
    }

    std::optional<scene3d::Ball> ball = scene3d::BallAround(points);
    if (ball)
        ball->radius += dotRadius;

    return ball;
}

auto FramedScene(ObjectPreviewJob job, const std::optional<scene3d::Ball>& ball) -> scene3d::Scene
{
    return ball ? scene3d::Framed(std::move(job.scene), *ball, job.turn) : std::move(job.scene);
}

auto FramedScene(ObjectPreviewJob job) -> scene3d::Scene
{
    const std::optional<scene3d::Ball> ball = scene3d::BallAround(job.scene);
    return FramedScene(std::move(job), ball);
}

} // namespace gv::thumbnails
