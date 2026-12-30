// Panning, zooming and flying. See View.hpp.

#include "View.hpp"

#include <algorithm>

namespace gv::prototype {

namespace {

constexpr float kHalfLens = 0.2793f; // 16 degrees: a long lens keeps nodes near the edges square
constexpr float kFlightSeconds = 1.0f;
constexpr float kFlightTurn = 0.42f;
constexpr float kFlightTip = -0.16f;
constexpr float kMostPanLean = 0.16f;

auto Clamped(float value, float most) -> float
{
    return std::clamp(value, -most, most);
}

} // namespace

void View::SetShape(float shape)
{
    m_shape = shape;
}

void View::SetLeans(bool leans)
{
    m_leans = leans;
}

void View::Jump(const Look& to)
{
    m_now = to;
    m_flown = 1.0f;
}

void View::Fly(const Look& to)
{
    m_from = m_now;
    m_to = to;
    m_flown = 0.0f;
}

auto View::HeightSeen() const -> float
{
    return 2.0f * m_now.distance * std::tan(kHalfLens);
}

auto View::DistanceFor(float width, float height) const -> float
{
    return std::max(height, width / m_shape) / (2.0f * std::tan(kHalfLens));
}

void View::Zoom(float factor, float pointerX, float pointerY)
{
    m_flown = 1.0f;
    const float height = HeightSeen();
    m_now.distance /= factor;

    const float closer = (height - HeightSeen()) * 0.5f;
    m_now.at.x += pointerX * closer * m_shape;
    m_now.at.y += pointerY * closer;
}

void View::Pan(float across, float up)
{
    m_flown = 1.0f;
    m_now.at.x -= across * HeightSeen();
    m_now.at.y -= up * HeightSeen();
    m_slideX += across;
    m_slideY += up;
}

void View::Hold(float turn, float tip)
{
    m_isHeld = true;
    m_heldTurn = turn;
    m_heldTip = tip;
}

void View::Step(float seconds, float floor)
{
    if (IsFlying())
        StepFlight(seconds);
    else
        m_now.at.z += (floor - m_now.at.z) * (1.0f - std::exp(-seconds * 12.0f));

    StepLean(seconds);
}

void View::StepFlight(float seconds)
{
    m_flown = std::min(m_flown + seconds / kFlightSeconds, 1.0f);
    const float eased = SmoothStep(0.0f, 1.0f, m_flown);

    // Even steps of distance look slower the closer it gets, so step by ratio.
    m_now.distance = m_from.distance * std::pow(m_to.distance / m_from.distance, eased);

    // Sliding by the same share as the distance closes keeps the goal on a straight line to the middle.
    const float toClose = m_from.distance - m_to.distance;
    const bool isZooming = std::abs(toClose) > 0.05f * m_from.distance;
    const float share = isZooming ? (m_from.distance - m_now.distance) / toClose : eased;
    m_now.at = m_from.at + (m_to.at - m_from.at) * share;
}

void View::StepLean(float seconds)
{
    float turn = 0.0f;
    float tip = 0.0f;
    if (m_isHeld)
    {
        turn = m_heldTurn;
        tip = m_heldTip;
    }
    else if (m_leans && IsFlying())
    {
        const float middle = std::sin(m_flown * 3.14159f);
        const float side = m_to.distance < m_from.distance ? 1.0f : -1.0f;
        turn = side * kFlightTurn * middle;
        tip = kFlightTip * middle;
    }
    else if (m_leans)
    {
        turn = Clamped(m_slideX * 4.0f, kMostPanLean);
        tip = Clamped(-m_slideY * 4.0f, kMostPanLean);
    }

    const float follow = 1.0f - std::exp(-seconds * 11.0f);
    m_turn += (turn - m_turn) * follow;
    m_tip += (tip - m_tip) * follow;

    const float settle = std::exp(-seconds * 9.0f);
    m_slideX *= settle;
    m_slideY *= settle;
    m_isHeld = false;
}

auto View::Eye() const -> Mat4
{
    return Moved({0.0f, 0.0f, -m_now.distance}) * Tipped(m_tip) * Turned(m_turn) *
           Moved(m_now.at * -1.0f);
}

auto View::Lens() const -> Mat4
{
    const float nearest = m_now.distance * 0.1f;
    const float furthest = m_now.distance * 12.0f;
    const float zoom = 1.0f / std::tan(kHalfLens);

    Mat4 lens;
    lens.at[0] = zoom / m_shape;
    lens.at[5] = zoom;
    lens.at[10] = (furthest + nearest) / (nearest - furthest);
    lens.at[11] = -1.0f;
    lens.at[14] = 2.0f * furthest * nearest / (nearest - furthest);
    lens.at[15] = 0.0f;
    return lens;
}

auto View::Sight(float pointerX, float pointerY) const -> Ray
{
    const float reach = std::tan(kHalfLens);
    const Ray fromEye{{}, {pointerX * reach * m_shape, pointerY * reach, -1.0f}};
    return RayIn(Undone(Eye()), fromEye);
}

} // namespace gv::prototype
