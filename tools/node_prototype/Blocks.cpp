// Puts sliders and pins together. See Blocks.hpp.

#include "Blocks.hpp"

#include <algorithm>
#include <cmath>

namespace gv::prototype {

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

auto FilledPart(const SliderLook& look) -> Stretch
{
    return {std::min(look.fillsFrom, look.knob), std::max(look.fillsFrom, look.knob)};
}

} // namespace

/// Flat strips and a solid handle, their sizes whole pixels.
auto SliderBlocks(const Mat4& body, const SliderLook& look, const PixelSizes& pixels) -> Parts
{
    constexpr float kFlat = 0.05f;
    const float line = look.groove.top;
    const float thick = HalfInWholePixels(5.0f, pixels.perUnit, 1.0f);
    const float wide = HalfInWholePixels(7.0f, pixels.perUnit, 2.0f);
    const float reach = HalfInWholePixels(7.0f, pixels.perUnit, 1.0f) * 2.0f;
    const auto strip = [&](Stretch across, float lift, float half, Vec3 tone) {
        const float middle = (across.from + across.to) * 0.5f;
        return Box(body, {middle, line, look.above + lift},
                   {(across.to - across.from) * 0.5f, half, kFlat}, tone);
    };

    Parts blocks;
    blocks.Add(strip({look.groove.left, look.groove.right}, 0.5f, thick, look.empty));
    if (look.reach)
        blocks.Add(strip(*look.reach, 0.8f, thick * 2.0f, look.between));
    blocks.Add(strip(FilledPart(look), 1.1f, thick, look.full));
    if (look.now)
    {
        const float half = HalfInWholePixels(9.0f, pixels.perUnit, pixels.line * 2.0f + 1.0f);
        const float inside = half - pixels.line / pixels.perUnit;
        const Vec3 at{*look.now, line, look.above + 1.4f};
        blocks.Add(Box(body, at, {half, half, kFlat}, look.full));
        blocks.Add(Box(body, {at.x, at.y, at.z + 0.3f}, {inside, inside, kFlat}, look.empty));
    }
    blocks.Add(Box(body, {look.knob, line, look.above + 2.0f},
                   {wide, (thick + reach) * look.tall, 2.0f}, look.full));
    return blocks;
}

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

    // Empty: paper with an edge of ink, which BigPixels draws itself.
    if (pixels.areBig)
    {
        Solid paper = Box(body, look.at, whole, kWhite);
        paper.isBare = 0.0f;
        paper.isPlain = 1.0f;
        blocks.Add(paper);
        return blocks;
    }

    const float inside = half - pixels.line / pixels.perUnit;
    const float out = half + 0.5f;
    blocks.Add(Box(body, look.at, whole, kInk));
    blocks.Add(Box(body, look.at, {inside, inside, out}, kWhite)); // seen from the front
    blocks.Add(Box(body, look.at, {out, inside, inside}, kWhite)); // and from the side
    return blocks;
}

} // namespace gv::prototype
