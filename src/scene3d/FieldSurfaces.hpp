#pragma once

// The surfaces that fields make, found by marching rays: the GLSL that says where a ray meets a scene's field
// objects and which way the surface faces there, and each object's numbers for it. Pure (no GL), and it knows
// nothing of who looks: any renderer can call it for a ray from its eye, a shadow ray or a reflection.
//
// Every point in the GLSL is measured from the camera, not from the world's origin. Each object's own space is
// worked out from there, so near things stay sharp however far from the origin the camera is.

#include "scene3d/Scene3d.hpp"

#include <array>
#include <string>
#include <vector>

namespace gv::scene3d {

/// The objects of `scene` made by fields, in its order: the order the shader numbers them in.
auto FieldObjectsOf(const Scene& scene) -> std::vector<const DrawnObject*>;

/// The shader text that marches rays to the field objects among `objects`; empty if there are none. It
/// depends only on their kinds and how their fields are wired, never on a setting's number, so it can key a
/// cache of compiled shaders. GLSL ES 3.00 after its #version and precision lines. It defines:
/// - `GvHit gvMarch(vec3 from, vec3 ray, float start, float end)`: where a unit ray first meets a surface,
///   between two distances along it. `GvHit.surface` is the object's number, or -1 if it meets none.
/// - `vec3 gvNormal(int surface, vec3 p)`: the way that object faces at p, from its field's exact slope.
/// - `vec3 gvColour(int surface, vec3 p, vec3 normal)`: that object's own colour at p, before any light.
/// - `float gvShadow(vec3 p, vec3 normal, vec3 toLight, float reach)`: how much of a light, `reach` away in
///   the unit direction `toLight`, gets past the objects to p: 0 none, 1 all, softly between. gvLight calls it.
/// - `uniform float uPixelSize`: field detail smaller than this, per unit away, fades out; 0 keeps it all.
/// - `uniform int uMaxSteps`, `uShadowSteps` (0: no shadows) and `uniform float uShadowSoftness`;
///   each object's uniforms and its field's. SurfaceUniforms.hpp sets them.
auto SurfacesGlsl(const std::vector<DrawnObject>& objects) -> std::string;

/// GLSL for the rays of a camera's picture, from CameraRays and the triangles' projection. It defines:
/// - `vec3 gvRayThrough(vec2 at)`: the unit ray through a point of the picture, 0..1 from the bottom left.
/// - `float gvForwardOfDepth(float depth)` and `float gvDepthOfForward(float forward)`: between a depth
///   buffer's 0..1 and how far ahead of the camera that is (not along a ray).
auto RaysGlsl() -> const char*;

/// The uniform array holding the settings of field object `surface`'s field (ObjectField::uniforms).
auto FieldUniformName(size_t surface) -> std::string;

/// What the shader needs to know of one field object this frame.
struct SurfaceNumbers {
    /// uSurfaceEye: the camera, in the object's own space, or where a field that repeats is just the same.
    Vec3 eye{};
    std::array<float, 9>
        turn{}; //!< uSurfaceTurn: from world directions to the object's, by columns.
    /// uSurfaceShape: a solid's level, or a ground's height scale; then the most that field (or height) changes
    /// per unit moved, negative if no limit is known; then a ground's ceiling.
    std::array<float, 4> shape{};
};
/// `object`'s numbers, seen from `eye`. An object flattened to nothing by its transform is never hit.
auto SurfaceNumbersOf(const DrawnObject& object, WorldPoint eye) -> SurfaceNumbers;

} // namespace gv::scene3d
