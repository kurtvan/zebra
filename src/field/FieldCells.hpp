#pragma once

// The Cells node's fields: a grid with one point in each cell, moved off its middle by a seeded
// random (Voronoi cells, or a regular grid at Jitter 0), as GLSL and its CPU twin. Pure: no GL.
//
// It works in two parts, so a patch pays only for what it uses. The search finds the nearest point,
// once for all of a node's outputs. Each output is then worked out from that: most are a line of
// maths, and only the distance to the nearest edge looks round the neighbours a second time.

#include "field/FieldCompiler.hpp"
#include "model/Graph.hpp"

#include <array>
#include <string>

namespace gv::field {

/// The grid a Cells node's settings make.
struct CellGrid {
    int dims{2};        //!< 2: the same all along z. 3: cells in every direction.
    double size{1.0};   //!< How wide a grid cell is.
    double jitter{1.0}; //!< 0..1: how much of its cell a point can be anywhere in.
    double seed{0.0};   //!< Rounded to a whole number.
};

/// The point nearest to `p`, for CellsAt. Not a field: `value` says which neighbouring cell it's in,
/// and `gradient` holds the way from it to `p`, in cells.
auto SearchCells(const CellGrid& grid, std::array<double, 3> p) -> Dual;
/// Output `output` at `p`, given SearchCells there.
auto CellsAt(model::CellsOutput output,
             const CellGrid& grid,
             const Dual& nearest,
             std::array<double, 3> p) -> Dual;

/// Whether an output jumps from cell to cell. Then it has no bound, as Step and Floor have none, and
/// a ray steps by the slope it finds. The others are exact distances.
constexpr auto CellsJump(model::CellsOutput output) -> bool
{
    return output == model::CellsOutput::Random1 || output == model::CellsOutput::Random2;
}

/// The GLSL calls that do the same. `cells` is "vec3(size, jitter, seed)", `nearest` the search's.
auto CellSearchCall(int dims, const std::string& cells) -> std::string;
auto CellsCall(model::CellsOutput output,
               int dims,
               const std::string& nearest,
               const std::string& cells) -> std::string;
/// The prelude's helpers. They need NoiseGlsl's hash before them.
auto CellsGlsl() -> const char*;

} // namespace gv::field
