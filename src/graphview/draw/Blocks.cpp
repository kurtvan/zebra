// Puts pins together. See Blocks.hpp.

#include "graphview/draw/Blocks.hpp"

#include "graphview/PinShapes.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr Vec3 kWhite{1.0f, 1.0f, 1.0f};

/// How many big pixels a pin is across: an odd number, so its shape has a middle. An empty one's
/// edge of ink lies inside it, so it's wider, if there's room for that between two rows' pins.
auto PixelsAcross(const PinLook& look, const PixelSizes& pixels) -> int
{
    constexpr float kBetweenRows = 17.0f; // from one row's pin to the next
    const auto wanted =
        static_cast<int>(std::lround(2.0f * kPinHalf * look.grown * pixels.perUnit));
    const int line = static_cast<int>(std::lround(pixels.line));
    const int across = std::max(wanted | 1, 2 * line + 1);

    const int withEdge = across + 2 * line;
    const bool hasRoom = static_cast<float>(withEdge) <= kBetweenRows * pixels.perUnit;
    const bool isEmptyShape = !look.colour && across >= kFewestForShape;
    return isEmptyShape && hasRoom ? withEdge : across;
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
    const int cells = std::min(across, kFinestShape);
    const float reach = static_cast<float>(across) * 0.5f / pixels.perUnit;
    const float cell = 2.0f * reach / static_cast<float>(cells);
    const Mat4 facing = body * Moved(look.at) * Turned(look.turnedBack);

    for (const PinStrip& strip : StripsOf(look.carries, cells))
    {
        const Vec3 middle{static_cast<float>(strip.left + strip.right) * cell * 0.5f - reach,
                          static_cast<float>(strip.bottom + strip.top) * cell * 0.5f - reach, 0.0f};
        const Vec3 half{static_cast<float>(strip.right - strip.left) * cell * 0.5f,
                        static_cast<float>(strip.top - strip.bottom) * cell * 0.5f, reach};

        Solid part = Box(facing, middle, half, look.colour.value_or(kWhite));
        if (!look.colour) // empty: paper, which BigPixels gives an edge of ink
        {
            part.isBare = 0.0f;
            part.isPlain = 1.0f;
        }
        blocks.push_back(part);
    }
}

} // namespace gv::graphview
