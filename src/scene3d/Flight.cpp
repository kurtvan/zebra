// The course a flying camera has taken (see Flight.hpp): each frame's bit of flight is the chord of the arc from
// last frame's heading to this one's.

#include "scene3d/Flight.hpp"

#include "scene3d/Geometry.hpp"

#include <cmath>
#include <numbers>

namespace gv::scene3d {

namespace {

/// How long the chord of an arc turning through `degrees` is, as a part of the arc.
auto ChordOfArc(float degrees) -> double
{
    const double half = degrees * std::numbers::pi / 360.0;
    return half == 0.0 ? 1.0 : std::sin(half) / half;
}

/// The move each unit flown makes, turning steadily from heading (`turn`, `tilt`) by `turnBy` and `tiltBy`.
auto CourseAlong(float turn, float tilt, float turnBy, float tiltBy) -> WorldPoint
{
    const CameraView midway{.turn = turn + turnBy * 0.5f, .tilt = tilt + tiltBy * 0.5f};
    const Vec3 forward = Forward(midway);
    const double whole = ChordOfArc(tiltBy);
    const double level = whole * ChordOfArc(turnBy);
    return {forward[0] * level, forward[1] * whole, forward[2] * level};
}

} // namespace

void Flight::Fly(float turn, float tilt, double distance)
{
    const Heading from = m_heading.value_or(Heading{turn, tilt});
    m_heading = Heading{turn, tilt};

    float turnBy = std::remainder(turn - from.turn, 360.0f);
    float tiltBy = tilt - from.tilt;
    const bool isSharpTurn =
        std::abs(turnBy) > kSharpTurnDegrees || std::abs(tiltBy) > kSharpTurnDegrees;
    if (isSharpTurn)
        turnBy = tiltBy = 0.0f;

    const WorldPoint course = CourseAlong(turn - turnBy, tilt - tiltBy, turnBy, tiltBy);
    if (course != m_course)
    {
        m_turned = Offset();
        m_course = course;
        m_run = 0.0;
    }
    m_run += distance;
}

auto Flight::Offset() const -> WorldPoint
{
    WorldPoint offset{};
    for (size_t axis = 0; axis < 3; ++axis)
        offset[axis] = m_turned[axis] + m_course[axis] * m_run;
    return offset;
}

} // namespace gv::scene3d
