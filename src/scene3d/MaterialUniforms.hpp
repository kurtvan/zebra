#pragma once

// What a Material does to a surface: one GLSL function any way of drawing 3D objects can use, so an
// object looks the same however it's drawn, and the uniforms it reads. Moving a setting never changes
// shader text.

#include "scene3d/Scene3d.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <string>

namespace gv::scene3d {

/// The pictures materials show, by Material::picture: bottom-up textures with mipmaps. One that isn't
/// there (nothing drew it) leaves its objects their plain colour.
using PictureTextures = std::map<std::string, GLuint>;

/// The material's uniforms and `vec3 gvSurface(vec3 light, vec2 uv)`: the colour, unclamped, of a
/// surface that `light` falls on, at `uv` of its picture. The colour tints the picture, and shows
/// alone where the picture is see-through: the object itself stays solid. What glows is added to the
/// light, and an unlit surface gets an even light of 1.
auto MaterialGlsl() -> const char*;

/// Where one linked program keeps MaterialGlsl's uniforms, and how it reads pictures: repeating past
/// their edges, and smooth when they're small or seen at a slant.
class MaterialUniforms
{
public:
    explicit MaterialUniforms(GLuint program);
    ~MaterialUniforms();
    MaterialUniforms(const MaterialUniforms&) = delete;
    auto operator=(const MaterialUniforms&) -> MaterialUniforms& = delete;

    /// Sets them on the program, which is in use, with the material's picture on texture unit 0.
    void Set(const Material& material, const PictureTextures& pictures) const;

    /// Leaves texture unit 0 as others expect it, after the last Set.
    static void ReleasePicture();

private:
    GLint m_colour{-1};
    GLint m_glow{-1};
    GLint m_unlit{-1};
    GLint m_hasPicture{-1};
    GLint m_picture{-1};
    GLint m_tile{-1};
    GLint m_offset{-1};
    GLuint m_sampler{0};
};

} // namespace gv::scene3d
