#pragma once

// The graph as it's drawn and handled: levels of nodes with rows, sliders, pins and wires. It knows
// nothing of Zebra's own graph (model/Graph.hpp). Pure.

#include "graphview/Space.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::graphview {

/// What a wire carries, which gives it its colour.
enum class Carries
{
    Picture,
    Number,
    Audio,
    Object,
    Field
};

/// What's on the small screen on a node's face.
enum class Screen
{
    None,

    // The real thing, small: Node::picture says whose.
    Picture,

    // Displays (Displays.hpp): a drawing of what a node without a picture is doing.
    Scope, //!< How loud the sound has been: Node::samples.
    Band,  //!< The same, as bars.
    Lfo,   //!< The number's last few seconds: Node::samples.
    Light  //!< Drawn from its first two sliders: turn, tilt.
};

/// One number a slider sets. The same one can show on two nodes: a group's face, and the node
/// inside that passes it on.
struct Setting {
    float low{0.0f}, high{1.0f};
    float smallest{0.0f}; //!< Above 0: it runs on powers of ten, from here up (BlockSetting).
    float value{0.0f};    //!< Where the slider is.
    float amount{1.0f};   //!< How much of the slider's range its wire moves it over, -1..1.
    float now{0.0f};      //!< The value after its wire (MoveSettings).
    bool isMoved{false};  //!< A number reaches it through a wire.
    bool isOnBeat{false}; //!< And that number is the band's.
    bool isWhole{false};  //!< Whole numbers only.
    std::string number{}; //!< `value` as it's written: "0.20 s".
};

/// A line on a node's face: an input, a slider, a slider with an input, words.
struct Row {
    enum class Kind
    {
        Plain, //!< Its name, and its slider or its value.
        Checkbox,
        Heading, //!< Over settings that fold away.
        Colour,  //!< Its name and a swatch of `colour`. It opens as a heading does.
        Note,    //!< `lines`.
        Warning  //!< The same, but something is wrong.
    };

    std::string name;
    int setting{-1}; //!< Graph::settings. -1: it has no slider.
    std::optional<Carries> input{};
    std::optional<Carries> output{};
    bool hasAmount{false}; //!< A Number wire moves its slider: there's an amount under it.
    bool isWired{false};   //!< Something is plugged in.
    bool isFollowing{false}; //!< A wire's number stands in for its slider's: it can't be slid.
    Kind kind{Kind::Plain};
    std::string id{};                 //!< Its pin's, or without one its own: BlockRow's.
    std::string value{};              //!< Written at its right, if it has no slider: an option.
    bool isOn{false};                 //!< Checkbox: ticked. Heading and Colour: open.
    bool isBesideLast{false};         //!< On one line with the row before it.
    std::vector<std::string> lines{}; //!< Note and Warning: the words, broken so they fit.
    Vec3 colour{};                    //!< Colour: what its swatch shows.
    bool isPartOfColour{false};       //!< The Colour before it is open, or this has a wire.
    /// Above 0: the app draws a control here, this tall. The rest of the row stands in for it.
    float controlHeight{0.0f};
    bool isControlDrawn{false}; //!< In this frame, so nothing stands in for it.
    /// While the node is selected but too small to use, the app draws this control beside it.
    bool staysInReach{false};

    /// A press now would be for its slider, the amount under it, or its heading, or one of them is
    /// in the hand. It has a frame then.
    bool isLit{false}, isAmountLit{false};

    // Where it is on its node (LayOutRows).
    bool isHidden{false};          //!< It waits behind kMoreRow. All that shows is a port's pin.
    float top{0.0f};               //!< How far below the node's own top.
    float pinOut{0.0f};            //!< Its pin stands this far out from the node's side.
    float left{0.0f}, right{0.0f}; //!< Where its words start and end, from the node's middle.
};

/// Which side of a node faces the viewer. Each is a quarter turn on from the one before.
enum class Side
{
    Front,
    Inputs, //!< Its left side.
    Back,
    Outputs //!< Its right side.
};

