// A Camera drawing objects made by fields (scene3d::FieldSurfacesPass): where they are, how they're lit, and how
// they mix with triangles by depth.

#include "gl/FieldPatch.hpp"
#include "gl/TestLane.hpp"
#include "model/nodes/FieldDistanceNode.hpp"
#include "model/nodes/FieldSpaceNode.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ParticlesPass.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace gv;
using model::NodeType;
using scene3d::Vec3;
using test::DrawFields;
using test::kBackground;
using test::kMiddle;
using test::Patch;

namespace {

/// Four still red dots at the origin once a second has passed, each as wide as 1.
auto RedDots() -> scene3d::DrawnObject
{
    model::ParticlesParams dots;
    dots.shape = model::EmitShape::Point;
    dots.flow = 4.f;
    dots.speed = dots.turbulence = 0.f;
    dots.life = 60.f;
    dots.startSize = dots.endSize = 1.f;
    dots.startRed = dots.endRed = 1.f;
    dots.startGreen = dots.endGreen = dots.startBlue = dots.endBlue = 0.f;
    dots.fadeIn = dots.fadeOut = 0.f;
    return {.kind = NodeType::Particles, .nodeId = "particles-1", .particles = dots};
}

} // namespace

TEST_CASE(
    "camera fields: a ball shows in the middle, lit from the sun's side, the background around it",
    "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    auto scene = test::LookingAtOrigin();
    scene.objects.push_back(patch.Shape(patch.Ball(), 1.5f));
    scene.lights[0].direction = {-1.f, 0.f, 0.f};
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);

    CHECK(drawn.picture.At(0, 0) == kBackground);
    const Vec3 left = drawn.picture.At(kMiddle - 7, kMiddle);
    const Vec3 right = drawn.picture.At(kMiddle + 7, kMiddle);
    CHECK(left[0] > 0.5f); // red, facing the sun
    CHECK(left[2] == 0.f);
    CHECK(right[0] > 0.1f); // ambient light only
    CHECK(right[0] < 0.2f);
}

TEST_CASE("camera fields: a shape and a box hide each other by depth, whichever is nearer",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    const Vec3 green{0.f, 1.f, 0.f};
    for (const float ballZ : {2.f, -2.f})
    {
        INFO("ball at z " << ballZ);
        auto scene = test::LookingAtOrigin();
        scene.objects.push_back(patch.Shape(patch.Ball(), 0.7f, {0.f, 0.f, ballZ}));
        scene.objects.push_back(test::BoxObject("box-1", 1.f, {}, green));
        test::DrawnCamera drawn;
        DrawFields(drawn, scene);
        const Vec3 middle = drawn.picture.At(kMiddle, kMiddle);
        CHECK((middle[0] > 0.1f) == (ballZ > 0.f));
        CHECK((middle[1] > 0.1f) == (ballZ < 0.f));
    }

    // Half sunk into the box's front face, only the part outside shows: both agree where the face is.
    auto scene = test::LookingAtOrigin();
    scene.objects.push_back(patch.Shape(patch.Ball(), 0.25f, {0.f, 0.f, 0.5f}));
    scene.objects.push_back(test::BoxObject("box-1", 1.f, {}, green));
    scene.camera.position = {0.f, 0.f, 3.f};
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);
    CHECK(drawn.picture.At(kMiddle, kMiddle)[0] > 0.1f);
    const int corner = 4; // from the middle: on the face, off the ball's circle
    CHECK(drawn.picture.At(kMiddle + corner, kMiddle + corner)[1] > 0.1f);
}

