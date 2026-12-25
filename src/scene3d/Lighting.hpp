#pragma once

// How a Camera's lights light a surface: one GLSL function every way of drawing shares, so an object looks
// the same whether it's drawn as triangles or found by rays, and the uniforms it reads.

#include "scene3d/Scene3d.hpp"

#include <OpenGL/gl3.h>

namespace gv::scene3d {

/// The lights after these are left out (the Camera says so).
constexpr int kMaxLights = model::kMaxCameraLights;

/// The light uniforms and `vec3 gvLight(vec3 at, vec3 normal)`: the light a surface at `at`, facing
/// `normal` (unit length), gets from all of them, plus the ambient light.
auto LightingGlsl() -> const char*;

/// Where one linked program keeps LightingGlsl's uniforms.
class LightUniforms
{
public:
    explicit LightUniforms(GLuint program);

    /// Sets them on the program, which is in use. `origin` is where the shader's own points start from:
    /// the world's origin, or the camera.
    void Set(const std::vector<SceneLight>& lights, Vec3 origin = {}) const;

private:
    GLint m_count{-1}, m_kind{-1}, m_colour{-1}, m_vector{-1};
};

} // namespace gv::scene3d
