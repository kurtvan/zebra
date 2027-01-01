#pragma once

// Where to stand to see all of a Scene's objects: a ball round them, and a camera that the ball
// just fits. For a small picture of some objects on their own (thumbnails/ObjectPreview.hpp), which
// has no Camera node. Pure (no GL), so tests check it.

#include "scene3d/Scene3d.hpp"

#include <optional>
#include <span>
#include <vector>

namespace gv::scene3d {

/// A ball in the world. Unlike a box, it stays as big as an object turns, so the picture doesn't
/// zoom in and out with it.
struct Ball {
    Vec3 middle{};
    float radius{0.0f};
};

/// A ball round `points`; nullopt for none, or if one is nowhere (not finite).
auto BallAround(std::span<const Vec3> points) -> std::optional<Ball>;

/// Points of `object` in the world that a ball round it has to hold. An object made by a field is
/// looked for with samples, near its own origin; of an endless ground it's the part there. None for
/// particles.
auto OutlineOf(const DrawnObject& object) -> std::vector<Vec3>;

/// `points` without the tenth that strayed furthest from the rest, or that are nowhere (not
/// finite). For dots: a few that a wind blew far off shouldn't make all the others tiny.
auto WithoutStrays(std::vector<Vec3> points) -> std::vector<Vec3>;

/// The ball to show moving things in now that they're in `now`: still `before` while that holds
/// them and isn't far too big, so the picture doesn't breathe with them. Else one with some room.
auto SteadyBall(const std::optional<Ball>& before, const Ball& now) -> Ball;

/// The ball round everything `scene` draws; nullopt if that's nothing.
auto BallAround(const Scene& scene) -> std::optional<Ball>;

/// `scene` as seen from in front, a little to the right and above, or from `turn` degrees further
/// round, with `ball` filling the picture's height. The default sun comes round too, so it lights
/// what faces the camera. A single point is seen as if it were 1 unit in radius. What's too small or
/// too large for a Camera's reach is brought to a size within it, its lights with it.
auto Framed(Scene scene, const Ball& ball, float turn = 0.0f) -> Scene;

} // namespace gv::scene3d