TEST_CASE(
    "camera fields: two shapes in one scene, the nearer in front, each its own colour and place",
    "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    auto scene = test::LookingAtOrigin();
    scene.objects.push_back(patch.Shape(patch.Ball(), 0.6f, {-1.f, 0.f, 0.f}));
    scene.objects.push_back(patch.Shape(patch.Ball(), 0.6f, {1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}));
    scene.objects.push_back(patch.Shape(patch.Ball(), 0.2f, {-0.7f, 0.f, 1.5f}, {1.f, 1.f, 1.f}));
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);

    const int apart = 5; // pixels from the middle to a ball 1 to the side
    CHECK(drawn.picture.At(kMiddle + apart, kMiddle)[1] > 0.1f);
    CHECK(drawn.picture.At(kMiddle + apart, kMiddle)[0] == 0.f);
    CHECK(drawn.picture.At(kMiddle - apart, kMiddle)[1] > 0.1f); // the white one, before the red
    CHECK(drawn.picture.At(kMiddle - apart - 3, kMiddle)[1] == 0.f); // the red one, beside it
    CHECK(drawn.picture.At(kMiddle - apart - 3, kMiddle)[0] > 0.1f);

    scene.camera.maxDistance = 4.2f; // short of the two at the back
    drawn.Draw(scene);
    CHECK(drawn.picture.At(kMiddle + apart, kMiddle) == kBackground);
    CHECK(drawn.picture.At(kMiddle - apart, kMiddle)[1] > 0.1f);
}

TEST_CASE("camera fields: a shape hides the particles behind it, not those in front",
          "[gl][scene3d][particles]")
{
    REQUIRE_GL();
    Patch patch;
    const Vec3 green{0.f, 0.5f, 0.f};
    for (const float ballZ : {2.f, -2.f})
    {
        INFO("ball at z " << ballZ);
        auto scene = test::LookingAtOrigin();
        scene.camera.background = {};
        scene.objects.push_back(RedDots());
        scene.objects.push_back(patch.Shape(patch.Ball(), 0.7f, {0.f, 0.f, ballZ}, green));

        scene3d::ParticleSystems systems;
        systems["particles-1"].Advance({.settings = *scene.objects[0].particles}, 1.0, 1);
        test::DrawnCamera drawn;
        drawn.camera.DrawParticlesFrom(&systems);
        DrawFields(drawn, scene);

        const Vec3 middle = drawn.picture.At(kMiddle, kMiddle);
        CHECK(middle[1] > 0.4f); // the ball's own light, with the dots' over it or not
        if (ballZ > 0.f)
            CHECK(middle[0] == 0.f);
        else
            CHECK(middle[0] > 0.9f);
    }
}

TEST_CASE("camera fields: a field that's the same everywhere fills all of space or none of it",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    const Vec3 green{0.f, 1.f, 0.f};
    auto scene = test::LookingAtOrigin();
    scene.objects.push_back(patch.Shape(patch.Ball(), 1.f));
    scene.objects.push_back(patch.Shape(patch.Constant(1.f), 0.5f, {}, green));
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);
    CHECK(drawn.picture.At(0, 0) == kBackground); // 1 is above its level: it's nowhere
    CHECK(drawn.picture.At(kMiddle, kMiddle)[0] > 0.5f);

    scene.objects[1].field->level = 2.f;
    drawn.Draw(scene);
    CHECK(drawn.picture.At(0, 0)[1] > 0.1f);
}

TEST_CASE("camera fields: a ball moved, turned, stretched and mirrored shows where that puts it",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    model::TransformParams place{.moveX = 0.5f, .rotateZ = 30.f, .scaleX = -2.f, .scaleY = 0.5f};
    auto scene = test::LookingAtOrigin();
    auto ball = patch.Shape(patch.Ball(), 0.8f);
    ball.transform = scene3d::TransformMatrix(place);
    scene.objects.push_back(ball);
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);

    // Straight ahead at z = 0, a pixel off centre is this far across.
    const double perPixel = 2.0 * 5.0 * std::tan(std::numbers::pi / 6.0) / test::kPictureSize;
    const auto inverse = scene3d::Inverse(ball.transform);
    REQUIRE(inverse);
    int covered = 0, wrong = 0;
    for (int i = 0; i < test::kPictureSize * test::kPictureSize; ++i)
    {
        const int x = i % test::kPictureSize, y = i / test::kPictureSize;
        const auto across = static_cast<float>((x + 0.5 - kMiddle) * perPixel);
        const auto up = static_cast<float>((y + 0.5 - kMiddle) * perPixel);
        const Vec3 own = scene3d::MovePoint(*inverse, {across, up, 0.f});
        const float from = std::hypot(own[0], own[1], own[2]);
        const bool isSeen = drawn.picture.At(x, y) != kBackground;
        covered += isSeen ? 1 : 0;
        const bool isClear = std::abs(from - 0.8f) > 0.25f; // its rim, and perspective, aside
        wrong += isClear && isSeen != (from < 0.8f) ? 1 : 0;
    }
    CHECK(covered > 20);
    CHECK(wrong == 0);
}

