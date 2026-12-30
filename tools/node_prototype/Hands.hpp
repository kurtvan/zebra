#pragma once

// What the mouse and trackpad do: move and turn nodes, slide sliders, and find a way round the
// levels.

#include "Places.hpp"

namespace gv::prototype {

/// The pointer, in points from the window's bottom left.
struct Pointer {
    float x{0.0f}, y{0.0f};
};

class Hands
{
public:
    Hands(Graph& graph, View& view);

    void SetWindow(float width, float height);

    void PressLeft(Pointer at, int clicks);
    void PressRight(Pointer at);
    void Move(Pointer to);
    void Release();
    /// Closer by `factor`, on the pointer.
    void Zoom(float factor);
    void Scroll(float across, float up);

    /// Turns every node on the level being worked in, a quarter at a time: 1 or -1.
    void TurnAll(int quarters);
    /// Back to the nodes' fronts, or if that's what shows, out of the group being worked in.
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
    auto SideShown() const -> Side
    {
        return m_side;
    }

private:
    enum class Holding
    {
        Nothing,
        Canvas,
        Node,
        Slider,
        NodeTurn,
        ViewTurn
    };

    auto SightAt(Pointer at) const -> Ray;
    auto Held() -> Node&;
    auto ClickTrail(Pointer at) -> bool;
    void TakeNode(const PlacedLevel& level, const Hit& hit, int clicks);
    void SlideTo(Pointer at);
    void HoldNode(Node& node, bool isHeld) const;
    void ShowSide(Side side);

    Graph& m_graph;
    View& m_view;
    float m_width{1.0f}, m_height{1.0f};
    Pointer m_pointer{}, m_pressedAt{};
    Holding m_holding{Holding::Nothing};
    Picked m_picked{}, m_held{};
    int m_row{-1};
    Side m_side{Side::Front}; //!< Of every node on the level it was turned on.
    int m_turnedLevel{0};
    Vec3 m_grabbedAt{}; //!< From the held node's middle to the hand, in its level's units.
};

} // namespace gv::prototype
