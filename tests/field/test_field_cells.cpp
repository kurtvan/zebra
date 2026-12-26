// The Cells node's maths: field/FieldCells.cpp, and how field/FieldCompiler.cpp uses it. The node:
// nodes/test_cells.cpp; the GPU: gl/test_field_glsl.cpp.

#include "field/FieldCells.hpp"
#include "field/FieldNoise.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <random>

using namespace gv;
using Catch::Matchers::WithinAbs;
using field::CellGrid;
using model::CellsOutput;
using model::NodeType;

namespace {

using Point = std::array<double, 3>;

auto At(CellsOutput output, const CellGrid& grid, const Point& p) -> field::Dual
{
    return field::CellsAt(output, grid, field::SearchCells(grid, p), p);
}

auto DistanceBetween(const Point& a, const Point& b) -> double
{
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

/// The point of a cell, worked out as the shader does, for cells 1 wide.
auto PointOfCell(const CellGrid& grid, std::array<int, 3> cell) -> Point
{
    std::uint32_t hash = field::HashBits(static_cast<std::uint32_t>(grid.seed));
    for (const size_t axis : {2u, 1u, 0u})
        hash = field::HashBits(static_cast<std::uint32_t>(cell[axis] + 0x40000000) ^ hash);

    Point point{};
    for (size_t axis = 0; axis < static_cast<size_t>(grid.dims); ++axis)
    {
        const double random = (((hash >> (2 + 10 * axis)) & 1023u) + 0.5) / 1024.0;
        point[axis] = cell[axis] + 0.5 + grid.jitter * (random - 0.5);
    }
    return point;
}

struct Nearest {
    Point point{};
    double toPoint{1e9}, toEdge{1e9};
};

/// The nearest point and edge to `p`, found by trying every cell up to 6 away.
auto TryEveryCell(const CellGrid& grid, const Point& p) -> Nearest
{
    std::vector<Point> points;
    const auto homeOn = [&](size_t axis) { return static_cast<int>(std::floor(p[axis])); };
    const int rise = grid.dims == 3 ? 6 : 0;
    for (int z = -rise; z <= rise; ++z)
        for (int y = -6; y <= 6; ++y)
            for (int x = -6; x <= 6; ++x)
                points.push_back(PointOfCell(grid, {homeOn(0) + x, homeOn(1) + y, homeOn(2) + z}));

    Nearest nearest;
    nearest.point = *std::ranges::min_element(
        points, {}, [&](const Point& point) { return DistanceBetween(p, point); });
    nearest.toPoint = DistanceBetween(p, nearest.point);
    for (const Point& other : points)
    {
        const double apart = DistanceBetween(nearest.point, other);
        const double toOther = DistanceBetween(p, other);
        const double squares = toOther * toOther - nearest.toPoint * nearest.toPoint;
        if (apart > 0.0)
            nearest.toEdge = std::min(nearest.toEdge, squares / (2.0 * apart));
    }
    return nearest;
}

/// Places all over, in 2D on the points' own level.
auto RandomPlaces(int dims, int count) -> std::vector<Point>
{
    std::mt19937 random(5);
    std::uniform_real_distribution<double> coordinate(-20.0, 20.0);

    std::vector<Point> places;
    for (int i = 0; i < count; ++i)
        places.push_back(
            {coordinate(random), coordinate(random), dims == 3 ? coordinate(random) : 0.0});
    return places;
}

const std::vector<CellGrid> kEachGrid{
    {.dims = 2, .jitter = 0.0},
    {.dims = 2, .jitter = 0.6, .seed = 3.0},
    {.dims = 2, .jitter = 1.0, .seed = 8.0},
    {.dims = 3, .jitter = 0.6, .seed = 3.0},
    {.dims = 3, .jitter = 1.0, .seed = 8.0},
};

} // namespace

TEST_CASE("cells: nothing is cut off: the nearest point and edge of all, at every jitter",
          "[field][cells]")
{
    for (const CellGrid& grid : kEachGrid)
    {
        std::vector<Point> places = RandomPlaces(grid.dims, grid.dims == 3 ? 1500 : 6000);
        if (grid.dims == 2 && grid.jitter == 1.0)
        {
            // Rare places, found by trying millions: the nearest point is two cells away.
            places.insert(places.end(),
                          {{28.9287, 323.999, 0}, {-377.001, -280.999, 0}, {-310.001, 268.999, 0}});
        }
        for (const Point& p : places)
        {
            const Nearest wanted = TryEveryCell(grid, p);
            const double tooFar = At(CellsOutput::ToPoint, grid, p).value - wanted.toPoint;
            const double tooWide = At(CellsOutput::ToEdge, grid, p).value - wanted.toEdge;
            const bool isRight = std::abs(tooFar) < 1e-9 && std::abs(tooWide) < 1e-9;
            if (!isRight)
                FAIL_CHECK(grid.dims << "D, jitter " << grid.jitter << ", at " << p[0] << ", "
                                     << p[1] << ", " << p[2] << ": off by " << tooFar << " and "
                                     << tooWide);
        }
    }
}

TEST_CASE("cells: distances have an exact slope, 1 long, everywhere; random numbers have none",
          "[field][cells]")
{
    constexpr double kStep = 1e-6;
    for (CellGrid grid : kEachGrid)
    {
        // Also where many points are as near, and right on a point.
        std::vector<Point> places = RandomPlaces(grid.dims, 100);
        const Point onAPoint = PointOfCell(grid, {0, 0, 0});
        places.insert(places.end(), {{0, 0, 0}, {0.5, 0.5, 0.5}, {-1, 0.5, 2}, onAPoint});
        for (const double size : {1.0, 1.7, 0.0, -2.0}) // 0 and below: as small as can be
        {
            grid.size = size;
            for (const Point& p : places)
            {
                for (const CellsOutput output : {CellsOutput::ToPoint, CellsOutput::ToEdge})
                {
                    // Going against the slope gets there. No way is shorter, with a slope of 1.
                    const field::Dual here = At(output, grid, p);
                    Point nearer = p;
                    for (size_t axis = 0; axis < 3; ++axis)
                        nearer[axis] -= (here.value - kStep) * here.gradient[axis];
                    CHECK(here.value >= 0.0);
                    CHECK_THAT(DistanceBetween(here.gradient, {}), WithinAbs(1.0, 1e-9));
                    CHECK(At(output, grid, nearer).value <= kStep + 1e-9);
                }
                CHECK(At(CellsOutput::Random1, grid, p).gradient == Point{});
                CHECK(At(CellsOutput::Random2, grid, p).gradient == Point{});
            }
        }
    }
}

TEST_CASE("cells: the random numbers are 0 to 1, spread evenly, and nothing like each other",
          "[field][cells]")
{
    const CellGrid grid{.dims = 2, .jitter = 0.0, .seed = 4.0};
    double sum1 = 0.0, sum2 = 0.0, together = 0.0;
    for (int cell = 0; cell < 60 * 60; ++cell)
    {
        const Point middle{cell % 60 + 0.5, cell / 60 + 0.5, 0.0};
        const Point byItsSide{middle[0] + 0.45, middle[1] - 0.45, 3.0};
        const double random1 = At(CellsOutput::Random1, grid, middle).value;
        const double random2 = At(CellsOutput::Random2, grid, middle).value;
        CHECK(At(CellsOutput::Random1, grid, byItsSide).value == random1);
        CHECK((std::min(random1, random2) >= 0.0 && std::max(random1, random2) <= 1.0));
        sum1 += random1 / 3600.0;
        sum2 += random2 / 3600.0;
        together += random1 * random2 / 3600.0;
    }
    CHECK_THAT(sum1, WithinAbs(0.5, 0.02));
    CHECK_THAT(sum2, WithinAbs(0.5, 0.02));
    CHECK_THAT(together, WithinAbs(0.25, 0.01)); // 0.33 if they were the same, 0.17 if opposite
}

TEST_CASE("cells: a seed always gives the same cells, in every version", "[field][cells]")
{
    const CellGrid flat{.dims = 2, .size = 0.8, .seed = 7.0};
    const CellGrid deep{.dims = 3, .size = 0.8, .seed = 7.0};
    const Point p{3.2, -1.7, 0.4};
    CHECK_THAT(At(CellsOutput::ToPoint, flat, p).value, WithinAbs(0.527187187407, 1e-9));
    CHECK_THAT(At(CellsOutput::Random1, flat, p).value, WithinAbs(0.655758717999, 1e-9));
    CHECK_THAT(At(CellsOutput::ToPoint, deep, p).value, WithinAbs(0.546464550212, 1e-9));
    CHECK_THAT(At(CellsOutput::Random2, deep, p).value, WithinAbs(0.496291667002, 1e-9));
}

namespace {

/// The field of `formula`, whose a, b and c are these outputs of a Cells node.
auto CompileWithCells(model::CellsParams params,
                      const std::string& formula,
                      const std::vector<CellsOutput>& outputs) -> field::FieldProgram
{
    test::NodeScene scene;
    const std::string cells = scene.Add(NodeType::Cells, [&](auto& n) { n.params = params; });
    const std::string expression = scene.Add(NodeType::Expression, [&](model::Node& n) {
        model::ParamsOf<model::ExpressionParams>(n).formula = formula;
    });
    for (size_t i = 0; i < outputs.size(); ++i)
        REQUIRE(model::Connect(scene.Graph(), cells, expression, static_cast<int>(i), {},
                               static_cast<int>(outputs[i])));
    return field::Compile(scene.Graph(), expression);
}

} // namespace

TEST_CASE("cells: a patch pays for one search, and for the edge only when it's wired",
          "[field][cells]")
{
    const auto many =
        CompileWithCells({.threeD = true}, "a + b + c",
                         {CellsOutput::ToPoint, CellsOutput::Random1, CellsOutput::Random2});
    const std::string glsl = field::FunctionGlsl(many, "f");
    CHECK(glsl.find("gvCellScan(") == glsl.rfind("gvCellScan("));
    CHECK(glsl.find("gvCellToEdge(") == std::string::npos);
    CHECK(many.uniforms.size() == 3);
    CHECK(many.dims == 3);
}

TEST_CASE("cells: distances have an exact bound; random numbers jump, so they have none, like Step",
          "[field][cells]")
{
    const std::vector<float> uniforms{0.3f, 1.f, 1.f}; // size, jitter, seed
    for (int output = 0; output < 4; ++output)
    {
        const bool jumps = output >= static_cast<int>(CellsOutput::Random1);
        const auto program = CompileWithCells({}, "a", {static_cast<CellsOutput>(output)});
        const field::DistanceBound bound = field::Bound(program, uniforms);
        CHECK((jumps ? std::isinf(bound.lipschitz) : bound.lipschitz == 1.0));
        CHECK(bound.exact == !jumps);
        CHECK(field::PeriodOf(program, uniforms)[0] == 0.0); // not the same everywhere
        CHECK(program.dims == 2);
    }
}
