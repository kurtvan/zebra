// Panning, zooming and flying. See View.hpp.

#include "graphview/View.hpp"

#include "graphview/Timing.hpp"

#include <algorithm>
#include <utility>

namespace gv::graphview {

namespace {

constexpr float kSeenPerDistance = 0.5735f; // the height seen, for each unit of distance
constexpr float kNearest =
    -2.0f; // how near the viewer something can be and still show, in distances
constexpr float kFurthest = 8.0f;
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

void View::Follow(const Mat4& moved)
{
    for (Look* look : {&m_now, &m_from, &m_to})
    {
        look->at = PointAt(moved, look->at);
        look->distance *= ScaleOf(moved);
    }
}

auto View::HeightSeen() const -> float
{
    return m_now.distance * kSeenPerDistance;
}

auto View::DistanceFor(float width, float height) const -> float
{
    return std::max(height, width / m_shape) / kSeenPerDistance;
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

void View::Step(float seconds, float depth)
{
    if (IsFlying())
        StepFlight(seconds);
    else
        m_now.at.z = depth;

    StepLean(seconds);
}

void View::StepFlight(float seconds)
{
    constexpr float kSteps = kFlightSteps;
    m_flown = std::min(m_flown + seconds / kFlightSeconds, 1.0f);
    const float stepped = std::min(std::ceil(m_flown * kSteps) / kSteps, 1.0f);

    // Even steps of distance look slower the closer it gets, so step by ratio.
    m_now.distance = m_from.distance * std::pow(m_to.distance / m_from.distance, stepped);

    // Sliding by the same share as the distance closes keeps the goal on a straight line to the
    // middle.
    const float toClose = m_from.distance - m_to.distance;
    const bool isZooming = std::abs(toClose) > 0.05f * m_from.distance;
    const float share = isZooming ? (m_from.distance - m_now.distance) / toClose : stepped;
    m_now.at = m_from.at + (m_to.at - m_from.at) * share;
}

void View::StepLean(float seconds)
{
    const bool isHeld = std::exchange(m_isHeld, false);
    if (isHeld || !m_leans)
    {
        m_turn = isHeld ? m_heldTurn : 0.0f;
        m_tip = isHeld ? m_heldTip : 0.0f;
        m_slideX = m_slideY = 0.0f;
        return;
    }

    float turn = Clamped(m_slideX * 4.0f, kMostPanLean);
    float tip = Clamped(-m_slideY * 4.0f, kMostPanLean);
    if (IsFlying())
    {
        const float middle = std::sin(m_flown * 3.14159f);
        const float side = m_to.distance < m_from.distance ? 1.0f : -1.0f;
        turn = side * kFlightTurn * middle;
        tip = kFlightTip * middle;
    }

    const float follow = 1.0f - std::exp(-seconds * kLeanFollows);
    m_turn += (turn - m_turn) * follow;
    m_tip += (tip - m_tip) * follow;

    const float fade = std::exp(-seconds * kLeanFades);
    m_slideX *= fade;
    m_slideY *= fade;
}

auto View::SnappedTo(float pixelsHigh, Vec3 anchor) const -> View
{
    const float pixel = HeightSeen() / pixelsHigh;
    View snapped = *this;
    snapped.m_now.at.x = anchor.x + std::round((m_now.at.x - anchor.x) / pixel) * pixel;
    snapped.m_now.at.y = anchor.y + std::round((m_now.at.y - anchor.y) / pixel) * pixel;
    return snapped;
}

auto View::Eye() const -> Mat4
{
    return Moved({0.0f, 0.0f, -m_now.distance}) * Tipped(m_tip) * Turned(m_turn) *
           Moved(m_now.at * -1.0f);
}

auto View::Lens() const -> Mat4
{
    const float nearest = m_now.distance * kNearest;
    const float furthest = m_now.distance * kFurthest;

    Mat4 lens;
    lens.at[0] = 2.0f / WidthSeen();
    lens.at[5] = 2.0f / HeightSeen();
    lens.at[10] = 2.0f / (nearest - furthest);
    lens.at[14] = (furthest + nearest) / (nearest - furthest);
    return lens;
}

auto View::TowardViewer() const -> Vec3
{
    return Along(Undone(Eye()), {0.0f, 0.0f, 1.0f});
}

auto View::InWindow(Vec3 world) const -> Vec3
{
    const Vec3 fromEye = PointAt(Eye(), world);
    return {fromEye.x * 2.0f / WidthSeen(), fromEye.y * 2.0f / HeightSeen(), 0.0f};
}

auto View::Sight(float pointerX, float pointerY) const -> Ray
{
    const Ray fromEye{
        {pointerX * WidthSeen() * 0.5f, pointerY * HeightSeen() * 0.5f, -m_now.distance * kNearest},
        {0.0f, 0.0f, -1.0f}};
    return RayIn(Undone(Eye()), fromEye);
}

auto SteadyView::Follow(const View& view, float pixelsHigh) -> View
{
    const bool isZooming = view.Now().distance != m_from.distance;
    if (!isZooming)
        return view.SnappedTo(pixelsHigh, m_from.at);

    m_from = view.Now();
    return view;
}

} // namespace gv::graphview
