// The shadows a Camera's field objects cast, and how their detail holds up far away (scene3d::FieldSurfacesPass).

#include "gl/FieldPatch.hpp"
#include "model/nodes/FieldSpaceNode.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

using namespace gv;
using model::NodeType;
using scene3d::Vec3;
using test::DrawFields;
using test::kMiddle;
using test::Patch;

TEST_CASE("field shadows: a ball over flat ground casts a shadow, softer the softer it's set",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    auto scene = test::LookingAtOrigin();
    scene.camera.position = {0.f, 8.f, 0.f}; // looking straight down, but for the tilt's limit
    scene.camera.tilt = -89.f;
    scene.lights[0].direction = {0.6f, 0.8f, 0.f}; // from the right, so shadows fall left
    scene.objects.push_back(patch.Ground(patch.Constant(0.f), 0.5f));
    scene.objects.push_back(patch.Shape(patch.Ball(), 0.7f, {0.f, 2.f, 0.f}, {1.f, 1.f, 1.f}));

    test::DrawnCamera drawn;
    // The shades of red along the row through the ball, left of it.
    const auto shadesOfGround = [&] {
        int dark = 0, between = 0;
        for (int x = 0; x < kMiddle - 3; ++x)
        {
            const float red = drawn.picture.At(x, kMiddle)[0];
            dark += red < 0.2f ? 1 : 0; // ambient light only
            between += red > 0.25f && red < 0.85f ? 1 : 0;
        }
        return std::pair{dark, between};
    };

    scene.camera.shadowSteps = 100;
    scene.camera.shadowSoftness = 0.f;
    DrawFields(drawn, scene);
    const auto [sharpDark, sharpBetween] = shadesOfGround();
    CHECK(sharpDark >= 3);
    CHECK(sharpBetween <= 2);

    scene.camera.shadowSoftness = 0.6f;
    drawn.Draw(scene);
    const auto [softDark, softBetween] = shadesOfGround();
    CHECK(softBetween > sharpBetween);

    scene.camera.shadowSteps = 0;
    drawn.Draw(scene);
    CHECK(shadesOfGround() == std::pair{0, 0});
}

TEST_CASE("field shadows: a shape lit from the front doesn't shade itself", "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    auto scene = test::LookingAtOrigin();
    scene.objects.push_back(patch.Shape(patch.Ball(), 1.5f));
    scene.lights[0].direction = {0.f, 0.f, 1.f};
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);
    std::vector<Vec3> shaded, unshaded;
    const auto readInto = [&](std::vector<Vec3>& pixels) {
        for (int i = 0; i < test::kPictureSize * test::kPictureSize; ++i)
            pixels.push_back(drawn.picture.At(i % test::kPictureSize, i / test::kPictureSize));
    };
    readInto(shaded);
    scene.camera.shadowSteps = 0;
    drawn.Draw(scene);
    readInto(unshaded);

    int differing = 0;
    for (size_t i = 0; i < shaded.size(); ++i)
        differing += std::abs(shaded[i][0] - unshaded[i][0]) > 0.05f ? 1 : 0;
    CHECK(differing <= 8); // a pixel or two of its rim, edge on to the light
}

TEST_CASE("field detail: a million units out, ground that repeats looks just as it does at home",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    const std::string noise = patch.Add(NodeType::Noise);
    model::ParamsOf<model::NoiseParams>(*patch.graph.Find(noise)).scale = 1.f;
    const std::string periodic = patch.Add(NodeType::FieldSpace);
    auto& space = model::ParamsOf<model::FieldSpaceParams>(*patch.graph.Find(periodic));
    space = model::FieldSpaceDefaults(model::SpaceOp::Periodic);
    space.x = space.y = 8.f;
    patch.Wire({noise}, periodic);

    auto scene = test::LookingAtOrigin();
    scene.camera.position = {0.25f, 2.f, 0.f};
    scene.camera.tilt = -30.f;
    scene.objects.push_back(patch.Ground(periodic, 1.f));
    scene.objects[0].field->ground->low = -0.5f;
    test::DrawnCamera drawn;
    const auto groundSeen = [&] {
        std::vector<Vec3> pixels;
        for (int i = 0; i < test::kPictureSize * test::kPictureSize; ++i)
            pixels.push_back(drawn.picture.At(i % test::kPictureSize, i / test::kPictureSize));
        return pixels;
    };
    DrawFields(drawn, scene);
    const auto home = groundSeen();
    scene.camera.position[0] += 1e6f; // a whole number of repeats, and exact in a float
    drawn.Draw(scene);
    const auto away = groundSeen();

    int differing = 0;
    for (size_t i = 0; i < home.size(); ++i)
        differing += std::abs(home[i][0] - away[i][0]) > 0.02f ? 1 : 0;
    CHECK(differing == 0);
    CHECK(std::ranges::any_of(home,
                              [&](const Vec3& pixel) { return pixel != home[0]; })); // not blank
}

TEST_CASE("field detail: noise too fine to see from afar is flat, and still there up close",
          "[gl][scene3d]")
{
    REQUIRE_GL();
    Patch patch;
    const std::string noise = patch.Add(NodeType::Noise);
    model::ParamsOf<model::NoiseParams>(*patch.graph.Find(noise)).scale = 0.1f;

    auto scene = test::LookingAtOrigin();
    scene.camera.tilt = -89.f;
    scene.camera.shadowSteps = 0;
    scene.objects.push_back(patch.Ground(noise, 1.f));
    scene.objects[0].field->ground->low = -0.5f;
    scene.objects[0].field->ground->high = 0.5f;
    test::DrawnCamera drawn;
    DrawFields(drawn, scene);

    // Flat ground at height 0 is half way between its colours, with none of the steep one.
    const auto isFlat = [&](float height) {
        scene.camera.position = {0.f, height, 0.f};
        drawn.Draw(scene);
        for (int i = 0; i < test::kPictureSize; ++i)
        {
            const Vec3 pixel = drawn.picture.At(i, kMiddle);
            if (std::abs(pixel[0] - pixel[1]) > 0.02f || pixel[2] > 0.02f)
                return false;
        }
        return true;
    };
    CHECK_FALSE(isFlat(1.f));
    CHECK(isFlat(100.f));
}
