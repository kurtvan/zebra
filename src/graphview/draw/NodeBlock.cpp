// One node's blocks. See NodeBlock.hpp.

#include "graphview/draw/NodeBlock.hpp"

#include "graphview/Face.hpp"

#include <cmath>

namespace gv::graphview {

namespace {

/// The side of a block that faces the viewer most: its plane, looked at from outside, and its size.
struct NearSide {
    Mat4 plane{};
    Vec3 half{}; //!< Across, up, and how far out of the block's middle it is.
};

auto IsFromSide(const PlacedNode& placed) -> bool
{
    return std::abs(placed.front) <= std::abs(placed.left);
}

auto NearSideOf(const Solid& block, const PlacedNode& placed) -> NearSide
{
    const Vec3 half = block.half;
    if (IsFromSide(placed))
    {
        const float turn = placed.left > 0.0f ? -kQuarterTurn : kQuarterTurn;
        return {block.body * Turned(turn), {half.z, half.y, half.x}};
    }

    const float turn = placed.front < 0.0f ? 2.0f * kQuarterTurn : 0.0f;
    return {block.body * Turned(turn), half};
}

/// A flat strip that's level with the near side, but this far `behind` it.
auto StripBehind(const NearSide& side, const Rect& box, float behind, Vec3 tone, int number)
    -> Solid
{
    constexpr float kFlat = 0.05f;
    const Vec3 middle{(box.left + box.right) * 0.5f, (box.bottom + box.top) * 0.5f,
                      side.half.z - behind};
    return {.body = side.plane * Moved(middle),
            .half = {(box.right - box.left) * 0.5f, (box.top - box.bottom) * 0.5f, kFlat},
            .tone = tone,
            .castsShadow = 0.0f,
            .number = static_cast<float>(number),
            .isPlain = 1.0f};
}

/// How far strips go in behind the side, so there's no gap. A group's rim is wider, so nothing
/// shows in its hole.
constexpr float kInBehind = 6.0f;
/// How far they lie behind it, in the order they cover each other: behind the pins too, which
/// stand on the middle of a node's sides.
constexpr float kBehindPins = kHalfThickness + 2.5f * kPinHalf;

} // namespace

auto HoleOf(const PlacedNode& placed) -> float
{
    const float left = 1.0f - SmoothStep(0.05f, 0.95f, placed.open);
    return 1.0f - left * left * left;
}

auto BlockOf(const Node& node, const PlacedNode& placed) -> Solid
{
    const Rect all{-node.half.x, -node.half.y, node.half.x, node.half.y};
    const Rect seen = IsFromSide(placed) ? all : FaceOf(node);
    const float up = (seen.bottom + seen.top) * 0.5f;
    return {.body = placed.body * Moved({0.0f, up, 0.0f}),
            .half = {node.half.x, (seen.top - seen.bottom) * 0.5f, node.half.z},
            .open = HoleOf(placed),
            .tone = kInk,
            .isGroup = node.IsGroup() ? 1.0f : 0.0f};
}

void AddBorder(const Solid& block,
               const PlacedNode& placed,
               float pixel,
               int& numbered,
               std::vector<Solid>& blocks)
{
    const NearSide side = NearSideOf(block, placed);
    const auto addFrame = [&](float wide, float behind, Vec3 tone) {
        const float x = side.half.x;
        const float y = side.half.y;
        const int number = ++numbered;
        for (const Rect& box :
             {Rect{-x - wide, -y - wide, -x + kInBehind, y + wide},
              Rect{x - kInBehind, -y - wide, x + wide, y + wide},
              Rect{-x, y - kInBehind, x, y + wide}, Rect{-x, -y - wide, x, -y + kInBehind}})
            blocks.push_back(StripBehind(side, box, behind, tone, number));
    };

    addFrame(5.0f * pixel, kBehindPins + 2.0f, kInk);
    addFrame(3.0f * pixel, kBehindPins, kPaper);
}

void AddPages(const Solid& block,
              const PlacedNode& placed,
              float pixel,
              int& numbered,
              std::vector<Solid>& blocks)
{
    const NearSide side = NearSideOf(block, placed);
    const auto addPage = [&](float out, float behind) {
        const float x = side.half.x;
        const float y = side.half.y;
        const int number = ++numbered;
        for (const Rect& box : {Rect{x - kInBehind, -y + out, x + out, y + out},
                                Rect{-x + out, y - kInBehind, x, y + out}})
            blocks.push_back(StripBehind(side, box, behind, kInk, number));
    };

    addPage(6.0f * pixel, kBehindPins + 8.0f);
    addPage(3.0f * pixel, kBehindPins + 5.0f);
}

} // namespace gv::graphview
