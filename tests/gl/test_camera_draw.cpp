// A Camera drawing what it sees (scene3d::CameraRenderer): triangles, lights and depth, into a picture.

#include "engine/VideoChain.hpp"
#include "gl/CameraPicture.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/Ride.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gv;
using scene3d::Vec3;

namespace {

constexpr int kSize = test::kPictureSize;
constexpr Vec3 kBackground{0.f, 0.f, 1.f}; // test::LookingAtOrigin's
using Picture = test::CameraPicture;
using Drawn = test::DrawnCamera;

auto Box(const std::string& id, float size, Vec3 at = {}, Vec3 colour = {0.8f, 0.8f, 0.8f}) -> scene3d::DrawnObject
{
    return test::BoxObject(id, size, at, colour);
}

auto Looking() -> scene3d::Scene
{
    return test::LookingAtOrigin();
}

auto PixelsOf(const Picture& picture) -> std::vector<Vec3>
{
    std::vector<Vec3> pixels;

    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x)
            pixels.push_back(picture.At(x, y));

    return pixels;
}

/// How many pixels of two pictures are clearly different.
auto CountDifferent(const std::vector<Vec3>& a, const std::vector<Vec3>& b) -> int
{
    int different = 0;

    for (size_t i = 0; i < a.size(); ++i)
        different += std::abs(a[i][0] - b[i][0]) + std::abs(a[i][2] - b[i][2]) > 0.05f ? 1 : 0;

    return different;
}

} // namespace

TEST_CASE("camera draw: a box shows in the middle, the background around it", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(Box("box-1", 1.f));
    Drawn drawn;
    drawn.Draw(scene);
    const Vec3 middle = drawn.picture.At(kSize / 2, kSize / 2);
    CHECK(middle[0] > 0.1f); // grey, lit
    CHECK(middle[0] == middle[2]);
    for (const auto& [x, y] : {std::pair{0, 0}, {kSize - 1, 0}, {0, kSize - 1}, {kSize - 1, kSize - 1}})
        CHECK(drawn.picture.At(x, y) == Vec3{0.f, 0.f, 1.f});

    // At half resolution it's still there, scaled up to fill the picture.
    drawn.Draw(scene, 2);
    CHECK(drawn.picture.At(kSize / 2, kSize / 2)[0] > 0.1f);
    CHECK(drawn.picture.At(0, 0) == Vec3{0.f, 0.f, 1.f});
}

TEST_CASE("camera draw: a light from the left makes the left face brighter", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    // From ahead and to the left, so it sees the box's left face (on its left) and its front face.
    scene.camera.position = {-3.5f, 0.f, 3.5f};
    scene.camera.turn = 45.f;
    scene.lights[0].direction = {-1.f, 0.f, 0.f};
    scene.objects.push_back(Box("box-1", 1.5f));
    Drawn drawn;
    drawn.Draw(scene);
    const Vec3 left = drawn.picture.At(kSize / 2 - 4, kSize / 2);
    const Vec3 right = drawn.picture.At(kSize / 2 + 4, kSize / 2);
    CHECK(left[0] > right[0] + 0.2f);
    CHECK(right[0] > 0.f); // ambient
}

TEST_CASE("camera draw: a sphere's mesh is rebuilt when its detail changes, not when anything else "
          "does; it flies",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(
        {model::NodeType::Sphere, "sphere-1", {{"radius", 1.f}, {"detail", 16.f}}});
    Drawn drawn;
    drawn.Draw(scene);
    CHECK(drawn.camera.Triangles().MeshUploads() == 1);

    scene.camera.position = {1.f, 2.f, 6.f};
    scene.camera.turn = 10.f;
    scene.objects[0].transform[12] = 0.5f;
    scene.objects[0].material.colour = {1.f, 0.f, 0.f};
    scene.lights[0].colour = {0.5f, 0.5f, 0.5f};
    scene.objects[0].params["radius"] = 2.f;
    drawn.Draw(scene);
    CHECK(drawn.camera.Triangles().MeshUploads() == 1);

    scene.objects[0].params["detail"] = 17.f;
    drawn.Draw(scene);
    CHECK(drawn.camera.Triangles().MeshUploads() == 2);

    // It flies at its speed, once per frame.
    scene.camera.turn = 0.f;
    drawn.camera.Reset();
    scene.camera.speed = 2.f;
    for (const long long frame : {7, 7, 8}) // drawn twice in frame 7: it feeds two places
        drawn.camera.Draw(scene, 0.5f, frame, drawn.picture.fbo, kSize, kSize);
    CHECK(drawn.camera.Flown() == scene3d::WorldPoint{0.0, 0.0, -2.0});

    // Turned right in flight, it goes on from there; Reset flies back.
    scene.camera.turn = 90.f;
    drawn.camera.Draw(scene, 0.5f, 9, drawn.picture.fbo, kSize, kSize);
    CHECK_THAT(drawn.camera.Flown()[0], Catch::Matchers::WithinAbs(1.0, 1e-6));
    CHECK_THAT(drawn.camera.Flown()[2], Catch::Matchers::WithinAbs(-2.0, 1e-6));
    drawn.camera.Reset();
    CHECK(drawn.camera.Flown() == scene3d::WorldPoint{});
}

