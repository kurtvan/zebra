#pragma once

// Where each thing sits on a node, from its middle: its title, screen, rows, sliders and pins.
// Drawing and clicking both go by it, so they agree. Pure.

#include "graphview/Graph.hpp"

#include <optional>

namespace gv::graphview {

/// How wide a group's edge is, from the front: what's left of the front once it's open.
inline constexpr float kGroupRim = 28.0f;

struct Rect {
    float left{0.0f}, bottom{0.0f}, right{0.0f}, top{0.0f};

    auto operator==(const Rect&) const -> bool = default;
};

// Sizes on a face, from its edges and from a row's top.
inline constexpr float kFaceMargin = 9.0f;
inline constexpr float kTitleTall = 24.0f;
inline constexpr float kWordsTall = 17.0f; //!< A row of only words.
inline constexpr float kSliderTall = 19.0f;
inline constexpr float kAmountTall = 14.0f; //!< More, for the amount under it.
inline constexpr float kNoteLine = 15.0f;   //!< From one line of a note to the next.
inline constexpr float kControlTop = 3.0f;  //!< Down to the control that the app draws there.
inline constexpr float kTitlePin = 12.0f;   //!< Down to the node's own output...
inline constexpr float kRowPin = 8.0f;      //!< ...and from a row's top to that row's pin.
/// A row's words stand on a line this far below its top.
inline constexpr float kRowLine = 12.5f;
/// How far above a node's face the things on it lie, so they aren't lost in it.
inline constexpr float kAboveFace = 0.7f;

/// Whether a row is one of its node's inputs or outputs, and not a setting.
auto IsPort(const Row& row) -> bool;
/// Half of a node's width with a picture of this `shape` on it, if it's `half` without one: less
/// for a tall picture.
auto HalfWidthFor(float shape, float half) -> float;
/// Gives every row its place, and the node the height that takes. Its top stays where it is.
void LayOutRows(Node& node);

/// `box` with this much more on every side.
auto Grown(const Rect& box, float by) -> Rect;

/// The solid part of a node's front: all of its picture. What has no room there hangs under it.
auto FaceOf(const Node& node) -> Rect;
/// What's left of it under its rows.
auto FreeOnFace(const Node& node) -> Rect;
/// The line that joins what hangs under the face to it, as `wide` as it's told. Nullopt: nothing.
auto LineUnderFace(const Node& node, float wide) -> std::optional<Rect>;

auto TitleAt(const Node& node) -> Vec3;
/// Where the title has to end.
auto TitleRight(const Node& node) -> float;
/// Whether a node has the mark that folds it up. A group's edge is no node of the show's.
auto HasCollapseMark(const Node& node) -> bool;
/// Where a click folds the node up or opens it: the mark right of its title, and some round it.
auto CollapseMarkBox(const Node& node) -> Rect;
/// Whether a node has the button that hides its sliders and the rest that's set on it.
auto HasSlidersButton(const Node& node) -> bool;
/// Where a click presses it: left of the collapse mark.
auto SlidersButtonBox(const Node& node) -> Rect;
auto RowTop(const Node& node, int row) -> float;
/// Where the app draws the control of a row that has one. A colour's is only its swatch.
auto ControlBoxOf(const Node& node, int row) -> Rect;
/// Whether the point is on one of those.
auto IsOnControl(const Node& node, Vec3 point) -> bool;
/// The box a checkbox is ticked in.
auto TickBoxOf(const Node& node, int row) -> Rect;
/// Where a colour shows, at the right of its row.
auto SwatchOf(const Node& node, int row) -> Rect;
/// Whether the app's control is there in place of the whole row, its name too.
auto IsAllControl(const Row& row) -> bool;
/// What a row's slider fills up to its value: as tall as its words, and nearly as wide as the node.
auto GrooveOf(const Node& node, int row) -> Rect;
/// The same for the amount under it, a smaller one between its name and its number.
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

/// The row under a point on the face that a click opens: a heading, or a colour. -1: none.
auto HeadingUnder(const Node& node, Vec3 point) -> int;

/// Whether a row has a slider, and it's the hand's to slide.
auto CanSlide(const Row& row) -> bool;
/// The slider under a point on the face, of those that can be slid.
auto SliderUnder(const Node& node, Vec3 point) -> SliderPlace;
/// How far along its groove a value is, 0..1, by powers of ten if it runs on those.
auto ShareOf(const Setting& setting, float value) -> float;

} // namespace gv::graphview
