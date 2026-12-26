// The distance shapes' maths: field/FieldDistance.cpp. The node: nodes/test_field_distance.cpp; the
// GPU: gl/test_field_glsl.cpp.

#include "field/FieldDistance.hpp"
#include "model/nodes/FieldDistanceNode.hpp"
#include "model/nodes/FieldSpaceNode.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>

using namespace gv;
using Catch::Matchers::WithinAbs;
using field::PlacedShape;
using model::DistanceShape;
using model::NodeType;

namespace {

using Point = std::array<double, 3>;

/// Each shape somewhere off the centre, a box also rounded, and rounder than it can be.
const std::vector<PlacedShape> kEachShape{
    {DistanceShape::Sphere, {0.3, -0.2, 0.5, 0.8}},
    {DistanceShape::Box, {0.3, -0.2, 0.5, 1.0, 2.0, 0.6, 0.0}},
    {DistanceShape::Box, {0.3, -0.2, 0.5, 1.0, 2.0, 0.6, 0.2}},
    {DistanceShape::Box, {0.3, -0.2, 0.5, 1.0, 2.0, 0.6, 5.0}},
    {DistanceShape::Cylinder, {0.3, -0.2, 0.5, 0.7, 1.4}},
    {DistanceShape::Plane, {0.5, 1.0, -0.3, 0.4}},
};

auto RandomPoints(int count) -> std::vector<Point>
{
    std::mt19937 random(7);
    std::uniform_real_distribution<double> coordinate(-2.0, 2.0);

    std::vector<Point> points;
    for (int i = 0; i < count; ++i)
        points.push_back({coordinate(random), coordinate(random), coordinate(random)});
    return points;
}

auto LengthOf(const Point& v) -> double
{
    return std::hypot(v[0], v[1], v[2]);
}

} // namespace

TEST_CASE("distance shapes: the exact distance, and its exact slope", "[field][distance]")
{
    constexpr double kStep = 1e-6;
    for (const PlacedShape& shape : kEachShape)
    {
        INFO(model::DistanceShapeName(shape.shape) << ", rounding " << shape.numbers[6]);
        for (const Point& p : RandomPoints(200))
        {
            // Going that far along the slope lands on the surface. With a slope 1 long everywhere,
            // no way there is shorter.
            const field::Dual here = field::DistanceAt(shape, p);
            Point onSurface = p;
            for (size_t axis = 0; axis < 3; ++axis)
                onSurface[axis] -= here.value * here.gradient[axis];
            CHECK_THAT(field::DistanceAt(shape, onSurface).value, WithinAbs(0.0, 1e-9));
            CHECK_THAT(LengthOf(here.gradient), WithinAbs(1.0, 1e-9));

            for (size_t axis = 0; axis < 3; ++axis)
            {
                Point ahead = p;
                ahead[axis] += kStep;
                const double slope = (field::DistanceAt(shape, ahead).value - here.value) / kStep;
                CHECK_THAT(here.gradient[axis], WithinAbs(slope, 1e-4));
            }
        }
    }
}

TEST_CASE("distance shapes: below 0 inside, 0 on the surface, above 0 outside", "[field][distance]")
{
    const auto at = [](const PlacedShape& shape, Point p) {
        return field::DistanceAt(shape, p).value;
    };
    CHECK(at({DistanceShape::Sphere, {1, 0, 0, 2}}, {1, 0, 0}) == -2.0);
    CHECK(at({DistanceShape::Box, {0, 0, 0, 2, 4, 6}}, {0, 0, 0}) == -1.0); // the nearest side
    CHECK(at({DistanceShape::Box, {0, 0, 0, 2, 4, 6}}, {4, 6, 0}) == 5.0);  // to the edge
    CHECK(at({DistanceShape::Box, {0, 0, 0, 2, 4, 6, 0.5}}, {1, 0, 0}) ==
          0.0); // no bigger, rounded
    CHECK(at({DistanceShape::Cylinder, {0, 0, 0, 1, 4}}, {0, 5, 0}) == 3.0);
    CHECK(at({DistanceShape::Plane, {0, 2, 0, 1}}, {7, 3, 7}) == 2.0); // its facing's length: any
    CHECK(at({DistanceShape::Plane, {0, 2, 0, 1}}, {7, 0, 7}) == -1.0);
}

TEST_CASE("distance shapes: sizes of 0 and below, and a shape's own middle, are safe",
          "[field][distance]")
{
    for (const PlacedShape& shape : kEachShape)
    {
        INFO(model::DistanceShapeName(shape.shape));
        const double below = shape.shape == DistanceShape::Plane ? 0.0 : -1.0; // it has no size
        const PlacedShape negative{shape.shape, {0, 0, 0, below, below, below, below}};
        for (const Point& p : {Point{0, 0, 0}, Point{1e-9, 0, 0}, Point{0, 1, 0}, Point{1, 1, 1}})
        {
            const field::Dual nothing = field::DistanceAt({shape.shape, {}}, p);
            CHECK(nothing.value >= 0.0); // no inside
            CHECK_THAT(LengthOf(nothing.gradient), WithinAbs(1.0, 1e-9));
            CHECK(field::DistanceAt(negative, p).value == nothing.value);
        }

        const Point middle{shape.numbers[0], shape.numbers[1], shape.numbers[2]};
        CHECK_THAT(LengthOf(field::DistanceAt(shape, middle).gradient), WithinAbs(1.0, 1e-9));
    }
}

TEST_CASE("distance shapes: a box in Repeat, mirrored, is the distance to the nearest of its cubes",
          "[field][distance]")
{
    test::NodeScene scene;
    const std::string box = scene.Add(NodeType::FieldDistance, [](model::Node& n) {
        n.params = model::FieldDistanceDefaults(DistanceShape::Box);
    });
    const std::string repeat = scene.Add(NodeType::FieldSpace, [](model::Node& n) {
        n.params = model::FieldSpaceParams{.op = model::SpaceOp::Repeat,
                                           .x = 0.75f,
                                           .y = 0.75f,
                                           .z = 0.75f,
                                           .mirror = 1.f};
    });
    REQUIRE(model::Connect(scene.Graph(), box, repeat, 0));

    const auto alone = field::Compile(scene.Graph(), box);
    const auto program = field::Compile(scene.Graph(), repeat);
    REQUIRE(program.error.empty());
    const auto uniforms = field::UniformValues(program, scene.Graph(), {});
    CHECK(field::Bound(alone, uniforms).exact);
    CHECK(field::Bound(program, uniforms).lipschitz == 1.0);         // full-size steps
    CHECK(field::PeriodOf(alone, uniforms) == Point{0.0, 0.0, 0.0}); // not the same everywhere

    // Cubes 1 wide, 1.5 apart: the nearest is the one a point's rounded coordinates give.
    for (const Point& p : RandomPoints(300))
    {
        PlacedShape nearest{DistanceShape::Box, {0, 0, 0, 1, 1, 1}};
        for (size_t axis = 0; axis < 3; ++axis)
            nearest.numbers[axis] = 1.5 * std::round(p[axis] / 1.5);

        const field::Dual got = field::Evaluate(program, uniforms, p);
        const field::Dual wanted = field::DistanceAt(nearest, p);
        CHECK_THAT(got.value, WithinAbs(wanted.value, 1e-9));
        for (size_t axis = 0; axis < 3; ++axis)
            CHECK_THAT(got.gradient[axis], WithinAbs(wanted.gradient[axis], 1e-9));
    }
}