TEST_CASE("camera draw: a sphere fills its radius, and grows with it", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(
        {model::NodeType::Sphere, "sphere-1", {{"radius", 1.f}, {"detail", 48.f}}});
    Drawn drawn;
    drawn.Draw(scene);
    const int middle = kSize / 2;
    // From 5 away, a 60 degree view shows 2.9 units either side of the middle: 1 unit is 5.5 pixels.
    CHECK(drawn.picture.At(middle, middle)[0] > 0.9f); // facing the sun
    CHECK(drawn.picture.At(middle + 4, middle) != kBackground);
    CHECK(drawn.picture.At(middle + 7, middle) == kBackground);

    scene.objects[0].params["radius"] = 1.5f;
    drawn.Draw(scene);
    CHECK(drawn.picture.At(middle + 7, middle) != kBackground);
}

TEST_CASE("camera draw: a torus has a hole, and a tube as thick as its radius", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back({model::NodeType::Torus,
                             "torus-1",
                             {{"ringRadius", 1.5f}, {"tubeRadius", 0.3f}, {"detail", 48.f}}});
    Drawn drawn;
    drawn.Draw(scene);
    const int middle = kSize / 2;
    CHECK(drawn.picture.At(middle, middle) == kBackground);
    for (const auto& [x, y] : {std::pair{8, 0}, {-9, 0}, {0, 8}, {0, -9}})
        CHECK(drawn.picture.At(middle + x, middle + y) != kBackground);
    CHECK(drawn.picture.At(middle + 5, middle) == kBackground); // inside the ring

    scene.objects[0].params["tubeRadius"] = 0.9f;
    drawn.Draw(scene);
    CHECK(drawn.picture.At(middle + 5, middle) != kBackground);
    CHECK(drawn.camera.Triangles().MeshUploads() == 1);
}

TEST_CASE("camera draw: a plane shows from above and from below, lit on the sun's side",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.lights[0].direction = {0.f, 1.f, 0.f};
    scene.objects.push_back(
        {model::NodeType::Plane, "plane-1", {{"sizeX", 4.f}, {"sizeZ", 4.f}, {"divisions", 2.f}}});
    Drawn drawn;

    scene.camera.position = {0.f, 5.f, 0.f};
    scene.camera.tilt = -89.f;
    drawn.Draw(scene);
    const Vec3 above = drawn.picture.At(kSize / 2, kSize / 2);
    CHECK(above[0] > 0.7f);

    scene.camera.position = {0.f, -5.f, 0.f};
    scene.camera.tilt = 89.f;
    drawn.Draw(scene);
    const Vec3 below = drawn.picture.At(kSize / 2, kSize / 2);
    CHECK(below[0] > 0.f); // drawn, in the ambient light only
    CHECK(below[0] < 0.2f);
    CHECK(below[0] == below[2]);
}

TEST_CASE("camera draw: a rotated, moved box covers the pixels it should", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(Box("box-1", 1.f));
    Drawn drawn;
    const int middle = kSize / 2;

    // Three wide and one tall: 8 pixels each side of the middle, 3 above and below.
    model::TransformParams place{.scaleX = 3.f};
    scene.objects[0].transform = scene3d::TransformMatrix(place);
    drawn.Draw(scene);
    CHECK(drawn.picture.At(middle + 7, middle) != kBackground);
    CHECK(drawn.picture.At(middle, middle + 7) == kBackground);

    // Rolled a quarter turn it stands up, and moved left it leaves the middle.
    place.rotateZ = 90.f;
    scene.objects[0].transform = scene3d::TransformMatrix(place);
    drawn.Draw(scene);
    CHECK(drawn.picture.At(middle + 7, middle) == kBackground);
    CHECK(drawn.picture.At(middle, middle + 7) != kBackground);

    place.moveX = -2.f;
    scene.objects[0].transform = scene3d::TransformMatrix(place);
    drawn.Draw(scene);
    CHECK(drawn.picture.At(middle, middle) == kBackground);
    CHECK(drawn.picture.At(middle - 11, middle + 7) != kBackground);
    CHECK(drawn.camera.Triangles().MeshUploads() == 1);
}

TEST_CASE("camera draw: a near box hides a far one, whatever order they come in", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(Box("near", 1.f, {0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}));
    scene.objects.push_back(Box("far", 1.5f, {0.f, 0.f, -4.f}, {0.f, 1.f, 0.f}));
    Drawn drawn;
    drawn.Draw(scene);
    const Vec3 middle = drawn.picture.At(kSize / 2, kSize / 2);
    CHECK(middle[0] > 0.1f);
    CHECK(middle[1] == 0.f);
}

