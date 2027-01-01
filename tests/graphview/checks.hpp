#pragma once

// Checks that a laid out node holds together: everything on it is inside its edges, and nothing
// lies over anything else.

#include "graphview/FaceWords.hpp"
#include "graphview/Wiring.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace gv::graphview {

inline auto Overlap(const Rect& a, const Rect& b) -> bool
{
    return a.left < b.right && b.left < a.right && a.bottom < b.top && b.bottom < a.top;
}

/// All that's on its front is inside its edges, on its picture or under it but not half on each,
/// and nothing runs into anything else. A slider's own words lie on it.
inline void CheckFace(const Graph& graph, const Node& node)
{
    std::vector<Rect> marks;
    std::vector<Rect> grooves;
    for (const FaceWords& words : WordsOn(graph, node))
        marks.push_back(CoverOf(words));
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.isHidden)
            continue;
        if (shown.setting >= 0)
            grooves.push_back(GrooveOf(node, row));
        if (shown.hasAmount)
            marks.push_back(AmountGrooveOf(node, row));
        if (shown.kind == Row::Kind::Checkbox)
            marks.push_back(TickBoxOf(node, row));
        if (shown.kind == Row::Kind::Colour)
            marks.push_back(SwatchOf(node, row));
    }

    if (HasSlidersButton(node))
    {
        const Rect button = SlidersButtonBox(node);
        for (const Rect& part : SlidersButtonShape(node)) // it's where a press on it is
        {
            CHECK((part.left > button.left && part.right < button.right));
            CHECK((part.bottom > button.bottom && part.top < button.top));
        }
        marks.push_back(Grown(button, -0.5f)); // it reaches up to the edge
    }

    const float faceEnd = FaceOf(node).bottom;
    for (const std::vector<Rect>& things : {marks, grooves})
    {
        for (std::size_t i = 0; i < things.size(); ++i)
        {
            INFO(node.title << ", thing " << i << " at " << things[i].top);
            CHECK(things[i].left > -node.half.x);
            CHECK(things[i].right < node.half.x);
            CHECK(things[i].top < node.half.y);
            CHECK(things[i].bottom > -node.half.y);
            CHECK((things[i].bottom > faceEnd || things[i].top < faceEnd));
            for (std::size_t j = 0; j < i; ++j)
                CHECK_FALSE(Overlap(things[i], things[j]));
        }
    }
}

/// Each on the middle of a side, inside its edges, and clear of the others there. It's only further
/// out if it wouldn't be clear of another otherwise.
inline void CheckPins(const Level& level, int place)
{
    const Node& node = level.nodes[static_cast<std::size_t>(place)];
    std::vector<Vec3> pins;
    for (const Pin& pin : PinsOf(level, place))
        pins.push_back(pin.isInput ? InputPin(node, pin.row) : OutputPin(node, pin.row));

    for (std::size_t i = 0; i < pins.size(); ++i)
    {
        INFO(node.title << ", pin " << i);
        const float out = std::abs(pins[i].x) - kPinHalf - node.half.x;
        const bool isCrowded = std::ranges::count_if(pins, [&](const Vec3& other) {
                                   const bool isSameSide = other.x * pins[i].x > 0.0f;
                                   return isSameSide && std::abs(other.y - pins[i].y) < 14.0f;
                               }) > 1; // itself is one
        CHECK(out > -0.01f);
        CHECK((out < 0.01f || isCrowded));
        CHECK(pins[i].z == 0.0f);
        CHECK(std::abs(pins[i].y) + kPinHalf < node.half.y);
        for (std::size_t j = 0; j < i; ++j)
            CHECK((pins[i].x != pins[j].x || std::abs(pins[i].y - pins[j].y) > 2.0f * kPinHalf));
    }
}

} // namespace gv::graphview