TEST_CASE("camera fields: a bumpy ball has no holes, and faces the way its field's slope says",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    auto scene = test::LookingAtOrigin();
    scene.objects.push_back(patch.Shape(patch.Bumpy(patch.Ball(), 0.4f), 1.5f));
    scene.lights[0].direction = {0.f, 0.f, 1.f};
    scene.camera.shadowSteps = 0; // only its slopes
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);

    const auto& field = *scene.objects[0].field;
    const auto view = scene3d::ViewMatrix(scene.camera, scene.camera.position);
    const auto rays = scene3d::RaysOf(view, scene3d::ProjectionMatrix(scene.camera, 1.f));
    int hits = 0, holes = 0, wrong = 0;
    for (int y = 0; y < test::kPictureSize; ++y)
    {
        for (int x = 0; x < test::kPictureSize; ++x)
        {
            const Vec3 ray = scene3d::RayThrough(rays, (x + 0.5f) / test::kPictureSize,
                                                 (y + 0.5f) / test::kPictureSize);
            field::Dual at{1.0, {}};
            for (float t = 2.f; t < 8.f && at.value > 0.0; t += 0.002f)
            {
                at = field::Evaluate(field.program, field.uniforms,
                                     {ray[0] * t, ray[1] * t, 5.0 + ray[2] * t});
                at.value -= 1.5;
            }
            if (at.value > 0.0)
                continue;

            const auto& slope = at.gradient;
            const double facing = slope[2] / std::hypot(slope[0], slope[1], slope[2]);
            const double lit = std::min(0.15 + std::max(facing, 0.0), 1.0);
            const Vec3 pixel = drawn.picture.At(x, y);
            ++hits;
            holes += pixel == kBackground ? 1 : 0;
            wrong += std::abs(pixel[0] - lit) > 0.1 ? 1 : 0;
        }
    }
    CHECK(hits > 200);
    CHECK(holes == 0);
    CHECK(wrong <= hits / 50); // but for a few at the edge, where a hair's breadth is another bump
}

