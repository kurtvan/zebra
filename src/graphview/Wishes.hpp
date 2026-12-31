#pragma once

// What the hands ask to have changed, said plainly: which slider, and how far along. They never
// change a show themselves. Whoever has the show does (app/Graph3DEdits.hpp), and gives them the
// graph as it is by then (Hands::Renew). All goes by ids that last from frame to frame. Pure.

#include <string>
#include <variant>
#include <vector>

namespace gv::graphview {

struct NodeName {
    std::vector<std::string> path{}; //!< BlockLevel::path: the groups it's in, outermost first.
    std::string node{};              //!< Block::id.

    auto operator==(const NodeName&) const -> bool = default;
};

struct SliderName {
    NodeName node{};
    std::string row{};    //!< Row::id.
    bool isAmount{false}; //!< The amount under it, not the slider itself.

    auto operator==(const SliderName&) const -> bool = default;
};

/// Slide it there. There's one for every move of the hand, until EndDrag.
struct SlideWish {
    SliderName slider{};
    float share{0.0f}; //!< How far along its groove: 0 the low end, 1 the high end.
};

/// What was being changed bit by bit is let go of: it's all one change, and it's done.
struct EndDrag {
};

using Wish = std::variant<SlideWish, EndDrag>;

} // namespace gv::graphview
