#pragma once

// What the hands ask to have changed, said plainly: which slider, pins or node. They never
// change a show themselves. Whoever has the show does (app/Graph3DEdits.hpp), and gives them the
// graph as it is by then (Hands::Renew). All goes by ids that last from frame to frame. Pure.

#include <optional>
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

struct PinName {
    NodeName node{};   //!< With kInputsNode or kOutputsNode: the group's own, from the inside.
    std::string pin{}; //!< BlockPin::id.
    bool isInput{false};

    auto operator==(const PinName&) const -> bool = default;
};

/// Slide it there. There's one for every move of the hand, until EndDrag.
struct SlideWish {
    SliderName slider{};
    float share{0.0f}; //!< How far along its groove: 0 the low end, 1 the high end.
};

/// What was being changed bit by bit is let go of: it's all one change, and it's done.
struct EndDrag {
};

/// Wire these two, in the order they were dragged: either can be the input, and nobody has looked
/// yet whether they go together.
struct ConnectWish {
    PinName from{}, to{};
};

/// Take the wire out of the input `was`, and put it in `to`. Nullopt: in nothing.
struct RewireWish {
    PinName was{};
    std::optional<PinName> to{};
};

/// Move these this far, in the show's own units (Block::x and y), whole ones. There's one for a
/// whole drag, when they're let go. They're all on one level.
struct MoveWish {
    std::vector<NodeName> nodes{};
    float across{0.0f}, down{0.0f};
};

/// Open the heading on `row` (Row::id) of a node, or close it.
struct FoldWish {
    NodeName node{};
    std::string row{};
    bool onlyOpens{false}; //!< A wire was dropped on it: an open one stays open.
};

/// What's done with all that's picked, as one step.
enum class PickedAct
{
    Delete, //!< Nodes go with their wires.
    Duplicate,
    Group,
    Ungroup,
    Arrange,
    Collapse, //!< This and the three below are a node menu's.
    Expand,
    ShowPreview,
    HidePreview,
    TurnEnds //!< Shows the pins at the wires' ends. Never asked for: Hands does it.
};

/// Do that with these: nodes, or wires, by the inputs they go into. They're all on one level.
struct PickedWish {
    PickedAct act{PickedAct::Delete};
    std::vector<NodeName> nodes{}; //!< With kInputsNode or kOutputsNode: a group's own pins.
    std::vector<PinName> wires{};
};

/// Fold a node up to its title and its wired pins, or open it again.
struct CollapseWish {
    NodeName node{};
};

using Wish = std::variant<SlideWish,
                          EndDrag,
                          ConnectWish,
                          RewireWish,
                          MoveWish,
                          PickedWish,
                          FoldWish,
                          CollapseWish>;

} // namespace gv::graphview
