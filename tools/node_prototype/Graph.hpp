#pragma once

// The prototype's made-up graph: a landscape scene with a group in it, and a group in that. Where each
// thing sits on a node's face is worked out here too, so drawing and clicking agree. Pure.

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

/// The small live picture on a node's face.
enum class Screen
{
    None,
    Waveform,
    Bars,
    Noise,
    Octaves,
    Sine,
    Sun,
    Contours,
    Picture
};

/// One number a slider sets. The same one can show on several nodes: a group's face and the node inside.
struct Setting {
    std::string name;
    float low{0.0f}, high{1.0f};
    float value{0.0f}; //!< Where the slider is.
    float swing{0.0f}; //!< How far its wire moves it.
    float now{0.0f};   //!< The value after its wire (MoveSettings).
    int decimals{2};
};

/// A line on a node's face: an input, a slider, or a slider with an input.
struct Row {
    std::string name;
    int setting{-1}; //!< Graph::settings. -1: only a name.
    std::optional<Carries> input{};
    std::optional<Carries> output{};
};

struct Node {
    std::string title;
    Vec3 centre{};
    Vec3 half{120.0f, 60.0f, 46.0f};
    Screen screen{Screen::None};
    std::vector<Row> rows{};
    std::optional<Carries> output{}; //!< One on the right side, at the title.
    int inside{-1};                  //!< A group: Graph::levels it opens on. -1: an ordinary node.

    // How it's held just now.
    float turn{0.0f}, tip{0.0f}; //!< Radians, while it's being turned to look at its sides.
    float lift{0.0f};            //!< 0..1: picked up.
    float turnSpeed{0.0f}, tipSpeed{0.0f}; //!< Springing back, once let go.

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
};

/// The settings the landscape reads, by their place in Graph::settings.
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
    kSettingCount
};

/// The inside of every group is this big, in its own units, drawn small enough to fit on the group's face.
inline constexpr float kInsideWidth = 1792.0f;
inline constexpr float kInsideHeight = 1120.0f;

auto MakeLandscapeGraph() -> Graph;

/// Adds `count` plain wired nodes under the scene's own, to measure a big graph.
void AddExtraNodes(Graph& graph, int count);

/// The beat (0..1, falling after each hit) and the LFO (0..1) at `seconds`.
auto BeatAt(double seconds) -> float;
auto LfoAt(const Graph& graph, double seconds) -> float;

/// Works out each setting's `now` from its slider and its wire.
void MoveSettings(Graph& graph, double seconds);

/// How wide a group's edge is, from the front: what's left of the front once it's open.
inline constexpr float kGroupRim = 28.0f;

struct Rect {
    float left{0.0f}, bottom{0.0f}, right{0.0f}, top{0.0f};
};

/// Places on a node's face, from its centre, up being above 0.
auto TitleAt(const Node& node) -> Vec3;
auto ScreenOf(const Node& node) -> Rect;
auto RowTop(const Node& node, int row) -> float;
/// The groove a row's knob slides in: left and right ends, and its height.
auto GrooveOf(const Node& node, int row) -> Rect;

/// A pin's middle, on the left (inputs) or right (outputs) side. Row -1: the node's own output.
auto InputPin(const Node& node, int row) -> Vec3;
auto OutputPin(const Node& node, int row) -> Vec3;

/// The slider row under a point on the face, or -1.
auto SliderUnder(const Node& node, Vec3 point) -> int;
/// The value the slider has with its knob at `x`.
auto ValueAt(const Node& node, int row, const Setting& setting, float x) -> float;
/// How far along its groove a value is, 0..1.
auto ShareOf(const Setting& setting, float value) -> float;

auto WireCarries(const Level& level, const Wire& wire) -> Carries;

} // namespace gv::prototype
