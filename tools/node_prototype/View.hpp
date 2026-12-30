#pragma once

// Where the prototype is looking from: panning, zooming on the pointer, and flying from one level to
// another. Leaning into a movement is what gives it depth. Pure.

#include "Space.hpp"

namespace gv::prototype {

/// A place to look from: straight at `at`, from `distance` away.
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

    /// Zooms by `factor` (above 1: closer), keeping what's under the pointer still. The pointer is -1..1
    /// across and up the window.
    void Zoom(float factor, float pointerX, float pointerY);
    /// Slides by a share of the window's height.
    void Pan(float across, float up);
    /// Leans the whole graph while a hand holds it there. Radians.
    void Hold(float turn, float tip);

    /// Moves on by `seconds`. `floor` is the height of the nodes being looked at.
    void Step(float seconds, float floor);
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

    /// From the world to the eye, and from the eye to the screen.
    auto Eye() const -> Mat4;
    auto Lens() const -> Mat4;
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
    bool m_leans{true};
};

} // namespace gv::prototype
