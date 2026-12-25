#pragma once

// How a Camera's lights light a surface and its fog hides it: GLSL functions every way of drawing shares, so an
// object looks the same whether it's drawn as triangles or found by rays, and the uniforms they read.

#include "scene3d/Scene3d.hpp"

#include <OpenGL/gl3.h>

namespace gv::scene3d {

/// The lights after these are left out (the Camera says so).
constexpr int kMaxLights = model::kMaxCameraLights;

/// The light uniforms and `vec3 gvLight(vec3 at, vec3 normal)`: the light a surface at `at`, facing
/// `normal` (unit length), gets from all of them, plus the ambient light. It calls `gvShadow`
/// (FieldSurfaces.hpp), which must come before it: NoShadowsGlsl where nothing casts any. Also the fog's, and
/// `vec3 gvFogged(vec3 colour, vec3 at)`: a colour at `at`, as the camera sees it through the fog.
auto LightingGlsl() -> const char*;

/// A `gvShadow` that lets all light through.
auto NoShadowsGlsl() -> const char*;

/// Where one linked program keeps LightingGlsl's uniforms.
class LightUniforms
{
public:
    explicit LightUniforms(GLuint program);

    /// Sets them on the program, which is in use, for a camera at `eye`. `origin` is where the shader's own points start from:
    /// the world's origin, or the camera.
    void Set(const Scene& scene, Vec3 eye, Vec3 origin = {}) const;

private:
    void SetLights(const std::vector<SceneLight>& lights, Vec3 origin) const;

    GLint m_count{-1}, m_kind{-1}, m_colour{-1}, m_vector{-1};
    GLint m_fog{-1}, m_fogColour{-1}, m_fogEye{-1};
};

} // namespace gv::scene3d
