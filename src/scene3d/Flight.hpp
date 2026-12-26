#pragma once

// The course a flying camera has taken: how far it has got from where it started, steering as it goes. The
// Camera (CameraRenderer) and the Raymarch node (engine/FieldPicture) both fly with it. Pure and live only.

#include "scene3d/Scene3d.hpp"

#include <optional>

namespace gv::scene3d {

/// A Turn or Tilt that jumps further than this in one frame (degrees) turns at once: no steady turn is that
/// fast, so it's a switch (a Square LFO, a Counter, a typed value), and flying on goes exactly the new way.
inline constexpr float kSharpTurnDegrees = 30.0f;

class Flight
{
public:
    /// Flies `distance` further, steering from the last call's turn and tilt to these (degrees, as a
    /// CameraView's) along the arc between them, the short way round. The first call flies straight.
    void Fly(float turn, float tilt, double distance);

    /// Where it has got to, measured from where it started.
    auto Offset() const -> WorldPoint;

    /// Back to the start, heading nowhere yet.
    void Reset()
    {
        *this = {};
    }

private:
    struct Heading {
        float turn{0.0f}, tilt{0.0f};
    };
    std::optional<Heading> m_heading; //!< Which way the last call was heading.
    WorldPoint m_turned{};            //!< How far it had got when its course last changed.
    WorldPoint m_course{};            //!< How far each unit flown since then moves it.
    double m_run{0.0}; //!< Units flown since then: summed apart, so straight flight is exact.
};

} // namespace gv::scene3d
