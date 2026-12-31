// Puts pins together. See Blocks.hpp.

#include "graphview/draw/Blocks.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr Vec3 kWhite{1.0f, 1.0f, 1.0f};

/// Half of the nearest whole number of pixels to a size (and at least `fewest`), in a node's units,
/// so alike things look alike.
auto HalfInWholePixels(float size, float pixelsPerUnit, float fewest) -> float
{
    return std::max(std::round(size * pixelsPerUnit), fewest) * 0.5f / pixelsPerUnit;
}

/// A square block of flat colour.
auto Box(const Mat4& body, Vec3 at, Vec3 half, Vec3 tone) -> Solid
{
    return {.body = body * Moved(at),
            .half = half,
            .tone = tone,
            .castsShadow = 0.0f,
            .isBare = 1.0f};
}

} // namespace

auto PinBlocks(const Mat4& body, const PinLook& look, const PixelSizes& pixels) -> Parts
{
    const float half =
        HalfInWholePixels(2.0f * kPinHalf * look.grown, pixels.perUnit, pixels.line * 2.0f + 1.0f);
    const Vec3 whole{half, half, half};
    Parts blocks;
    if (look.colour)
    {
        blocks.Add(Box(body, look.at, whole, *look.colour));
        return blocks;
    }

    // Empty: paper, which BigPixels gives an edge of ink.
    Solid paper = Box(body, look.at, whole, kWhite);
    paper.isBare = 0.0f;
    paper.isPlain = 1.0f;
    blocks.Add(paper);
    return blocks;
}

} // namespace gv::graphview
