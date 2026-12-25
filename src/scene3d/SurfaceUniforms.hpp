#pragma once

// Setting the uniforms of the shared ray shaders (FieldSurfaces.hpp's RaysGlsl and SurfacesGlsl) on a linked
// program: for the Camera's rays, and any renderer that marches the same way. Where they are is looked up once.

#include "scene3d/FieldSurfaces.hpp"
#include "scene3d/Geometry.hpp"

#include <OpenGL/gl3.h>

#include <vector>

namespace gv::scene3d {

/// Which way a camera's rays look (RaysGlsl).
class RayUniforms
{
public:
    explicit RayUniforms(GLuint program);

    /// Sets them on the program, which is in use.
    void Set(const CameraRays& rays) const;

private:
    GLint m_forward{-1}, m_right{-1}, m_up{-1}, m_lens{-1};
};

/// The numbers of each object SurfacesGlsl was given.
class SurfaceUniforms
{
public:
    explicit SurfaceUniforms(GLuint program);

    /// Sets them on the program, which is in use, for `objects` (FieldObjectsOf: as many, in the same order, as
    /// it was made for) seen from `eye`.
    void Set(const std::vector<const DrawnObject*>& objects, Vec3 eye) const;

private:
    /// Where one object's uniforms are; -1: the shader doesn't use it.
    struct Locations {
        GLint eye{-1}, turn{-1}, shape{-1}, colour{-1};
        GLint settings{-1}; //!< Its field's.
    };
    std::vector<Locations> m_surfaces;
};

} // namespace gv::scene3d
