#pragma once

// A scene as the 3D node graph draws it: blocks with rows, pins and wires, on levels (the scene,
// and the inside of each group). Plain values: nothing here knows about shows, OpenGL or Dear
// ImGui. app/ReadSceneBlocks.hpp makes it from a real scene.

#include "graphview/Graph.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gv::graphview {

/// Where a wire plugs in, on its row.
struct BlockPin {
    std::string id; //!< Unique on its block, and the same from frame to frame.
    Carries carries{Carries::Picture};
    int wires{0}; //!< How many wires on its block's level end here.
};

/// What a slider, a choice or a checkbox sets.
struct BlockSetting {
    double value{0.0}; //!< As it's set. A choice: the option's index. A checkbox: 0 or 1.
    double low{0.0};
    double high{1.0};
    bool isWhole{false};       //!< Whole numbers only.
    bool isLogarithmic{false}; //!< Its slider runs on powers of ten.
    double smallest{0.0};      //!< Those start here, and mirrored below 0 where `low` is below it.
    std::string text;          //!< `value` as today's slider shows it: "attack 0.20 s".
    std::string number; //!< The same without the name: "0.20 s". Or the option, "on" or "off".
    std::vector<std::string> options; //!< A choice's.

    // While a wire moves it.
    std::optional<double> now; //!< The value this frame. Nullopt: no wire, or it carries nothing.
    std::string nowNumber;     //!< `now` as `number` has it.
    /// How far the wire moves it, -1..1. Nullopt where the wire's number is used as it is, and in a
    /// group whose own slider passes the setting on (that one has the amount).
    std::optional<float> amount;
};

/// A line on a block, top to bottom.
struct BlockRow {
    enum class Kind
    {
        Output,
        Input,
        Slider,
        Choice,
        Checkbox,
        Colour,  //!< A name and a swatch. It opens as a heading does, to what it's made of.
        Text,    //!< Only `text`: a note, or what's there that has no kind of its own yet.
        Heading, //!< Over settings that fold away.
        Panel    //!< No line on it: a control that's shown beside the block. Only its `id`.
    };
    Kind kind{Kind::Text};
    std::string id;           //!< Unique on its block, and the same from frame to frame.
    std::string name;         //!< Empty: it has none.
    std::string text;         //!< Text: the line. Heading: how much under it is changed, if any.
    bool isWarning{false};    //!< Text: something is wrong.
    bool isBesideLast{false}; //!< On the row before it.
    bool isOpen{false};       //!< Heading and Colour: what's under it shows.
    std::optional<Vec3> colour; //!< Colour: as it is now, also while a wire moves it.
    bool isPartOfColour{false}; //!< Slider: one that the Colour row before it opens to.
    std::optional<BlockPin> pin;
    std::optional<BlockSetting> setting; //!< Slider, Choice and Checkbox.
    float controlHeight{0.0f}; //!< Above 0: the app draws a control here (Row::controlHeight).
    bool staysInReach{false};  //!< Row::staysInReach.
};

/// A node.
struct Block {
    std::string id; //!< The node's own: unique on its level.
    std::string title;
    std::string type;        //!< The node type's name in show files: "lumaGate".
    float x{0.0f}, y{0.0f};  //!< Its top left on its level. `y` grows downwards.
    bool isCollapsed{false}; //!< Shown as its title only. Its rows are all here still.
    int inside{-1};          //!< A group: its level in SceneBlocks::levels. -1: not a group.
    bool showsMore{false};   //!< Node::showsMore.
    bool hidesSliders{false}; //!< Node::hidesSliders.
    std::vector<BlockRow> rows;
    Screen screen{Screen::None};
    float screenShape{0.0f};     //!< Node::screenShape.
    std::string picture{};       //!< Node::picture: the id of the node whose picture it is.
    std::vector<float> samples{}; //!< Node::samples.
    float width{0.0f};           //!< In the graph's units (Graph.hpp). 0: a node's usual one.
};

/// One end of a wire.
struct BlockWireEnd {
    std::string block; //!< Empty: the edge of the level, where the group round it has this pin.
    std::string pin;

    auto operator==(const BlockWireEnd&) const -> bool = default;
};

/// From an output to an input. Its two ends tell it from every other wire on its level.
struct BlockWire {
    BlockWireEnd from;
    BlockWireEnd to;
    Carries carries{Carries::Picture};
    bool isBroken{false}; //!< Into a setting its node no longer has.

    auto operator==(const BlockWire&) const -> bool = default;
};

/// The blocks seen together: the scene, or the inside of a group.
struct BlockLevel {
    std::vector<std::string> path; //!< The groups it's in, outermost first. Empty: the scene.
    std::string name;
    int parent{-1}; //!< The level its group is on. -1: the scene.
    std::vector<Block> blocks;
    std::vector<BlockWire> wires; //!< Each end is a pin that's there.
};

struct SceneBlocks {
    /// The scene first, and each group's level after the one the group is on.
    std::vector<BlockLevel> levels;
};

/// The block called `id` on `level`, or null.
auto FindBlock(const BlockLevel& level, std::string_view id) -> const Block*;
/// The row of `block` called `id`, or null.
auto FindRow(const Block& block, std::string_view id) -> const BlockRow*;
/// The pin `end` is at, or null: it isn't there, or it's on the edge of the level.
auto FindPin(BlockLevel& level, const BlockWireEnd& end) -> BlockPin*;

} // namespace gv::graphview
