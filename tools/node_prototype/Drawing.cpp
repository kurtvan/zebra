// Sizes on the screen, and the wires' colours. See Drawing.hpp.

#include "Drawing.hpp"

namespace gv::prototype {

auto LevelOf(const Drawing& drawing, const PlacedLevel& level) -> const Level&
{
    return drawing.graph.levels[static_cast<std::size_t>(level.level)];
}

auto PixelsPerUnit(const Drawing& drawing, const Mat4& body) -> float
{
    return ScaleOf(body) / drawing.view.HeightSeen() * drawing.height;
}

auto PixelsPerUnitInView(const Drawing& drawing, const Node& node, const Mat4& body) -> float
{
    const bool isSideways = node.side == Side::Inputs || node.side == Side::Outputs;
    const float deep = (isSideways ? node.half.x : node.half.z) * ScaleOf(body);
    const Look& look = drawing.view.Now();
    const float nearer = PointAt(body, {}).z + deep - look.at.z;
    return PixelsPerUnit(drawing, body) * look.distance / (look.distance - nearer);
}

auto IsInSight(const Drawing& drawing, const Node& node, const Mat4& body) -> bool
{
    constexpr float kLeanRoom = 1.35f;
    const float scale = ScaleOf(body);
    const Vec3 off = PointAt(body, {}) - drawing.view.Now().at;
    const float reach = (node.half.x + node.half.z) * scale;
    const float reachUp = (node.half.y + node.half.z) * scale;
    return std::abs(off.x) - reach < drawing.view.WidthSeen() * 0.5f * kLeanRoom &&
           std::abs(off.y) - reachUp < drawing.view.HeightSeen() * 0.5f * kLeanRoom;
}

auto IsTiny(const Drawing& drawing, const Node& node, const Mat4& body) -> bool
{
    constexpr float kSmallestWidth = 26.0f; // pixels
    return PixelsPerUnit(drawing, body) * node.half.x * 2.0f < kSmallestWidth;
}

auto ColourOf(Carries carries) -> Vec3
{
    switch (carries)
    {
        case Carries::Number:
            return {1.00f, 0.47f, 0.10f};
        case Carries::Audio:
            return {0.10f, 0.74f, 0.33f};
        case Carries::Object:
            return {0.62f, 0.30f, 1.00f};
        case Carries::Field:
            return {0.05f, 0.74f, 0.76f};
        case Carries::Picture:
            break;
    }
    return {0.16f, 0.36f, 1.00f};
}

} // namespace gv::prototype
