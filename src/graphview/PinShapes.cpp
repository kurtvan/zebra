// Pins' shapes, row by row. See PinShapes.hpp.

#include "graphview/PinShapes.hpp"

#include <cmath>
#include <cstdlib>
#include <utility>

namespace gv::graphview {

namespace {

/// Where a row starts and ends, `off` rows from the middle one of a shape that reaches `reach`
/// pixels from its middle.
auto RowAt(Carries carries, int reach, int off) -> std::pair<int, int>
{
    const int whole = 2 * reach + 1;
    const auto centred = [&](int half) { return std::pair{reach - half, reach + half + 1}; };

    switch (carries)
    {
        case Carries::Picture: {
            const float radius = static_cast<float>(reach) + 0.1f; // or it ends in single pixels
            const auto up = static_cast<float>(off);
            return centred(static_cast<int>(std::lround(std::sqrt(radius * radius - up * up))));
        }
        case Carries::Number:
            return centred(reach - off);
        case Carries::Object:
            return {0, whole - 2 * off};
        case Carries::Field:
            return centred(reach - (off + 1) / 2);
        case Carries::Audio:
            break;
    }
    return {0, whole};
}

} // namespace

auto StripsOf(Carries carries, int across) -> PinStrips
{
    PinStrips strips;
    if (across < kFewestForShape)
    {
        strips.Add({0, 0, across, across});
        return strips;
    }

    const int reach = across / 2;
    for (int row = 0; row < across; ++row)
    {
        const auto [left, right] = RowAt(carries, reach, std::abs(row - reach));
        PinStrip* last = strips.Last();
        const bool isLikeLast = last != nullptr && last->left == left && last->right == right;
        if (isLikeLast)
            last->top = row + 1;
        else
            strips.Add({left, row, right, row + 1});
    }
    return strips;
}

} // namespace gv::graphview
