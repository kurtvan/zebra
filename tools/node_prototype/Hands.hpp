#pragma once

// What the mouse and trackpad do: move and turn nodes, slide sliders, and find a way round the levels.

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

    /// Out of the group being worked in.
    void GoUp();
    /// All of the level being worked in.
    void ShowAll();
    void Open(int level);

    /// Springs, lifts and the view's own movement.
    void Step(float seconds);

    auto PickedNode() const -> Picked
    {
        return m_picked;
    }
    auto LevelHere() const -> int;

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
    void SlideTo(Pointer at);
    void SettleNode(Node& node, bool isHeld, float seconds) const;

    Graph& m_graph;
    View& m_view;
    float m_width{1.0f}, m_height{1.0f};
    Pointer m_pointer{}, m_pressedAt{};
    Holding m_holding{Holding::Nothing};
    Picked m_picked{}, m_held{};
    int m_row{-1};
    Vec3 m_grabbedAt{}; //!< From the held node's middle to the hand, in its level's units.
};

} // namespace gv::prototype
