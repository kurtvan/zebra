// What a 3D object node's preview shows (ObjectPreview.hpp).

#include "thumbnails/ObjectPreview.hpp"

#include "model/SceneObjects.hpp"
#include "scene3d/Framing.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>
#include <cmath>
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

/// Adds a node that isn't in the show.
void AddOwnNode(model::Graph& part, const char* id, NodeType type, model::NodeParams params)
{
    model::Node node;
    node.id = id;
    node.type = type;
    node.params = std::move(params);
    part.nodes.push_back(std::move(node));
}

auto MiddleOf(const std::vector<Vec3>& points) -> Vec3
{
    Vec3 middle{};
    for (const Vec3& point : points)
    {
        for (size_t axis = 0; axis < 3; ++axis)
            middle[axis] += point[axis] / static_cast<float>(points.size());
    }
    return middle;
}

/// A plain sphere for `lights` to light: at the origin for suns, and with point lights in front of
/// and above it, as big as they're spread.
auto SphereLitBy(const std::vector<scene3d::SceneLight>& lights) -> scene3d::DrawnObject
{
    std::vector<Vec3> points;
    for (const scene3d::SceneLight& light : lights)
    {
        if (light.kind == model::LightKind::Point)
            points.push_back(light.position);
    }

    const Vec3 middle = MiddleOf(points);
    float size = 1.0f;
    for (const Vec3& point : points)
    {
        size = std::max(
            size, std::hypot(point[0] - middle[0], point[1] - middle[1], point[2] - middle[2]));
    }

    scene3d::DrawnObject sphere{.kind = NodeType::Sphere, .nodeId = kSphere};
    sphere.params = {{"radius", size}, {"detail", static_cast<float>(kSphereDetail)}};
    if (points.empty())
        return sphere;

    constexpr Vec3 kToLight{0.4f, 1.3f, 1.8f}; // for a sphere 1 in radius
    for (size_t axis = 0; axis < 3; ++axis)
        sphere.transform[12 + axis] = middle[axis] - kToLight[axis] * size;
    return sphere;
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
                           const scene3d::Scene* compiled) -> std::optional<scene3d::Scene>
{
    const model::Node* camera = part.Find(kCamera);
    if (camera == nullptr || !IsWithinReason(part, *camera))
        return std::nullopt;

    scene3d::Scene scene = scene3d::SceneOf(part, *camera, signals, compiled);
    std::erase_if(scene.objects, [](const auto& object) { return object.particles.has_value(); });
    scene.particles.clear();

    const bool hasOwnLights = !scene.lights.front().nodeId.empty();
    if (scene.objects.empty() && !hasOwnLights)
        return std::nullopt;

    if (scene.objects.empty())
        scene.objects.push_back(SphereLitBy(scene.lights));

    return scene;
}

auto FramedScene(ObjectPreviewJob job) -> scene3d::Scene
{
    const std::optional<scene3d::Ball> ball = scene3d::BallAround(job.scene);
    return ball ? scene3d::Framed(std::move(job.scene), *ball, job.turn) : std::move(job.scene);
}

} // namespace gv::thumbnails
