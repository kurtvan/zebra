// Sizes on the screen, and the wires' colours. See Drawing.hpp.

#include "graphview/draw/Drawing.hpp"

#include "graphview/StudyLook.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

auto LevelOf(const Drawing& drawing, const PlacedLevel& level) -> const Level&
{
    return drawing.graph.levels[static_cast<std::size_t>(level.level)];
}

auto IsPicked(const Drawing& drawing, const PlacedLevel& level, const PlacedNode& node) -> bool
{
    const Picked here{level.level, node.node};
    const std::string& id = LevelOf(drawing, level).nodes[static_cast<std::size_t>(node.node)].id;
    if (Names(StudyNow().selected, id))
        return true;

    return std::ranges::find(drawing.picked, here) != drawing.picked.end();
}

auto SeenIn(const Drawing& drawing, const PlacedLevel& level) -> SeenLevel
{
    return SeeLevel(drawing.graph, level, drawing.view);
}

auto WireHeldOn(const Drawing& drawing, const PlacedLevel& level) -> const WireInHand*
{
    const bool isHere = drawing.wireHeld && drawing.wireHeld->level == level.level;
    return isHere ? &*drawing.wireHeld : nullptr;
}

auto LitOn(const Drawing& drawing, const PlacedLevel& level) -> std::vector<LitWire>
{
    std::vector<LitWire> here = drawing.lit;
    std::erase_if(here, [&](const LitWire& lit) { return lit.level != level.level; });
    return here;
}

auto FindLit(const Drawing& drawing, const PlacedLevel& level, const Pin& pin) -> const LitWire*
{
    const auto found = std::ranges::find_if(drawing.lit, [&](const LitWire& lit) {
        return lit.level == level.level && std::ranges::find(lit.pins, pin) != lit.pins.end();
    });
    return found != drawing.lit.end() ? &*found : nullptr;
}

auto PictureOf(const Drawing& drawing, const ScreenShown& shown) -> const ScreenPicture*
{
    const Level& level = drawing.graph.levels[static_cast<std::size_t>(shown.level)];
    const Node& node = level.nodes[static_cast<std::size_t>(shown.node)];
    const auto found = drawing.pictures.byId.find(node.picture);
    return found != drawing.pictures.byId.end() ? &found->second : nullptr;
}

auto PixelsPerUnit(const Drawing& drawing, const Mat4& body) -> float
{
    return ScaleOf(body) / drawing.view.HeightSeen() * drawing.height;
}

auto IsInSight(const Drawing& drawing, const Node& node, const Mat4& body, float room) -> bool
{
    constexpr float kLeanRoom = 1.35f;
    const float scale = ScaleOf(body);
    const Vec3 off = PointAt(body, {}) - drawing.view.Now().at;
    const float reach = (node.half.x + node.half.z + room) * scale;
    const float reachUp = (node.half.y + node.half.z + room) * scale;
    return std::abs(off.x) - reach < drawing.view.WidthSeen() * 0.5f * kLeanRoom &&
           std::abs(off.y) - reachUp < drawing.view.HeightSeen() * 0.5f * kLeanRoom;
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

} // namespace gv::graphview
