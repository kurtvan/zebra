#pragma once

// What the graph is drawn onto and how it's seen, for one frame: what every part of its drawing
// needs.

#include "graphview/Places.hpp"
#include "graphview/WireInHand.hpp"
#include "graphview/draw/Program.hpp"
#include "graphview/draw/Screens.hpp"

#include <optional>
#include <vector>

namespace gv::graphview {

struct Drawing {
    const Graph& graph;
    const View& view;
    const std::vector<PlacedLevel>& placed;
    Picked picked{};
    bool hasDarkDisplays{false}; //!< White on black, instead of black on white.
    const std::optional<WireInHand>& wireHeld;
    double seconds{0.0};
    float width{1.0f}, height{1.0f}; //!< In pixels: big ones for shapes, the screen's for the rest.
    float line{1.5f};                //!< The outlines' width, in pixels.
    float wire{2.0f};                //!< A wire's width, in pixels.
    GLuint picture{0};               //!< The scene's picture, for nodes that show it.
    NoiseShown noise{};
};

/// How far above a node's face the things on it lie, so they aren't lost in it.
inline constexpr float kAboveFace = 0.7f;

auto LevelOf(const Drawing& drawing, const PlacedLevel& level) -> const Level&;
/// The level as its wires and name tags see it.
auto SeenIn(const Drawing& drawing, const PlacedLevel& level) -> SeenLevel;
/// The wire being dragged, if it's on this level.
auto WireHeldOn(const Drawing& drawing, const PlacedLevel& level) -> const WireInHand*;

/// How many pixels one of a node's units takes up.
auto PixelsPerUnit(const Drawing& drawing, const Mat4& body) -> float;
/// Whether any of a node can be in the window, or of what's within `room` of it, in its units.
auto IsInSight(const Drawing& drawing, const Node& node, const Mat4& body, float room = 0.0f)
    -> bool;

/// A wire's colour, by what it carries.
auto ColourOf(Carries carries) -> Vec3;

} // namespace gv::graphview