/// What a node gives out as a number, 0..1 (Signals.hpp).
enum class Gives
{
    Nothing,
    Lfo, //!< Its first slider is its rate. All of a graph's go together.
    Band //!< Its first slider is its level.
};

inline constexpr float kHalfThickness = 46.0f;
inline constexpr float kHalfWidth = 120.0f;

struct Node {
    std::string title;
    Vec3 centre{};
    Vec3 half{kHalfWidth, 60.0f, kHalfThickness};
    Screen screen{Screen::None};
    float screenShape{0.0f}; //!< Width over height. 0: as wide as the node, and a display's height.
    std::string picture{};   //!< Screen::Picture: which one, in ScreenPictures.
    /// What a display plots: heights 0..1, a sixtieth of a second apart, the newest last. Empty:
    /// nothing has been recorded.
    std::vector<float> samples{};
    std::vector<Row> rows{};
    std::optional<Carries> output{}; //!< One on the right side, at the title.
    int inside{-1};                  //!< A group: Graph::levels it opens on. -1: an ordinary node.
    int showsInside{-1}; //!< A group: the node inside whose screen it shows. -1: its own.
    Gives gives{Gives::Nothing};
    std::string id{};         //!< Block::id.
    std::string outputId{};   //!< `output`'s pin.
    std::string outputName{}; //!< What's written beside `output` when that side shows.
    bool isCollapsed{false};  //!< Only its title shows, and the pins with a wire.
    std::string panel{};      //!< The control the app shows beside it, by its id. Empty: none.

    // How it stands just now.
    float turn{0.0f}, tip{0.0f}; //!< Radians: turned with all the others, or by hand.
    float lift{0.0f};            //!< 1: picked up.

    // How much of it there is (LayOutRows).
    bool showsMore{false}; //!< What waits behind kMoreRow hangs under its face.
    bool hidesSliders{false}; //!< Only its title, picture, pins and what's wrong show.
    float faceTall{0.0f};  //!< The face's height. The rest is what hangs under it.
    float rowsTall{0.0f};  //!< How far down the face its rows reach.

    auto IsGroup() const -> bool
    {
        return inside >= 0;
    }
};

/// What FoldWish::row says for the button that hides a block's sliders, or shows them again.
inline constexpr const char* kSlidersRow = "fold:its sliders";

/// Row::id of the heading that rows wait behind if there's no room for them on a node's picture:
/// "+ 9 more". It opens as the headings over settings do.
inline constexpr const char* kMoreRow = "fold:more";

// The ids of the two nodes that stand for the edge of a group's inside: one gives what comes in,
// the other takes what goes out. No node in a show can have these.
inline constexpr const char* kInputsNode = "<inputs>";
inline constexpr const char* kOutputsNode = "<outputs>";

inline auto IsGroupEdge(const Node& node) -> bool
{
    return node.id == kInputsNode || node.id == kOutputsNode;
}

/// From a node's output to a row's input.
struct Wire {
    int from{0};
    int fromRow{-1}; //!< -1: the node's own output.
    int to{0};
    int toRow{0};
    bool isBroken{false}; //!< Into a setting its node no longer has.

    auto operator==(const Wire&) const -> bool = default;
};

/// The inside of a group is at least this big, in its own units. It's drawn small enough to fit on
/// the group's face.
inline constexpr float kLeastInsideWidth = 1792.0f;
inline constexpr float kLeastInsideHeight = 1120.0f;

/// The nodes seen together: the scene, or the inside of a group.
struct Level {
    std::string name;
    int parent{-1};     //!< The level its group is on. -1: the scene.
    int parentNode{-1}; //!< The group.
    /// How much of it a group shows, and round where. Not the scene's: that has no edge.
    Vec3 middle{};
    float width{kLeastInsideWidth}, height{kLeastInsideHeight};
    std::vector<Node> nodes{};
    std::vector<Wire> wires{};
};

struct Graph {
    std::vector<Level> levels{};
    std::vector<Setting> settings{};
    double seconds{0.0};  //!< When its settings were last moved.
    double lfoTurns{0.0}; //!< How many times the LFO has gone round by then.
};

} // namespace gv::graphview
