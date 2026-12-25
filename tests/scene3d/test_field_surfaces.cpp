// The pure side of finding field objects with rays (scene3d/FieldSurfaces.hpp): each object's numbers put the
// camera in its own space, and the shader's text depends only on the objects' fields.

#include "scene3d/FieldSurfaces.hpp"
#include "scene3d/Geometry.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gv;
using Catch::Matchers::WithinAbs;
using scene3d::Matrix;
using scene3d::Vec3;

namespace {

void CheckNear(const Vec3& a, const Vec3& b)
{
    for (size_t i = 0; i < 3; ++i)
        CHECK_THAT(a[i], WithinAbs(b[i], 1e-4));
}

/// The field x as an object: it fills the space left of 0.5, under `transform`.
auto Slab(const Matrix& transform) -> scene3d::DrawnObject
{
    scene3d::DrawnObject object;
    object.transform = transform;
    object.field = scene3d::ObjectField{{.steps = {{.op = field::Op::Position}}}, {}, 0.5f};
    return object;
}

} // namespace

TEST_CASE("field surfaces: an object's numbers undo its transform; a flattened one is nowhere",
          "[scene3d]")
{
    // Twice as big, turned a quarter about y (its x is the world's -z), then moved.
    const Matrix transform{0, 0, -2, 0, 0, 2, 0, 0, 2, 0, 0, 0, 10, 20, 30, 1};
    const auto inverse = scene3d::Inverse(transform);
    REQUIRE(inverse);
    const Matrix undone = scene3d::Multiply(*inverse, transform);
    for (size_t i = 0; i < undone.size(); ++i)
        CHECK_THAT(undone[i], WithinAbs(scene3d::kIdentity[i], 1e-5));

    const auto numbers = scene3d::SurfaceNumbersOf(Slab(transform), {10.f, 20.f, 24.f});
    CheckNear(numbers.eye, {3.f, 0.f, 0.f}); // 6 along the world's -z is 3 along its own x
    CHECK_THAT(numbers.turn[6], WithinAbs(-0.5, 1e-6)); // the world's z, along its x
    CHECK(numbers.shape[0] == 0.5f);
    CHECK(numbers.shape[1] == 1.f); // x changes 1 per unit moved

    Matrix flat = scene3d::kIdentity;
    flat[5] = 0.f;
    CHECK_FALSE(scene3d::Inverse(flat));
    CHECK(scene3d::SurfaceNumbersOf(Slab(flat), {}).shape[0] < -1e20f); // no field gets below that
}

TEST_CASE("field surfaces: the shader has a part for each field object, and none without any",
          "[scene3d]")
{
    const scene3d::DrawnObject box;
    CHECK(scene3d::SurfacesGlsl({box}).empty());

    auto slab = Slab(scene3d::kIdentity);
    const std::string one = scene3d::SurfacesGlsl({box, slab});
    CHECK(one.find("gvField0(") != std::string::npos);
    CHECK(one.find("gvField1(") == std::string::npos);
    CHECK(scene3d::SurfacesGlsl({slab, slab}).find("gvField1(") != std::string::npos);

    // Its settings aren't in it.
    slab.field->level = 3.f;
    slab.transform[12] = 5.f;
    CHECK(scene3d::SurfacesGlsl({slab}) == one);
}

TEST_CASE("field surfaces: how steep a ground can be is its field's bound times its height scale",
          "[scene3d]")
{
    auto ground = Slab(scene3d::kIdentity); // rising 1 per 1 along x
    ground.field->ground = scene3d::GroundSurface{.heightScale = -3.f, .ceiling = 7.f};
    const auto numbers = scene3d::SurfaceNumbersOf(ground, {});
    CHECK(numbers.shape == std::array<float, 4>{-3.f, 3.f, 7.f, 0.f});

    ground.field->program.steps = {{.op = field::Op::Literal, .value = 2.f}};
    CHECK(scene3d::SurfaceNumbersOf(ground, {}).shape[1] == 0.f); // flat

    // x times x changes faster the further out it is: no limit.
    field::Step square{.op = field::Op::Multiply};
    square.in = {0, 0, -1};
    ground.field->program.steps = {{.op = field::Op::Position}, square};
    CHECK(scene3d::SurfaceNumbersOf(ground, {}).shape[1] < 0.f);
}

TEST_CASE(
    "field surfaces: a field that repeats is looked up near the origin, however far the camera is",
    "[scene3d]")
{
    // Noise made periodic every 4 along x and 8 along y: as ground, along the world's x and z.
    auto ground = Slab(scene3d::kIdentity);
    ground.field->ground = scene3d::GroundSurface{};
    field::FieldProgram& program = ground.field->program;
    program.functions = {{.steps = {{.op = field::Op::Noise, .uniform = 3}}}};
    program.steps = {{.op = field::Op::Space,
                      .uniform = 0,
                      .settings = 3,
                      .kind = static_cast<int>(model::SpaceOp::Periodic),
                      .function = 0}};
    ground.field->uniforms = {4.f, 8.f, 0.f, 0.5f, 1.f};

    const auto far = scene3d::SurfaceNumbersOf(ground, {1e6 + 1.125, 2.0, -1e6 - 3.25});
    CHECK(far.eye == Vec3{1.125f, 2.f, -3.25f}); // 1e6 is a whole number of both

    // Without it, there's nowhere else that's the same.
    program.steps = program.functions[0].steps;
    CHECK(scene3d::SurfaceNumbersOf(ground, {4096.5, 2.0, 0.0}).eye[0] == 4096.5f);
}
