#pragma once

// The 3D graph (src/graphview/) with no window, for its tests: a view and hands on the node
// prototype's demo graph.

#include "DemoGraph.hpp"

#include "graphview/Hands.hpp"
#include "graphview/Signals.hpp"

#include <vector>

namespace gv::graphview {

using namespace prototype;

inline constexpr float kWindowWide = 1440.0f;
inline constexpr float kWindowTall = 900.0f;

// Places of the scene's nodes, and of those inside Landscape and Sun.
inline constexpr int kAudioNode = 0;
inline constexpr int kBandNode = 1;
inline constexpr int kNoiseNode = 2;
inline constexpr int kOctavesNode = 3;
inline constexpr int kLandscapeNode = 4;
inline constexpr int kContrastNode = 5;
inline constexpr int kLfoNode = 1;
inline constexpr int kLightNode = 2;

struct Desk {
    Graph graph{MakeLandscapeGraph()};
    View view{};
    Hands hands{graph, view};
    double seconds{0.0};

    explicit Desk(int level = 0)
    {
        hands.SetWindow(kWindowWide, kWindowTall);
        view.Jump(LookAtLevel(graph, view, level));
        hands.Step(0.0f);
    }

    /// In frames of 60 a second.
    void Wait(float forSeconds)
    {
        for (float waited = 0.0f; waited < forSeconds; waited += 1.0f / 60.0f)
        {
            seconds += 1.0 / 60.0;
            CarryOut(graph, hands);
            MoveSettings(graph, seconds);
            hands.Step(1.0f / 60.0f);
        }
    }

    /// Presses R this many times, and waits for the nodes to get there.
    void TurnAll(int quarters)
    {
        for (int turned = 0; turned < quarters; ++turned)
            hands.TurnAll(1);
        Wait(0.2f);
    }

    auto LevelHere() -> Level&
    {
        return graph.levels[static_cast<std::size_t>(hands.LevelHere())];
    }

    auto NodeAt(int node) -> Node&
    {
        return LevelHere().nodes[static_cast<std::size_t>(node)];
    }

    auto PlacedHere() const -> PlacedLevel
    {
        return LevelInHand(PlaceNodes(graph, view));
    }

    auto InWindow(Vec3 world) const -> Pointer
    {
        const Vec3 place = view.InWindow(world);
        return {(place.x + 1.0f) * 0.5f * kWindowWide, (place.y + 1.0f) * 0.5f * kWindowTall};
    }

    /// Where a point of a node, in its own units, is in the window.
    auto Seen(int node, Vec3 onNode) const -> Pointer
    {
        return InWindow(PointAt(PlacedHere().nodes[static_cast<std::size_t>(node)].body, onNode));
    }

    auto Seen(const Pin& pin) const -> Pointer
    {
        const PlacedLevel placed = PlacedHere();
        return InWindow(PointAt(placed.frame, PlaceOf(SeeLevel(graph, placed, view), pin)));
    }

    void Move(Pointer to)
    {
        hands.Move(to);
        CarryOut(graph, hands);
    }

    void Drag(Pointer from, Pointer to)
    {
        hands.PressLeft(from, 1);
        Move(to);
        hands.LetGo();
        CarryOut(graph, hands);
    }
};

} // namespace gv::graphview
