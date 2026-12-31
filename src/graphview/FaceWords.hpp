#pragma once

// Everything written on a node's front, and where: its title, and its rows' names, values and
// notes, cut short where they don't fit. draw/NodeText.cpp only writes it. Pure.

#include "graphview/Face.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::graphview {

inline constexpr float kTitleSize = 16.0f;
inline constexpr float kSmallestTitle = 13.0f; //!< A long one's.
inline constexpr float kRowSize = 14.0f;
inline constexpr float kNoteSize = 12.0f;
inline constexpr float kAmountSize = 11.0f;
/// One dot of the letters on rows. Lines are made of the same.
inline constexpr float kDot = kRowSize / 13.0f;

struct FaceWords {
    std::string text;
    float left{0.0f}, line{0.0f}; //!< Where they start, and the line they stand on.
    float size{kRowSize};
    bool isWarning{false}; //!< Dark, on a white strip.
    /// Up to here they lie on what a slider has filled, and are dark there.
    float darkUntil{-1e9f};
};

/// A slider's shape. `filled` and `line` (and `reach`) are one white piece, with one dark edge
/// round it all: as tall as its words up to its value, and from there a thin line.
struct SliderShape {
    Rect filled{}, line{};
    std::optional<Rect> reach{}; //!< A thicker stretch of the line: where its wire can move it.
    std::optional<Rect> now{};   //!< A mark over the rest: where its wire has it.
    std::optional<Rect> knob{};  //!< An amount's, which is filled from its middle.
};

auto SliderShapeOf(const Graph& graph, const Node& node, int row) -> SliderShape;
/// The amount under it.
auto AmountShapeOf(const Graph& graph, const Node& node, int row) -> SliderShape;

/// From the node's middle.
auto WordsOn(const Graph& graph, const Node& node) -> std::vector<FaceWords>;
/// Only its title: for a node too small to read more on.
auto TitleOn(const Node& node) -> FaceWords;
/// Its title in a room this wide: written smaller if it's long, and only then cut short.
auto FitTitle(const Node& node, float room) -> FaceWords;

/// The button that hides them: three small sliders, or while they're hidden, only their lines.
auto SlidersButtonShape(const Node& node) -> std::vector<Rect>;

/// Round all of what a press on a slider, or its amount, is for: so too on a heading.
auto FrameOf(const Node& node, int row, bool isAmount) -> Rect;

/// What words cover, with a little room round them.
auto CoverOf(const FaceWords& words) -> Rect;

} // namespace gv::graphview