namespace {

/// Cubes 1 wide and 1.5 apart in every direction, made with Box distance and Repeat.
auto EndlessCubes(Patch& patch) -> scene3d::DrawnObject
{
    const std::string box = patch.Add(NodeType::FieldDistance);
    patch.graph.Find(box)->params = model::FieldDistanceDefaults(model::DistanceShape::Box);

    const std::string repeat = patch.Add(NodeType::FieldSpace, {box});
    patch.graph.Find(repeat)->params = model::FieldSpaceParams{.op = model::SpaceOp::Repeat,
                                                               .x = 0.75f,
                                                               .y = 0.75f,
                                                               .z = 0.75f,
                                                               .mirror = 1.f};
    return patch.Shape(repeat, 0.f);
}

/// Which way the first of those cubes along `ray` faces where they meet (0 x, 1 y, 2 z), found by
/// trying every bit of the way to `most`; -1: there's none.
auto FaceMet(const Vec3& from, const Vec3& ray, float most) -> int
{
    for (float t = 0.f; t < most; t += 0.001f)
    {
        Vec3 fromMiddle{}; // of the nearest cube
        for (size_t axis = 0; axis < 3; ++axis)
        {
            const float at = from[axis] + ray[axis] * t;
            fromMiddle[axis] = std::abs(at - 1.5f * std::round(at / 1.5f));
        }
        const auto furthest = std::ranges::max_element(fromMiddle);
        if (*furthest < 0.5f)
            return static_cast<int>(furthest - fromMiddle.begin());
    }
    return -1;
}

/// How many pixels show a cube, show one wrongly (or not at all), or show one facing the wrong way.
struct CubePixels {
    int cubes{0}, wrong{0}, wrongWay{0};
};

/// Compares each pixel with the cubes, their sun shining along z.
auto CompareWithCubes(const test::DrawnCamera& drawn, const scene3d::CameraView& camera)
    -> CubePixels
{
    const auto view = scene3d::ViewMatrix(camera, camera.position);
    const auto rays = scene3d::RaysOf(view, scene3d::ProjectionMatrix(camera, 1.f));

    CubePixels count;
    for (int pixel = 0; pixel < test::kPictureSize * test::kPictureSize; ++pixel)
    {
        const int x = pixel % test::kPictureSize, y = pixel / test::kPictureSize;
        const Vec3 ray = scene3d::RayThrough(rays, (x + 0.5f) / test::kPictureSize,
                                             (y + 0.5f) / test::kPictureSize);
        const int face = FaceMet(camera.position, ray, camera.maxDistance);
        const Vec3 there = drawn.picture.At(x, y);
        const bool isCube = face >= 0;
        const bool isLit = face == 2;
        count.cubes += isCube ? 1 : 0;
        count.wrong += isCube != (there != kBackground) ? 1 : 0;
        count.wrongWay += isCube && isLit != (there[0] > 0.5f) ? 1 : 0;
    }
    return count;
}

} // namespace

TEST_CASE("camera fields: flying down a corridor of repeated boxes, none has a hole or is cut",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    auto scene = test::LookingAtOrigin();
    scene.objects.push_back(EndlessCubes(patch));
    scene.camera.maxDistance = 12.f;
    scene.camera.shadowSteps = 0;
    test::DrawnCamera drawn;

    for (const float z : {5.f, 4.6f, 4.2f, -40.3f})
    {
        INFO("camera at z " << z);
        scene.camera.position = {0.75f, 0.75f, z}; // between four rows of cubes
        DrawFields(drawn, scene);

        const CubePixels pixels = CompareWithCubes(drawn, scene.camera);
        CHECK(pixels.cubes > 500);
        CHECK(pixels.wrongWay <= pixels.cubes / 50); // but for a few right on an edge
        CHECK(pixels.wrong <=
              4); // but for those that only just touch one, or are only just too far
    }
}

TEST_CASE("camera fields: flat ground makes a level horizon, its colour by height", "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    for (const float height : {0.f, 1.f})
    {
        INFO("height " << height);
        auto scene = test::LookingAtOrigin();
        scene.camera.position[1] = height + 1.f;
        scene.camera.background = {1.f, 1.f, 1.f};
        scene.lights[0].direction = {0.f, 1.f, 0.f};
        scene.objects.push_back(patch.Ground(patch.Constant(height), 2.f));
        test::DrawnCamera drawn;
        DrawFields(drawn, scene);

        for (const int x : {0, kMiddle, test::kPictureSize - 1})
        {
            CHECK(drawn.picture.At(x, kMiddle + 1) == Vec3{1.f, 1.f, 1.f}); // sky
            const Vec3 ground = drawn.picture.At(x, kMiddle - 2);
            // Of its low colour or its high one, but for how nearly a ray finds the surface.
            const Vec3 colour = height == 0.f ? Vec3{1.f, 0.f, 0.f} : Vec3{0.f, 1.f, 0.f};
            for (size_t channel = 0; channel < 3; ++channel)
                CHECK(std::abs(ground[channel] - colour[channel]) < 0.015f);
        }
    }
}

