// The Cells node's fields in GLSL and on the CPU, line for line the same (FieldCells.hpp).
//
// How far the searches look, so nothing is ever cut off, at any jitter. Lengths are in cells, and
// D is a cell's diagonal: root 2 in 2D, root 3 in 3D. Ring r is the cells r away from p's own. Its
// points are at least r - 1 from p, as p can be right at its own cell's side.
//
// - The nearest point is never further than D: p's own cell has one. Ring 3 is at least 2 away,
//   more than D, so rings 0 to 2 are enough.
// - The nearest edge, E away, is halfway between the nearest point, F away, and another, R away.
//   That edge is at least (R - F) / 2 away, so only points nearer than F + 2E matter. A circle of
//   radius F + E, round the spot E further from the nearest point than p, holds no point. As every
//   spot has a point within D, F + E is at most D, and so F + 2E at most 2D: 3.47 in 3D. Ring 5 is
//   at least 4 away, so rings 0 to 4 are enough.
//
// Both stop at the first ring too far to matter, nearly always ring 1 or 2, and skip cells that are
// too far before working out their points.

#include "field/FieldCells.hpp"

#include "field/FieldNoise.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace gv::field {

namespace {

using model::CellsOutput;
using Vector = std::array<double, 3>;
using Offset = std::array<int, 3>; //!< From p's own cell to another.

constexpr int kNearestRings = 2;
constexpr int kEdgeRings = 4;
constexpr double kFar = 1e9;                   // further than any point
constexpr std::int64_t kCellBias = 0x40000000; // keeps cell numbers positive before they're hashed

auto Dot(const Vector& a, const Vector& b) -> double
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

auto LengthOf(const Vector& v) -> double
{
    return std::sqrt(Dot(v, v));
}

auto Minus(const Vector& a, const Vector& b) -> Vector
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

auto Scaled(const Vector& v, double by) -> Vector
{
    return {v[0] * by, v[1] * by, v[2] * by};
}

/// `p`'s place in the grid, and all that's needed to find the points around it.
struct Place {
    int dims{2};
    std::array<std::int64_t, 3> home{}; //!< The cell it's in.
    Vector at{};                        //!< Where in that cell, 0..1. In 2D, z is always halfway.
    Vector spread{};                    //!< How much of a cell its point can be anywhere in.
    std::uint32_t seedBits{0};
};

auto PlaceOf(const CellGrid& grid, const Vector& p) -> Place
{
    const double jitter = std::clamp(grid.jitter, 0.0, 1.0);

    Place place{.dims = grid.dims, .at = {0.5, 0.5, 0.5}};
    place.seedBits = HashBits(static_cast<std::uint32_t>(std::max(grid.seed, 0.0) + 0.5));
    for (size_t axis = 0; axis < static_cast<size_t>(grid.dims); ++axis)
    {
        const double inCells = p[axis] / std::max(grid.size, 0.001);
        const double cell = std::floor(inCells);
        place.home[axis] = static_cast<std::int64_t>(cell);
        place.at[axis] = inCells - cell;
        place.spread[axis] = jitter;
    }
    return place;
}

auto HashOfCell(const Place& place, const Offset& offset) -> std::uint32_t
{
    const auto bits = [&](size_t axis) {
        return static_cast<std::uint32_t>(place.home[axis] + offset[axis] + kCellBias);
    };
    return HashBits(bits(0) ^ HashBits(bits(1) ^ HashBits(bits(2) ^ place.seedBits)));
}

/// Where the point of the cell at `offset` is, from the corner of p's own cell. Its random numbers
/// are 10 bits of the hash each, never quite 0 or 1, so no two cells' points are in one place.
auto PointOf(const Place& place, const Offset& offset) -> Vector
{
    const std::uint32_t hash = HashOfCell(place, offset);

    Vector point{};
    for (size_t axis = 0; axis < 3; ++axis)
    {
        const double random = (((hash >> (2 + 10 * axis)) & 1023u) + 0.5) / 1024.0;
        point[axis] = offset[axis] + 0.5 + place.spread[axis] * (random - 0.5);
    }
    return point;
}

/// The nearest to p that the point of the cell at `offset` could be.
auto GapTo(const Place& place, const Offset& offset) -> double
{
    Vector gap{};
    for (size_t axis = 0; axis < 3; ++axis)
    {
        const double toMiddle = std::abs(offset[axis] + 0.5 - place.at[axis]);
        gap[axis] = std::max(toMiddle - 0.5 * place.spread[axis], 0.0);
    }
    return LengthOf(gap);
}

/// The nearest to p that any point in `ring` could be.
auto GapToRing(const Place& place, int ring) -> double
{
    double reach = 0.0;
    for (size_t axis = 0; axis < 3; ++axis)
        reach = std::max(reach, std::abs(place.at[axis] - 0.5) + 0.5 * place.spread[axis]);
    return ring - reach;
}

/// An offset within the nearest search's rings as one number, and back.
auto NumberOf(const Offset& offset) -> double
{
    return (offset[0] + 2) + 5 * (offset[1] + 2) + 25 * (offset[2] + 2);
}

auto OffsetOf(double number) -> Offset
{
    const int n = static_cast<int>(number + 0.5);
    return {n % 5 - 2, n / 5 % 5 - 2, n / 25 - 2};
}

auto ToPoint(const CellGrid& grid, const Dual& nearest) -> Dual
{
    const double length = LengthOf(nearest.gradient);
    const double distance = std::max(grid.size, 0.001) * length;
    if (length < 1e-6)
        return {distance, {1.0, 0.0, 0.0}}; // right on the point: any way is away from it

    return {distance, Scaled(nearest.gradient, 1.0 / length)};
}

/// Calls `visit` with each cell in `ring`: the outside of a cube, or in 2D of a square.
template<typename Visit>
void VisitRing(int ring, int dims, const Visit& visit)
{
    const int rise = dims == 3 ? ring : 0;
    for (int z = -rise; z <= rise; ++z)
        for (int y = -ring; y <= ring; ++y)
        {
            const bool isWholeRow = std::abs(z) == ring || std::abs(y) == ring;
            for (int x = -ring; x <= ring; x += isWholeRow ? 1 : 2 * ring)
                visit(Offset{x, y, z});
        }
}

/// The nearest point to p, as SearchCells gives it, or (forEdge) how far the nearest side of the
/// cell of the point already found is.
auto ScanCells(const Place& place, bool forEdge, const Dual& nearest) -> Dual
{
    const Offset own = OffsetOf(nearest.value);
    const int rings = forEdge ? kEdgeRings : kNearestRings;
    double best = kFar;
    double reach = kFar; // only points nearer than this matter
    Dual found;
    const auto tryCell = [&](const Offset& offset) {
        const bool isOwn = forEdge && offset == own;
        if (isOwn || GapTo(place, offset) >= reach)
            return;

        const Vector from = Minus(place.at, PointOf(place, offset));
        const Vector inward = Minus(from, nearest.gradient); // from there to the one already found
        const double width = LengthOf(inward);
        const double toMiddle = Dot(from, inward) + Dot(nearest.gradient, inward);
        const double away = forEdge ? 0.5 * toMiddle / width : LengthOf(from);
        if (away >= best)
            return;

        best = away;
        reach = forEdge ? LengthOf(nearest.gradient) + 2.0 * best : best;
        found = {NumberOf(offset), from};
        if (forEdge)
            found = {std::max(best, 0.0), Scaled(inward, 1.0 / width)};
    };

    for (int ring = 0; ring <= rings && GapToRing(place, ring) < reach; ++ring)
        VisitRing(ring, place.dims, tryCell);
    return found;
}

auto ToEdge(const CellGrid& grid, const Dual& nearest, const Vector& p) -> Dual
{
    Dual edge = ScanCells(PlaceOf(grid, p), true, nearest);
    edge.value *= std::max(grid.size, 0.001);
    return edge;
}

/// 0..1, the same all over a cell, so it has no slope. `salt` makes each output's its own.
auto RandomOf(std::uint32_t salt, const CellGrid& grid, const Dual& nearest, const Vector& p)
    -> Dual
{
    const std::uint32_t hash = HashOfCell(PlaceOf(grid, p), OffsetOf(nearest.value));
    return {(HashBits(hash ^ salt) >> 8) / 16777215.0, {}};
}

/// The prelude's helpers, after the two ring counts.
constexpr const char* kCellsGlsl =
    R"(// `cells` is their size, jitter and seed; `at` is where p is in its own cell, `home`.
ivec3 gvCellPlace(vec3 p, int dims, vec3 cells, out vec3 at, out vec3 spread, out uint seedBits)
{
    vec3 flatten = vec3(1.0, 1.0, dims == 3 ? 1.0 : 0.0);
    vec3 inCells = flatten * p / max(cells.x, 0.001);
    vec3 home = floor(inCells);
    at = inCells - home + 0.5 * (1.0 - flatten);
    spread = flatten * clamp(cells.y, 0.0, 1.0);
    seedBits = gvFieldHash(uint(max(cells.z, 0.0) + 0.5));
    return ivec3(home);
}
uint gvCellHash(ivec3 cell, uint seedBits)
{
    uvec3 bits = uvec3(cell + 0x40000000);
    return gvFieldHash(bits.x ^ gvFieldHash(bits.y ^ gvFieldHash(bits.z ^ seedBits)));
}
vec3 gvCellPoint(ivec3 home, ivec3 offset, uint seedBits, vec3 spread)
{
    uint h = gvCellHash(home + offset, seedBits);
    vec3 random = (vec3(uvec3(h >> 2, h >> 12, h >> 22) & 1023u) + 0.5) / 1024.0;
    return vec3(offset) + 0.5 + spread * (random - 0.5);
}
float gvCellGap(vec3 at, ivec3 offset, vec3 spread)
{
    return length(max(abs(vec3(offset) + 0.5 - at) - 0.5 * spread, 0.0));
}
float gvCellRingGap(vec3 at, int ring, vec3 spread)
{
    vec3 reach = abs(at - 0.5) + 0.5 * spread;
    return float(ring) - max(reach.x, max(reach.y, reach.z));
}
ivec3 gvCellOffsetOf(float number)
{
    int n = int(number + 0.5);
    return ivec3(n % 5, (n / 5) % 5, n / 25) - 2;
}
// The nearest point, or (forEdge) the nearest side of the cell of the point already found.
vec4 gvCellScan(vec3 p, int dims, vec3 cells, bool forEdge, vec4 nearest)
{
    vec3 at, spread;
    uint seedBits;
    ivec3 home = gvCellPlace(p, dims, cells, at, spread, seedBits);
    ivec3 own = gvCellOffsetOf(nearest.x);
    float toOwn = length(nearest.yzw);
    float best = 1e9;
    float reach = 1e9; // only points nearer than this matter
    vec4 found = vec4(0.0);
    int rings = forEdge ? gvEdgeRings : gvNearestRings;
    for (int ring = 0; ring <= rings && gvCellRingGap(at, ring, spread) < reach; ++ring)
    {
        int rise = dims == 3 ? ring : 0;
        for (int z = -rise; z <= rise; ++z)
        for (int y = -ring; y <= ring; ++y)
        {
            bool isWholeRow = abs(z) == ring || abs(y) == ring;
            for (int x = -ring; x <= ring; x += isWholeRow ? 1 : 2 * ring)
            {
                ivec3 offset = ivec3(x, y, z);
                bool isOwn = forEdge && offset == own;
                if (isOwn || gvCellGap(at, offset, spread) >= reach)
                    continue;
                vec3 from = at - gvCellPoint(home, offset, seedBits, spread);
                vec3 inward = from - nearest.yzw; // from that point to the one already found
                float width = length(inward);
                float toSide = 0.5 * dot(from + nearest.yzw, inward) / width;
                float away = forEdge ? toSide : length(from);
                if (away >= best)
                    continue;
                best = away;
                reach = forEdge ? toOwn + 2.0 * best : best;
                float number = dot(vec3(offset + 2), vec3(1.0, 5.0, 25.0));
                found = forEdge ? vec4(max(best, 0.0), inward / width) : vec4(number, from);
            }
        }
    }
    return found;
}
vec4 gvCellToPoint(vec3 p, vec4 nearest, int dims, vec3 cells)
{
    float len = length(nearest.yzw);
    vec3 away = len < 1e-6 ? vec3(1.0, 0.0, 0.0) : nearest.yzw / len;
    return vec4(max(cells.x, 0.001) * len, away);
}
vec4 gvCellToEdge(vec3 p, vec4 nearest, int dims, vec3 cells)
{
    return gvCellScan(p, dims, cells, true, nearest) * vec4(max(cells.x, 0.001), vec3(1.0));
}
vec4 gvCellRandom(uint salt, vec3 p, vec4 nearest, int dims, vec3 cells)
{
    vec3 at, spread;
    uint seedBits;
    ivec3 home = gvCellPlace(p, dims, cells, at, spread, seedBits);
    uint h = gvFieldHash(gvCellHash(home + gvCellOffsetOf(nearest.x), seedBits) ^ salt);
    return vec4(float(h >> 8) / 16777215.0, vec3(0.0));
}
)";

