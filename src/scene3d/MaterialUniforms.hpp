#pragma once

// What a Material does to a surface: one GLSL function any way of drawing 3D objects can use, so an
// object looks the same however it's drawn, and the uniforms it reads. Moving a setting never changes
// shader text.

#include "scene3d/Scene3d.hpp"

#include <OpenGL/gl3.h>

namespace gv::scene3d {

/// The material's uniforms and `vec3 gvSurface(vec3 light)`: the colour, unclamped, of a surface
/// that `light` falls on. What glows is added to the light, and an unlit surface gets an even light of 1.
auto MaterialGlsl() -> const char*;

/// Where one linked program keeps MaterialGlsl's uniforms.
class MaterialUniforms
{
public:
    explicit MaterialUniforms(GLuint program);

    /// Sets them on the program, which is in use.
    void Set(const Material& material) const;

private:
    GLint m_colour{-1};
    GLint m_glow{-1};
    GLint m_unlit{-1};
};

} // namespace gv::scene3d