TEST_CASE("camera fields: ground hides a box behind a hill, and a box hides the ground behind it",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    // A ridge along x, 1 high at z = 0 (the field's y is the world's z), falling away 1 per 1.
    const std::string ridge = patch.Maths(
        model::FieldOp::Subtract,
        {patch.Constant(1.f), patch.Maths(model::FieldOp::Abs, {patch.Position(model::Axis::Y)})});
    const Vec3 white{1.f, 1.f, 1.f};
    for (const float boxZ : {2.f, -2.f})
    {
        INFO("box at z " << boxZ);
        auto scene = test::LookingAtOrigin();
        scene.objects.push_back(patch.Ground(ridge, 1.f));
        scene.objects.push_back(test::BoxObject("box-1", 1.f, {0.f, 0.f, boxZ}, white));
        test::DrawnCamera drawn;
        DrawFields(drawn, scene);
        const Vec3 middle = drawn.picture.At(kMiddle, kMiddle);
        const bool isBox = middle[0] > 0.5f && middle[1] > 0.5f;
        CHECK(isBox == (boxZ > 0.f));
        CHECK(drawn.picture.At(0, 2) != kBackground); // the ground beside it
    }
}

TEST_CASE(
    "camera fields: fog fades far things into the background: triangles, fields and particles",
    "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    const Vec3 white{1.f, 1.f, 1.f};
    const auto dots = RedDots();
    scene3d::ParticleSystems systems;
    systems["particles-1"].Advance({.settings = *dots.particles}, 1.0, 1);
    const auto redInTheMiddle = [&](const scene3d::DrawnObject& object, float fog) {
        auto scene = test::LookingAtOrigin();
        scene.camera.fog = fog;
        scene.objects.push_back(object);
        test::DrawnCamera drawn;
        drawn.camera.DrawParticlesFrom(&systems);
        if (object.field)
            DrawFields(drawn, scene);
        else
            drawn.Draw(scene);
        return drawn.picture.At(kMiddle, kMiddle)[0];
    };

    // Both 4 from the camera, white, facing the sun behind it.
    const auto ball = patch.Shape(patch.Ball(), 1.f, {}, white);
    const auto box = test::BoxObject("box-1", 2.f, {}, white);
    CHECK(redInTheMiddle(ball, 0.f) > 0.95f);
    const float faded = std::exp(-0.25f * 4.f);
    CHECK(std::abs(redInTheMiddle(ball, 0.25f) - faded) < 0.03f);
    CHECK(std::abs(redInTheMiddle(box, 0.25f) - faded) < 0.03f);

    // The dots are 5 away, and the picture shows 1 - e^-light of theirs.
    const auto lightOfDots = [&](float fog) { return -std::log(1.f - redInTheMiddle(dots, fog)); };
    CHECK(std::abs(lightOfDots(0.25f) / lightOfDots(0.f) - std::exp(-0.25f * 5.f)) < 0.04f);
}

TEST_CASE("camera fields: on a lane, the shader compiles in the prepare job and on a new plan",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    model::AddNode(patch.graph, NodeType::Viewport, 0.f, 0.f);
    const std::string shape = patch.Add(NodeType::FieldShape, {patch.Ball()});
    model::ParamsOf<model::FieldShapeParams>(*patch.graph.Find(shape)) = {1.5f};
    const std::string camera = patch.Add(NodeType::Camera, {shape});
    model::ParamsOf<model::CameraParams>(*patch.graph.Find(camera)).y = 0.f;
    REQUIRE(model::Connect(patch.graph, camera, "viewport", 0));

    test::TestLane lane;
    const auto plan = [&] {
        return engine::LanePlanOf(engine::CompileProgram(patch.graph), "scene");
    };
    REQUIRE(lane.Prepare(1, "", plan()).ok);
    CHECK(lane.CentreOf(1)[0] > 50);

    // Another kind of field, wired in while it plays.
    REQUIRE(model::Connect(patch.graph, patch.Bumpy(patch.Ball(), 0.1f), shape, 0));
    lane.lane->SetPlan(1, plan());
    CHECK(lane.CentreOf(1)[0] > 50);
}
