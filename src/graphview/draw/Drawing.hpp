#pragma once

// What the graph is drawn onto and how it's seen, for one frame: what every part of its drawing
// needs.

#include "graphview/Figures.hpp"
#include "graphview/Places.hpp"
#include "graphview/ScreenPictures.hpp"
#include "graphview/WireInHand.hpp"
#include "graphview/draw/Program.hpp"

#include <optional>
#include <vector>

namespace gv::graphview {

struct Drawing {
    const Graph& graph;
    const View& view;
    const std::vector<PlacedLevel>& placed;
    const std::vector<Picked>& picked;
    const std::optional<WireInHand>& wireHeld;
    const std::vector<LitWire>& lit;
    double seconds{0.0};
    float width{1.0f}, height{1.0f}; //!< In pixels: big ones for shapes, the screen's for the rest.
    float perBigPixel{1.0f};         //!< How many of those are in a big one, across.
    float line{1.5f};                //!< The outlines' width, in pixels.
    float wire{2.0f};                //!< A wire's width, in pixels.
    bool isOnWhite{true};            //!< What's behind it. If not, ink alone may not show.
    const ScreenPictures& pictures;
};

auto LevelOf(const Drawing& drawing, const PlacedLevel& level) -> const Level&;
auto IsPicked(const Drawing& drawing, const PlacedLevel& level, const PlacedNode& node) -> bool;
/// The level as its wires and name tags see it.
auto SeenIn(const Drawing& drawing, const PlacedLevel& level) -> SeenLevel;
/// The wire being dragged, if it's on this level.
auto WireHeldOn(const Drawing& drawing, const PlacedLevel& level) -> const WireInHand*;

/// The wires that are lit on this level.
auto LitOn(const Drawing& drawing, const PlacedLevel& level) -> std::vector<LitWire>;
/// The one that a pin of this level is lit with. Null: it isn't.
auto FindLit(const Drawing& drawing, const PlacedLevel& level, const Pin& pin) -> const LitWire*;

/// What's on that screen. Null: nobody gave a picture for it.
auto PictureOf(const Drawing& drawing, const ScreenShown& shown) -> const ScreenPicture*;

/// How many pixels one of a node's units takes up.
auto PixelsPerUnit(const Drawing& drawing, const Mat4& body) -> float;
/// Whether any of a node can be in the window, or of what's within `room` of it, in its units.
auto IsInSight(const Drawing& drawing, const Node& node, const Mat4& body, float room = 0.0f)
    -> bool;

/// A wire's colour, by what it carries.
auto ColourOf(Carries carries) -> Vec3;

} // namespace gv::graphview
