// Puts pins together. See Blocks.hpp.

#include "graphview/draw/Blocks.hpp"

#include "graphview/PinShapes.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr Vec3 kWhite{1.0f, 1.0f, 1.0f};

/// How many big pixels a pin is across: an odd number, so its shape has a middle.
auto PixelsAcross(const PinLook& look, const PixelSizes& pixels) -> int
{
    constexpr int kMost = 15;
    const auto wanted =
        static_cast<int>(std::lround(2.0f * kPinHalf * look.grown * pixels.perUnit));
    const int fewest = 2 * static_cast<int>(std::lround(pixels.line)) + 1;
    return std::clamp(wanted | 1, fewest, std::max(kMost, fewest));
}

/// A block of flat colour.
auto Box(const Mat4& body, Vec3 at, Vec3 half, Vec3 tone) -> Solid
{
    return {.body = body * Moved(at),
            .half = half,
            .tone = tone,
            .castsShadow = 0.0f,
            .isBare = 1.0f};
}

} // namespace

void AddPin(std::vector<Solid>& blocks,
            const Mat4& body,
            const PinLook& look,
            const PixelSizes& pixels)
{
    const int across = PixelsAcross(look, pixels);
    const float pixel = 1.0f / pixels.perUnit;
    const float reach = static_cast<float>(across) * pixel * 0.5f;

    for (const PinStrip& strip : StripsOf(look.carries, across))
    {
        const float along = static_cast<float>(strip.left + strip.right) * pixel * 0.5f - reach;
        const float up = static_cast<float>(strip.bottom + strip.top) * pixel * 0.5f - reach;
        const float wide = static_cast<float>(strip.right - strip.left) * pixel * 0.5f;
        const float tall = static_cast<float>(strip.top - strip.bottom) * pixel * 0.5f;
        const bool isSide = look.isSeenFromSide;
        const Vec3 off = isSide ? Vec3{0.0f, up, along} : Vec3{along, up, 0.0f};
        const Vec3 half = isSide ? Vec3{reach, tall, wide} : Vec3{wide, tall, reach};

        Solid part = Box(body, look.at + off, half, look.colour.value_or(kWhite));
        if (!look.colour) // empty: paper, which BigPixels gives an edge of ink
        {
            part.isBare = 0.0f;
            part.isPlain = 1.0f;
        }
        blocks.push_back(part);
    }
}

} // namespace gv::graphview
