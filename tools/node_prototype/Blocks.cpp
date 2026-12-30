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

auto Ball(const Mat4& body, Vec3 at, float radius, Vec3 tone) -> Solid
{
    return {.body = body * Moved(at),
            .half = {radius, radius, radius},
            .corner = radius,
            .edge = radius,
            .tone = tone,
            .castsShadow = 0.0f};
}

/// A square block of flat colour.
auto Box(const Mat4& body, Vec3 at, Vec3 half, Vec3 tone) -> Solid
{
    return {.body = body * Moved(at),
            .half = half,
            .corner = 0.0f,
            .edge = 0.0f,
            .tone = tone,
            .castsShadow = 0.0f,
            .isBare = 1.0f};
}

/// A thin rounded bar lying on the face.
auto Bar(const Mat4& body, Stretch across, Vec3 at, float thick, Vec3 tone) -> Solid
{
    const float half = std::max((across.to - across.from) * 0.5f, thick);
    const float middle = (across.from + across.to) * 0.5f;
    return {.body = body * Moved({middle, at.y, at.z}),
            .half = {half, thick, 3.2f},
            .corner = thick,
            .edge = std::min(thick, 3.2f),
            .tone = tone,
            .castsShadow = 0.0f};
}

auto FilledPart(const SliderLook& look) -> Stretch
{
    return {std::min(look.fillsFrom, look.knob), std::max(look.fillsFrom, look.knob)};
}

auto RoundSlider(const Mat4& body, const SliderLook& look) -> Parts
{
    constexpr float kThick = 3.2f;
    const float line = look.groove.top;
    const auto bar = [&](Stretch across, float lift, float thick, Vec3 tone) {
        return Bar(body, across, {0.0f, line, look.above + lift}, thick, tone);
    };

    Parts blocks;
    blocks.Add(bar({look.groove.left, look.groove.right}, 0.0f, kThick, look.empty));
    if (look.reach)
        blocks.Add(bar(*look.reach, 0.4f, kThick * 1.7f, look.between));
    blocks.Add(bar(FilledPart(look), 0.8f, kThick, look.full));
    if (look.now)
        blocks.Add(Ball(body, {*look.now, line, look.above + 3.0f}, 5.5f, look.full));
    blocks.Add(Ball(body, {look.knob, line, look.above + 4.0f}, 10.0f * look.tall, kWhite));
    return blocks;
}

/// Flat strips and a solid handle, their sizes whole pixels.
auto SquareSlider(const Mat4& body, const SliderLook& look, const PixelSizes& pixels) -> Parts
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

auto RoundPin(const Mat4& body, const PinLook& look) -> Parts
{
    const float radius = (look.colour ? 10.5f : 8.0f) * look.grown;
    Parts blocks;
    blocks.Add(Ball(body, look.at, radius, look.colour.value_or(kWhite)));
    return blocks;
}

auto SquarePin(const Mat4& body, const PinLook& look, const PixelSizes& pixels) -> Parts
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

} // namespace

auto SliderBlocks(const Mat4& body, const SliderLook& look, const PixelSizes& pixels) -> Parts
{
    return pixels.areSquare ? SquareSlider(body, look, pixels) : RoundSlider(body, look);
}

auto PinBlocks(const Mat4& body, const PinLook& look, const PixelSizes& pixels) -> Parts
{
    return pixels.areSquare ? SquarePin(body, look, pixels) : RoundPin(body, look);
}

} // namespace gv::prototype