/// The start of each output's call to its helper in the prelude, by CellsOutput.
constexpr const char* kCalls[] = {
    "gvCellToPoint(",
    "gvCellToEdge(",
    "gvCellRandom(0x9e3779b9u, ",
    "gvCellRandom(0x85ebca6bu, ",
};
static_assert(std::size(kCalls) == static_cast<size_t>(CellsOutput::Random2) + 1);

} // namespace

auto SearchCells(const CellGrid& grid, std::array<double, 3> p) -> Dual
{
    return ScanCells(PlaceOf(grid, p), false, {});
}

auto CellsAt(CellsOutput output, const CellGrid& grid, const Dual& nearest, Vector p) -> Dual
{
    switch (output)
    {
        case CellsOutput::ToPoint:
            return ToPoint(grid, nearest);
        case CellsOutput::ToEdge:
            return ToEdge(grid, nearest, p);
        case CellsOutput::Random1:
            return RandomOf(0x9e3779b9u, grid, nearest, p);
        case CellsOutput::Random2:
            return RandomOf(0x85ebca6bu, grid, nearest, p);
    }
    return {};
}

auto CellSearchCall(int dims, const std::string& cells) -> std::string
{
    return "gvCellScan(p, " + std::to_string(dims) + ", " + cells + ", false, vec4(0.0))";
}

auto CellsCall(CellsOutput output, int dims, const std::string& nearest, const std::string& cells)
    -> std::string
{
    return kCalls[static_cast<size_t>(output)] + ("p, " + nearest) + ", " + std::to_string(dims) +
           ", " + cells + ")";
}

auto CellsGlsl() -> const char*
{
    static const std::string glsl = "const int gvNearestRings = " + std::to_string(kNearestRings) +
                                    ";\nconst int gvEdgeRings = " + std::to_string(kEdgeRings) +
                                    ";\n" + kCellsGlsl;
    return glsl.c_str();
}

} // namespace gv::field