TEST_CASE("camera draw: a Camera step starts a branch's picture, through effects after it", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(Box("box-1", 1.f));
    engine::CameraStep step{"camera-1", {}, scene, 1};
    const std::vector<engine::VideoStep> steps{{.camera = step}, {{{model::NodeType::Opacity, 1.f, 0.f, false}}}};
    Picture target, scratch;
    engine::VideoChain chain;
    engine::IsfNodeBuffers buffers;
    chain.RunSteps(0, steps, {}, buffers, {}, {target.texture, target.fbo}, {scratch.texture, scratch.fbo}, kSize, kSize);
    CHECK(buffers.cameras.contains("camera-1"));
    CHECK(target.At(kSize / 2, kSize / 2)[0] > 0.1f);
    CHECK(target.At(0, 0) == Vec3{0.f, 0.f, 1.f});
}

TEST_CASE("camera draw: Look at keeps a box in the middle as the Camera, then the box, moves",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(Box("box-1", 1.f));
    Drawn drawn;

    const auto isCentred = [&](Vec3 eye, Vec3 box) {
        scene.camera.position = eye;
        scene.camera.lookAt = scene3d::WorldPoint{box[0], box[1], box[2]};
        std::copy(box.begin(), box.end(), scene.objects[0].transform.begin() + 12);
        drawn.Draw(scene);
        CHECK(drawn.picture.At(kSize / 2, kSize / 2) != kBackground);
        CHECK(drawn.picture.At(0, 0) == kBackground);
    };
    isCentred({4.f, 0.f, 4.f}, {});
    isCentred({-5.f, 3.f, -2.f}, {});
    isCentred({0.f, 0.f, 5.f}, {3.f, -2.f, -1.f});
    isCentred({0.f, 6.f, 0.f}, {}); // straight down on it
}

TEST_CASE("camera draw: Look at with no amount is the same picture as without it", "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.camera.turn = 8.f;
    scene.objects.push_back(Box("box-1", 1.f, {0.5f, 0.f, 0.f}));
    Drawn drawn;

    const auto pixels = [&] {
        drawn.Draw(scene);
        std::vector<Vec3> picture;

        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
                picture.push_back(drawn.picture.At(x, y));

        return picture;
    };
    const auto own = pixels();

    scene.camera.lookAt = scene3d::WorldPoint{-4.0, 2.0, 0.0};
    scene.camera.lookAtAmount = 0.f;
    CHECK(pixels() == own);

    scene.camera.lookAtAmount = 1.f;
    CHECK(pixels() != own);
}

TEST_CASE("camera draw: riding a moved, rolled object, the world carried with it looks the same",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(Box("box-1", 1.f, {0.8f, 0.3f, 0.f}));
    Drawn still;
    still.Draw(scene);

    // The box, rolled a quarter turn and moved with the mount; the light comes along the roll's axis.
    const auto mount = scene3d::TransformMatrix({.moveX = 2.0f, .rotateZ = 90.0f});
    scene.objects[0].transform = scene3d::Multiply(mount, scene.objects[0].transform);
    Drawn unridden;
    unridden.Draw(scene);
    scene.camera.ride = scene3d::Mount{{2.0, 0.0, 0.0}, scene3d::AxesOf(mount)};
    Drawn riding;
    riding.Draw(scene);

    CHECK(CountDifferent(PixelsOf(riding.picture), PixelsOf(still.picture)) < kSize);
    CHECK(CountDifferent(PixelsOf(unridden.picture), PixelsOf(still.picture)) > kSize);
}

TEST_CASE("camera draw: flying while riding goes the object's way, on top of the ride",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    const auto mount = scene3d::TransformMatrix({.moveX = 2.0f, .rotateY = 90.0f});
    auto scene = Looking();
    scene.objects.push_back(Box("box-1", 1.f, {2.f, 0.f, 0.f}));
    scene.camera.ride = scene3d::Mount{{2.0, 0.0, 0.0}, scene3d::AxesOf(mount)};
    scene.camera.speed = 1.f;
    Drawn flown;
    flown.camera.Draw(scene, 2.f, -1, flown.picture.fbo, kSize, kSize);

    scene.camera.speed = 0.f;
    scene.camera.position = {0.f, 0.f, 3.f};
    Drawn parked;
    parked.Draw(scene);

    CHECK(CountDifferent(PixelsOf(flown.picture), PixelsOf(parked.picture)) < kSize);
}

TEST_CASE("camera draw: getting on a ride moves the view at once, with no coming round",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    auto scene = Looking();
    scene.objects.push_back(Box("box-1", 1.f));
    scene.camera.lookAt = scene3d::WorldPoint{0.0, 0.0, 0.0};
    Drawn drawn;
    drawn.Draw(scene);

    // Now nearly over the target and round to one side, where Look at alone comes round slowly.
    scene.camera.position = {0.f, 0.f, 0.f};
    scene.camera.ride = scene3d::Mount{{0.3, 6.0, 0.0}};
    drawn.Draw(scene);
    Drawn fresh;
    fresh.Draw(scene);

    CHECK(PixelsOf(drawn.picture) == PixelsOf(fresh.picture));
}
