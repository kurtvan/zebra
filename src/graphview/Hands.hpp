#pragma once

// What the mouse and trackpad do: move and turn nodes, slide sliders, wire pins, and find a way
// round the levels.

#include "graphview/Places.hpp"
#include "graphview/WireInHand.hpp"

#include <optional>

namespace gv::graphview {

/// The pointer, in points from the window's bottom left.
struct Pointer {
    float x{0.0f}, y{0.0f};
};

class Hands
{
public:
    Hands(Graph& graph, View& view);

    /// In points. `pixel` is how many points wide the graph's pixels are, big or small.
    void SetWindow(float width, float height, float pixel = 1.0f);

    /// Has the graph changed for `fresh`, as it is now. The view, the turned nodes and the picked
    /// one stay as they were, found again by their ids. What's gone is let go of, and so is a
    /// slider, a node or a wire being dragged.
    void Renew(Graph fresh);
    /// Only looking: sliders, nodes and pins can't be dragged, which moves the view instead.
    void SetOnlyLooks(bool onlyLooks);

    void PressLeft(Pointer at, int clicks);
    void PressRight(Pointer at);
    void Move(Pointer to);
    /// The button's up: a wire in hand goes in the pin it's over.
    void LetGo();
    /// Closer by `factor`, on the pointer.
    void Zoom(float factor);
    void Scroll(float across, float up);

    /// Starts turning every node on the level being worked in by a quarter more: 1 or -1. A wire in
    /// hand stays in it, so it can go from a pin on one side to one on another.
    void TurnAll(int quarters);
    /// Holds them all at this many quarters, for a picture.
    void PoseTurn(float quarters);
    /// Drags a wire from a node's pin on `row` (-1: its own output) to a place, for a picture.
    void PoseWire(int node, int row, Pointer to);
    void UndoWiring();
    void RedoWiring();
    /// Puts a wire in hand back, or turns the nodes to their fronts, or if that's what shows, goes
    /// out of the group being worked in.
    void GoUp();
    /// All of the level being worked in.
    void ShowAll();
    void Open(int level);

    /// Puts what's held where the hand is, and moves the view on.
    void Step(float seconds);

    auto PickedNode() const -> Picked
    {
        return m_picked;
    }
    auto LevelHere() const -> int;
    /// The side every node shows, or is turning to.
    auto SideShown() const -> Side;
    auto WireHeld() const -> const std::optional<WireInHand>&
    {
        return m_wire;
    }

private:
    enum class Holding
    {
        Nothing,
        Canvas,
        Node,
        Slider,
        NodeTurn,
        Wire,
        ViewTurn
    };

    void Release();
    auto SightAt(Pointer at) const -> Ray;
    auto Held() -> Node&;
    void KeepViewOn(int level, const Graph& before, const Graph& after);
    auto ClickTrail(Pointer at) -> bool;
    void TakeNode(const PlacedLevel& level, const Hit& hit, int clicks);
    auto TakePin(const PlacedLevel& level, Pointer at) -> bool;
    auto PinUnder(const PlacedLevel& level, Pointer at) const -> std::optional<Pin>;
    auto HasPinsToSee(const SeenLevel& seen, const PlacedNode& placed) const -> bool;
    auto IsBehindNode(const SeenLevel& seen, const Pin& pin, Pointer at) const -> bool;
    auto InPoints(const PlacedLevel& level, Vec3 onLevel) const -> Pointer;
    void SlideHeld(Pointer at);
    void DragNode(Pointer to);
    void DragWire(Pointer to);
    void HoldNode(Node& node, float turn, bool isHeld) const;
    void HoldNodes();
    void StepTurn(float seconds);
    void TurnTo(float quarters);
    void FaceFront();

    Graph& m_graph;
    View& m_view;
    float m_width{1.0f}, m_height{1.0f}, m_pixel{1.0f};
    Pointer m_pointer{}, m_pressedAt{};
    bool m_onlyLooks{false};
    Holding m_holding{Holding::Nothing};
    Picked m_picked{}, m_held{};
    SliderPlace m_slider{};
    Vec3 m_grabbedAt{};       //!< From the held node's middle to the hand, in its level's units.
    float m_grabHeight{0.0f}; //!< How near the viewer the hand has it.

    // Turning every node, in quarters.
    int m_turnedLevel{0};
    float m_turned{0.0f}, m_turnGoal{0.0f};
    float m_turnSpeed{0.0f}; //!< A second.

    std::optional<WireInHand> m_wire{};
    WiringHistory m_history{};
};

} // namespace gv::graphview
