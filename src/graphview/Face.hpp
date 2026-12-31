#pragma once

// Where each thing sits on a node, from its middle: its title, screen, rows, sliders and pins.
// Drawing and clicking both go by it, so they agree. Pure.

#include "graphview/Graph.hpp"

namespace gv::graphview {

/// How wide a group's edge is, from the front: what's left of the front once it's open.
inline constexpr float kGroupRim = 28.0f;

struct Rect {
    float left{0.0f}, bottom{0.0f}, right{0.0f}, top{0.0f};

    auto operator==(const Rect&) const -> bool = default;
};

/// Gives every row its place, and the node the height that takes. Its top stays where it is.
void LayOutRows(Node& node);
void LayOutRowsAsToday(Node& node);

auto TitleAt(const Node& node) -> Vec3;
/// Where the title has to end.
auto TitleRight(const Node& node) -> float;
/// Whether a node has the mark that folds it up. A group's edge is no node of the show's.
auto HasCollapseMark(const Node& node) -> bool;
/// Where a click folds the node up or opens it: the mark right of its title, and some round it.
auto CollapseMarkBox(const Node& node) -> Rect;
auto ScreenOf(const Node& node) -> Rect;
auto RowTop(const Node& node, int row) -> float;
/// Where the app draws the control of a row that has one.
auto ControlBoxOf(const Node& node, int row) -> Rect;
/// The box a checkbox is ticked in.
auto TickBoxOf(const Node& node, int row) -> Rect;
/// A row's words stand on a line this far below its top, and a note's lines are this far apart.
inline constexpr float kRowLine = 17.0f;
/// How far above a node's face the things on it lie, so they aren't lost in it.
inline constexpr float kAboveFace = 0.7f;
inline constexpr float kNoteLine = 17.0f;
/// The groove a row's knob slides in: left and right ends, and its height.
auto GrooveOf(const Node& node, int row) -> Rect;
/// The same for the amount under it, on one line with its name and number.
auto AmountGrooveOf(const Node& node, int row) -> Rect;

/// Pins stand on the middle of a side, halfway through the node's depth, so all of one shows from
/// the front and the back too.
inline constexpr float kPinHalf = 6.0f;

/// A pin's middle, on the left (inputs) or right (outputs) side. Row -1: the node's own output.
auto InputPin(const Node& node, int row) -> Vec3;
auto OutputPin(const Node& node, int row) -> Vec3;

/// A slider on a node. Row -1: none.
struct SliderPlace {
    int row{-1};
    bool isAmount{false};

    auto operator==(const SliderPlace&) const -> bool = default;
};

/// The heading's row under a point on the face. -1: none.
auto HeadingUnder(const Node& node, Vec3 point) -> int;

/// Whether a row has a slider, and it's the hand's to slide.
auto CanSlide(const Row& row) -> bool;
/// The slider under a point on the face, of those that can be slid.
auto SliderUnder(const Node& node, Vec3 point) -> SliderPlace;
/// How far along its groove a value is, 0..1, by powers of ten if it runs on those.
auto ShareOf(const Setting& setting, float value) -> float;

} // namespace gv::graphview
