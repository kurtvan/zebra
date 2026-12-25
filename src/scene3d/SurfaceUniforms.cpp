// The shared ray shaders' uniforms, each frame (SurfaceUniforms.hpp).

#include "scene3d/SurfaceUniforms.hpp"

#include <algorithm>
#include <string>

namespace gv::scene3d {

RayUniforms::RayUniforms(GLuint program)
    : m_forward(glGetUniformLocation(program, "uForward"))
    , m_right(glGetUniformLocation(program, "uRight"))
    , m_up(glGetUniformLocation(program, "uUp"))
    , m_lens(glGetUniformLocation(program, "uLens"))
{
}

void RayUniforms::Set(const CameraRays& rays) const
{
    glUniform3fv(m_forward, 1, rays.forward.data());
    glUniform3fv(m_right, 1, rays.right.data());
    glUniform3fv(m_up, 1, rays.up.data());
    glUniform2fv(m_lens, 1, rays.lens.data());
}

SurfaceUniforms::SurfaceUniforms(GLuint program)
{
    const auto at = [&](const std::string& name) {
        return glGetUniformLocation(program, name.c_str());
    };

    // One for each object the shader was made for: the march reads every object's shape. (Not where the
    // camera is: a field that's the same everywhere doesn't ask.)
    for (size_t surface = 0; at("uSurfaceShape[" + std::to_string(surface) + "]") >= 0; ++surface)
    {
        const std::string index = "[" + std::to_string(surface) + "]";
        m_surfaces.push_back({.eye = at("uSurfaceEye" + index),
                              .turn = at("uSurfaceTurn" + index),
                              .shape = at("uSurfaceShape" + index),
                              .settings = at(FieldUniformName(surface)),
                              .colour = at("uSurfaceColour" + index),
                              .high = at("uGroundHigh" + index),
                              .steep = at("uGroundSteep" + index),
                              .heights = at("uGroundHeights" + index)});
    }
}

void SurfaceUniforms::SetColours(const Locations& at, const DrawnObject& object)
{
    if (!object.field->ground)
    {
        glUniform3fv(at.colour, 1, object.material.colour.data());
        return;
    }

    const GroundSurface& ground = *object.field->ground;
    glUniform3fv(at.colour, 1, ground.lowColour.data());
    glUniform3fv(at.high, 1, ground.highColour.data());
    glUniform3fv(at.steep, 1, ground.steepColour.data());
    glUniform3f(at.heights, ground.low, ground.high, ground.steepness);
}

void SurfaceUniforms::Set(const std::vector<const DrawnObject*>& objects,
                          const WorldPoint& eye) const
{
    const size_t count = std::min(objects.size(), m_surfaces.size());
    for (size_t surface = 0; surface < count; ++surface)
    {
        const DrawnObject& object = *objects[surface];
        const Locations& at = m_surfaces[surface];
        const SurfaceNumbers numbers = SurfaceNumbersOf(object, eye);
        glUniform3fv(at.eye, 1, numbers.eye.data());
        glUniformMatrix3fv(at.turn, 1, GL_FALSE, numbers.turn.data());
        glUniform4fv(at.shape, 1, numbers.shape.data());
        SetColours(at, object);

        const std::vector<float>& settings = object.field->uniforms;
        if (!settings.empty())
            glUniform1fv(at.settings, static_cast<GLsizei>(settings.size()), settings.data());
    }
}

} // namespace gv::scene3d
