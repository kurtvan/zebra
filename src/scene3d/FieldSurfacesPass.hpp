#pragma once

// The Camera's second pass: the objects made by fields, found by marching a ray through every pixel
// (FieldSurfaces.hpp), after the triangles and mixed with them by depth.

#include "scene3d/CameraRenderer.hpp"
#include "scene3d/Lighting.hpp"
#include "scene3d/SurfaceUniforms.hpp"

#include <map>
#include <memory>
#include <string>

namespace gv::scene3d {

/// The compiled shader for one set of field objects (Scene::surfacesGlsl). Settings only move its uniforms.
class FieldSurfacesShader
{
public:
    explicit FieldSurfacesShader(const std::string& surfacesGlsl);
    ~FieldSurfacesShader();
    FieldSurfacesShader(const FieldSurfacesShader&) = delete;
    auto operator=(const FieldSurfacesShader&) -> FieldSurfacesShader& = delete;

    auto Ok() const -> bool
    {
        return m_program != 0;
    }
    auto Error() const -> const std::string&
    {
        return m_error;
    }
    /// Draws `frame`'s field objects over the whole of the bound framebuffer, no further than the depth
    /// in the bound texture.
    void Draw(const PassFrame& frame) const;

private:
    std::string m_error;
    GLuint m_program{0};
    RayUniforms m_rays;
    SurfaceUniforms m_surfaces;
    LightUniforms m_lights;
    GLint m_projection{-1}, m_maxSteps{-1}, m_maxDistance{-1}, m_trianglesDepth{-1};
    GLint m_shadowSteps{-1}, m_shadowSoftness{-1}, m_pixelSize{-1};
};

/// A lane's compiled field object shaders, by their text.
using FieldSurfacesShaders = std::map<std::string, std::shared_ptr<FieldSurfacesShader>>;

/// The shader for `scene`'s field objects, compiled into `shaders` if it's new; null if it has none.
auto FieldSurfacesShaderFor(FieldSurfacesShaders& shaders, const Scene& scene)
    -> std::shared_ptr<FieldSurfacesShader>;

/// Draws the scene's field objects with the shader it was last given. Never compiles.
class FieldSurfacesPass : public Pass
{
public:
    FieldSurfacesPass() = default;
    ~FieldSurfacesPass() override;
    FieldSurfacesPass(const FieldSurfacesPass&) = delete;
    auto operator=(const FieldSurfacesPass&) -> FieldSurfacesPass& = delete;

    /// Draws with `shader` from now on; null (or one that didn't compile) draws nothing.
    void Use(std::shared_ptr<FieldSurfacesShader> shader);

    void Draw(const PassFrame& frame) override;

private:
    /// Copies the depth drawn so far into m_depth: a shader can't read the depth it's drawing into.
    void CopyDepth(const PassFrame& frame);
    void SizeDepthCopy(int width, int height);

    std::shared_ptr<FieldSurfacesShader> m_shader;
    GLuint m_vao{0}, m_fbo{0}, m_depth{0};
    int m_width{0}, m_height{0};
};

} // namespace gv::scene3d
