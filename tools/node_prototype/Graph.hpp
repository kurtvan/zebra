#pragma once

// The prototype's made-up graph: a landscape scene with a group in it, and a group in that. Pure.

#include "Space.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::prototype {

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

    // Previews: the real thing, small (Screens.hpp).
    Noise,
    Contours,
    Picture,

    // Displays: a drawing of what the node is doing (Displays.hpp).
    Scope,
    Band,
    Octaves,
    Contrast,
    Lfo,
    Light
};

/// One number a slider sets. The same one can show on two nodes: a group's face, and the node
/// inside that passes it on.
struct Setting {
    std::string name;
    float low{0.0f}, high{1.0f};
    float value{0.0f};    //!< Where the slider is.
    float amount{1.0f};   //!< How much of the slider's range its wire moves it over, -1..1.
    float now{0.0f};      //!< The value after its wire (MoveSettings).
    bool isMoved{false};  //!< A number reaches it through a wire.
    bool isOnBeat{false}; //!< And that number is the band's.
    int decimals{2};
};

/// A line on a node's face: an input, a slider, or a slider with an input.
struct Row {
    std::string name;
    int setting{-1}; //!< Graph::settings. -1: only a name.
    std::optional<Carries> input{};
    std::optional<Carries> output{};
    bool hasAmount{false}; //!< A Number wire moves its slider: there's an amount under it.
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
    Lfo,
    Band
};

inline constexpr float kHalfThickness = 46.0f;
inline constexpr float kHalfWidth = 120.0f;

struct Node {
    std::string title;
    Vec3 centre{};
    Vec3 half{kHalfWidth, 60.0f, kHalfThickness};
    Screen screen{Screen::None};
    std::vector<Row> rows{};
    std::optional<Carries> output{}; //!< One on the right side, at the title.
    int inside{-1};                  //!< A group: Graph::levels it opens on. -1: an ordinary node.
    int showsInside{-1}; //!< A group: the node inside whose screen it shows. -1: its own.
    Gives gives{Gives::Nothing};

    // How it stands just now.
    float turn{0.0f}, tip{0.0f}; //!< Radians: turned with all the others, or by hand.
    float lift{0.0f};            //!< 1: picked up.

    auto IsGroup() const -> bool
    {
        return inside >= 0;
    }
};

/// From a node's output to a row's input.
struct Wire {
    int from{0};
    int fromRow{-1}; //!< -1: the node's own output.
    int to{0};
    int toRow{0};

    auto operator==(const Wire&) const -> bool = default;
};

/// The nodes seen together: the scene, or the inside of a group.
struct Level {
    std::string name;
    int parent{-1};     //!< The level its group is on. -1: the scene.
    int parentNode{-1}; //!< The group.
    std::vector<Node> nodes{};
    std::vector<Wire> wires{};
};

struct Graph {
    std::vector<Level> levels{};
    std::vector<Setting> settings{};
    double seconds{0.0};  //!< When its settings were last moved.
    double lfoTurns{0.0}; //!< How many times the LFO has gone round by then.
};

/// Places in Graph::settings. The landscape reads the first ones. Groups have sliders of their own,
/// which they pass on inside.
enum SettingPlace
{
    kSpeed,
    kHeight,
    kHaze,
    kNoiseScale,
    kOctaves,
    kContrast,
    kSunTurn,
    kSunTilt,
    kCameraHeight,
    kLfoRate,
    kBandLevel,
    kGroupSpeed,
    kGroupHeight,
    kGroupHaze,
    kGroupTilt,
    kSettingCount
};

/// The inside of every group is this big, in its own units, drawn small enough to fit on the
/// group's face.
inline constexpr float kInsideWidth = 1792.0f;
inline constexpr float kInsideHeight = 1120.0f;

auto MakeLandscapeGraph() -> Graph;

/// Adds `count` plain wired nodes under the scene's own, to measure a big graph.
void AddExtraNodes(Graph& graph, int count);

} // namespace gv::prototype
