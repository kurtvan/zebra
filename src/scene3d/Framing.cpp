// Finding a ball round a Scene's objects and a camera to see it from. See Framing.hpp.

#include "scene3d/Framing.hpp"

#include "scene3d/Geometry.hpp"
#include "scene3d/Meshes.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gv::scene3d {

namespace {

using model::NodeType;

constexpr float kFieldOfView = 35.0f; //!< Narrower than a Camera's 60: less bent at this size.
constexpr float kTurn = -30.0f;       //!< Degrees: from the front, a little to the right...
constexpr float kTilt = -22.0f;       //!< ...and above.
constexpr float kRoomAround = 1.05f;  //!< The picture's height over the ball's.
/// The radii that a Camera's near and far planes leave room for, seen from as far as that takes.
constexpr float kSmallest = 0.03f, kLargest = 300.0f;
constexpr float kPoint = 1e-4f; //!< A ball no bigger than this is one point.

/// Half the sides of the cubes looked for a field's shape in, smallest first.
constexpr float kReaches[] = {0.5f, 2.0f, 8.0f, 32.0f};
constexpr int kSamples = 13;         //!< Along each side.
constexpr float kGroundReach = 4.0f; //!< How far from the origin a ground is framed.

constexpr float kStrays = 0.1f;      //!< The share of dots that may be out of the picture.
constexpr float kRoomToMove = 1.15f; //!< A ball for moving things, over the one they just fit in.
constexpr float kFarTooBig = 0.75f; //!< With things that fill less than this of it, it's made anew.

struct Bounds {
    Vec3 low{}, high{};
};

/// Sample `index` of kSamples along `low`..`high`.
auto SampleAt(float low, float high, int index) -> float
{
    return low + (high - low) * static_cast<float>(index) / static_cast<float>(kSamples - 1);
}

auto CornersOf(const Bounds& box) -> std::vector<Vec3>
{
    std::vector<Vec3> corners;
    for (int corner = 0; corner < 8; ++corner)
    {
        corners.push_back({(corner & 1) != 0 ? box.high[0] : box.low[0],
                           (corner & 2) != 0 ? box.high[1] : box.low[1],
                           (corner & 4) != 0 ? box.high[2] : box.low[2]});
    }
    return corners;
}

/// Points round an ellipsoid with these radii, close enough together for a ball round them.
auto RoundPoints(const Vec3& radii) -> std::vector<Vec3>
{
    std::vector<Vec3> points;
    for (int step = 0; step < 16; ++step)
    {
        const float angle = static_cast<float>(step) * std::numbers::pi_v<float> / 8.0f;
        const float along = std::cos(angle), up = std::sin(angle);
        points.push_back({radii[0] * along, radii[1] * up, 0.0f});
        points.push_back({radii[0] * along, 0.0f, radii[2] * up});
        points.push_back({0.0f, radii[1] * along, radii[2] * up});
    }
    return points;
}

auto HeightAt(const ObjectField& field, float x, float z) -> float
{
    const auto value = field::Evaluate(field.program, field.uniforms, {x, z, 0.0}).value;
    return std::min(static_cast<float>(value) * field.ground->heightScale, field.ground->ceiling);
}

auto GroundPoints(const ObjectField& field) -> std::vector<Vec3>
{
    std::vector<Vec3> points;
    for (int across = 0; across < kSamples; ++across)
    {
        for (int along = 0; along < kSamples; ++along)
        {
            const float x = SampleAt(-kGroundReach, kGroundReach, across);
            const float z = SampleAt(-kGroundReach, kGroundReach, along);
            points.push_back({x, HeightAt(field, x, z), z});
        }
    }
    return points;
}

/// The samples of `box` that are inside `field`'s shape, with a sample's room all round; nullopt
/// for none.
auto FilledPart(const ObjectField& field, const Bounds& box) -> std::optional<Bounds>
{
    std::optional<Bounds> filled;
    for (int index = 0; index < kSamples * kSamples * kSamples; ++index)
    {
        const Vec3 at{SampleAt(box.low[0], box.high[0], index % kSamples),
                      SampleAt(box.low[1], box.high[1], index / kSamples % kSamples),
                      SampleAt(box.low[2], box.high[2], index / kSamples / kSamples)};
        const auto value = field::Evaluate(field.program, field.uniforms, {at[0], at[1], at[2]});
        if (value.value >= field.level)
            continue;

        if (!filled)
            filled = Bounds{at, at};

        for (size_t axis = 0; axis < 3; ++axis)
        {
            const float room = (box.high[axis] - box.low[axis]) / static_cast<float>(kSamples - 1);
            filled->low[axis] = std::min(filled->low[axis], at[axis] - room);
            filled->high[axis] = std::max(filled->high[axis], at[axis] + room);
        }
    }
    return filled;
}

/// Where `field`'s shape is: found in the first cube it doesn't reach the sides of, then looked at
/// again there, closer. One without an end, or too small to find, is seen near its origin.
auto ShapeBounds(const ObjectField& field) -> Bounds
{
    for (const float reach : kReaches)
    {
        const Bounds cube{{-reach, -reach, -reach}, {reach, reach, reach}};
        const std::optional<Bounds> filled = FilledPart(field, cube);
        if (!filled)
            continue;

        const bool ends =
            std::ranges::all_of(filled->low, [&](float low) { return low >= -reach; }) &&
            std::ranges::all_of(filled->high, [&](float high) { return high <= reach; });
        if (ends)
            return FilledPart(field, *filled).value_or(*filled);
    }
    return {{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}};
}

/// OutlineOf, in the object's own space.
auto OwnOutline(const DrawnObject& object) -> std::vector<Vec3>
{
    if (object.particles)
        return {};
    if (object.field)
        return object.field->ground ? GroundPoints(*object.field)
                                    : CornersOf(ShapeBounds(*object.field));

    const auto [scale, thickness] = MeshSizeOf(object);
    switch (object.kind)
    {
        case NodeType::Box:
            return CornersOf({{-0.5f * scale[0], -0.5f * scale[1], -0.5f * scale[2]},
                              {0.5f * scale[0], 0.5f * scale[1], 0.5f * scale[2]}});
        case NodeType::Plane:
            return CornersOf({{-0.5f * scale[0], 0.0f, -0.5f * scale[2]},
                              {0.5f * scale[0], 0.0f, 0.5f * scale[2]}});
        case NodeType::Torus:
            return RoundPoints({scale[0] + thickness, scale[1] + thickness, thickness});
        default:
            return RoundPoints(scale);
    }
}

auto DistanceBetween(const Vec3& a, const Vec3& b) -> float
{
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

/// What a point light `distance` away leaves of its light (LightingGlsl).
auto FalloffAt(float distance) -> float
{
    return 1.0f / (1.0f + kPointFalloff * distance * distance);
}

/// `scene`, `scale` times as big. Its point lights light the middle as strongly as before.
auto Resized(Scene scene, const Vec3& middle, float scale) -> Scene
{
    Matrix resize{kIdentity};
    resize[0] = resize[5] = resize[10] = scale;

    for (DrawnObject& object : scene.objects)
        object.transform = Multiply(resize, object.transform);

    for (SceneLight& light : scene.lights)
    {
        const float distance = DistanceBetween(light.position, middle);
        light.position = MovePoint(resize, light.position);
        if (light.kind != model::LightKind::Point)
            continue;

        for (float& colour : light.colour)
            colour *= FalloffAt(distance) / FalloffAt(distance * scale);
    }
    return scene;
}

/// The middle one of `points` along each axis, which a few far-off ones hardly move.
auto MedianOf(const std::vector<Vec3>& points) -> Vec3
{
    Vec3 median{};
    std::vector<float> along(points.size());
    for (size_t axis = 0; axis < 3; ++axis)
    {
        std::ranges::transform(points, along.begin(), [&](const Vec3& at) { return at[axis]; });
        const auto half = along.begin() + static_cast<std::ptrdiff_t>(along.size() / 2);
        std::ranges::nth_element(along, half);
        median[axis] = *half;
    }
    return median;
}

/// How far back the camera stands for a ball `radius` in radius to fill the picture's height.
auto DistanceFor(float radius) -> float
{
    const float halfAngle = kFieldOfView * 0.5f * std::numbers::pi_v<float> / 180.0f;
    return radius * kRoomAround / std::sin(halfAngle);
}

/// Turns the default sun, if that's what lights `scene`, `turn` degrees round with the camera.
void TurnDefaultSun(Scene& scene, float turn)
{
    const bool isDefault = scene.lights.size() == 1 && scene.lights[0].nodeId.empty();
    if (!isDefault)
        return;

    const Matrix round = TransformMatrix({.rotateY = -turn});
    scene.lights[0].direction = TurnDirection(round, scene.lights[0].direction);
}

} // namespace

auto BallAround(std::span<const Vec3> points) -> std::optional<Ball>
{
    if (points.empty())
        return std::nullopt;

    Bounds box{points.front(), points.front()};
    for (const Vec3& point : points)
    {
        for (size_t axis = 0; axis < 3; ++axis)
        {
            box.low[axis] = std::min(box.low[axis], point[axis]);
            box.high[axis] = std::max(box.high[axis], point[axis]);
        }
    }

    Ball ball;
    for (size_t axis = 0; axis < 3; ++axis)
        ball.middle[axis] = box.low[axis] + (box.high[axis] - box.low[axis]) * 0.5f;

    for (const Vec3& point : points)
    {
        const float distance = DistanceBetween(point, ball.middle);
        if (!std::isfinite(distance))
            return std::nullopt;

        ball.radius = std::max(ball.radius, distance);
    }
    return ball;
}

auto OutlineOf(const DrawnObject& object) -> std::vector<Vec3>
{
    std::vector<Vec3> outline = OwnOutline(object);
    for (Vec3& point : outline)
        point = MovePoint(object.transform, point);

    return outline;
}

auto WithoutStrays(std::vector<Vec3> points) -> std::vector<Vec3>
{
    std::erase_if(points, [](const Vec3& point) {
        return !std::isfinite(point[0]) || !std::isfinite(point[1]) || !std::isfinite(point[2]);
    });
    if (points.empty())
        return points;

    const Vec3 middle = MedianOf(points);
    const auto kept = static_cast<std::ptrdiff_t>(
        std::ceil(static_cast<float>(points.size()) * (1.0f - kStrays)));
    std::ranges::nth_element(points, points.begin() + kept - 1, {},
                             [&](const Vec3& point) { return DistanceBetween(point, middle); });
    points.resize(static_cast<size_t>(kept));
    return points;
}

auto SteadyBall(const std::optional<Ball>& before, const Ball& now) -> Ball
{
    const Ball roomy{now.middle, now.radius * kRoomToMove};
    if (!before)
        return roomy;

    const bool isHeld = DistanceBetween(before->middle, now.middle) + now.radius <= before->radius;
    const bool isFarTooBig = roomy.radius < before->radius * kFarTooBig;
    return isHeld && !isFarTooBig ? *before : roomy;
}

auto BallAround(const Scene& scene) -> std::optional<Ball>
{
    std::vector<Vec3> points;
    for (const DrawnObject& object : scene.objects)
    {
        const std::vector<Vec3> outline = OutlineOf(object);
        points.insert(points.end(), outline.begin(), outline.end());
    }

    return BallAround(points);
}

auto Framed(Scene scene, const Ball& ball, float turn) -> Scene
{
    const float radius = ball.radius > kPoint ? ball.radius : 1.0f;
    const float seenRadius = std::clamp(radius, kSmallest, kLargest);
    const float scale = seenRadius / radius;
    if (scale != 1.0f)
        scene = Resized(std::move(scene), ball.middle, scale);

    TurnDefaultSun(scene, turn);

    const float distance = DistanceFor(seenRadius);
    CameraView& camera = scene.camera;
    camera.turn = kTurn + turn;
    camera.tilt = kTilt;
    camera.fieldOfView = kFieldOfView;
    camera.speed = 0.0f;
    camera.fog = 0.0f;
    camera.maxDistance = std::max(camera.maxDistance, distance + 2.0f * seenRadius);

    const Vec3 forward = Forward(camera);
    for (size_t axis = 0; axis < 3; ++axis)
        camera.position[axis] = ball.middle[axis] * scale - forward[axis] * distance;

    return scene;
}

} // namespace gv::scene3d
