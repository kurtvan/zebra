#pragma once

// Where the graph is looked at from: panning, zooming on the pointer, and flying from one level
// to another. It stops when the hand does. It can lean into movements, to show depth. Pure.

#include "graphview/Space.hpp"

namespace gv::graphview {

/// A place to look from: straight at `at`, from `distance` away, which only says how much is seen.
/// There's no perspective: things are as big near as far, and every node is seen from one angle.
struct Look {
    Vec3 at{};
    float distance{1000.0f};
};

class View
{
public:
    /// The window's shape, width over height.
    void SetShape(float shape);
    void Jump(const Look& to);
    void Fly(const Look& to);

    /// Goes along with what's looked at, moved and made bigger or smaller like this: it looks the
    /// same. A flight goes on to where its goal has gone.
    void Follow(const Mat4& moved);

    /// Zooms by `factor` (above 1: closer), keeping what's under the pointer still. The pointer is
    /// -1..1 across and up the window.
    void Zoom(float factor, float pointerX, float pointerY);
    /// Slides by a share of the window's height.
    void Pan(float across, float up);
    /// Leans the whole graph while a hand holds it there. Radians.
    void Hold(float turn, float tip);

    /// Moves on by `seconds`. `depth` is how far back the nodes being looked at are.
    void Step(float seconds, float depth);
    void SetLeans(bool leans);

    auto Leans() const -> bool
    {
        return m_leans;
    }
    auto IsFlying() const -> bool
    {
        return m_flown < 1.0f;
    }
    auto Now() const -> const Look&
    {
        return m_now;
    }
    auto HeightSeen() const -> float;
    auto WidthSeen() const -> float
    {
        return HeightSeen() * m_shape;
    }
    /// The distance that shows at least this much.
    auto DistanceFor(float width, float height) const -> float;

    /// The same view, a whole number of pixels aside from `anchor`: panning then moves everything
    /// by whole pixels, so nothing shimmers. For a window this many pixels high.
    auto SnappedTo(float pixelsHigh, Vec3 anchor) const -> View;

    /// From the world to the eye, and from the eye to the screen, without perspective.
    auto Eye() const -> Mat4;
    auto Lens() const -> Mat4;
    /// The way to the viewer from everywhere, 1 long.
    auto TowardViewer() const -> Vec3;
    /// Where a point of the world is in the window, -1..1 across (x) and up (y).
    auto InWindow(Vec3 world) const -> Vec3;
    /// The line of sight through a point of the window.
    auto Sight(float pointerX, float pointerY) const -> Ray;

private:
    void StepFlight(float seconds);
    void StepLean(float seconds);

    float m_shape{1.6f};
    Look m_now{}, m_from{}, m_to{};
    float m_flown{1.0f}; //!< 0..1 of the way through a flight.
    float m_turn{0.0f}, m_tip{0.0f};
    float m_heldTurn{0.0f}, m_heldTip{0.0f};
    bool m_isHeld{false};
    float m_slideX{0.0f}, m_slideY{0.0f}; //!< How fast it's being panned, for the lean.
    bool m_leans{false};
};

/// A view that moves by whole pixels while it's panned, but not while it's zoomed: then it would
/// jump. What's drawn over the picture has to go by the same one as the picture.
class SteadyView
{
public:
    /// This frame's view, for a window that's this many of the graph's pixels high.
    auto Follow(const View& view, float pixelsHigh) -> View;

private:
    Look m_from{.distance = 0.0f}; //!< When it was last zoomed.
};

} // namespace gv::graphview
