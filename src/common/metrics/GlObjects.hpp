// Thin wrappers over the GL calls that make and delete objects, so Metrics counts the live GL
// objects of each type our code holds (projectM's are gauges: engine/ProjectmGlGauges.hpp).
// Use these, not the gl* calls, wherever our code makes programs, shaders, textures,
// framebuffers, buffers, vertex arrays, queries or fences. Only for code that already uses GL;
// gv_common itself doesn't.

#pragma once

#include "common/metrics/Metrics.hpp"

#include <OpenGL/gl3.h>

namespace gv::gl {

/// How many of `ids` name an object (GL ignores the zeros when deleting).
inline auto CountNamed(GLsizei count, const GLuint* ids) -> int
{
    int named = 0;

    for (GLsizei i = 0; i < count; ++i)
        named += ids[i] != 0 ? 1 : 0;

    return named;
}

#define GV_GL_GEN_AND_DELETE(Name, Kind)                                                           \
    inline void Gen##Name(GLsizei count, GLuint* ids)                                              \
    {                                                                                              \
        glGen##Name(count, ids);                                                                   \
        metrics::CountGlCreated(metrics::GlObject::Kind, CountNamed(count, ids));                  \
    }                                                                                              \
    inline void Delete##Name(GLsizei count, const GLuint* ids)                                     \
    {                                                                                              \
        metrics::CountGlDeleted(metrics::GlObject::Kind, CountNamed(count, ids));                  \
        glDelete##Name(count, ids);                                                                \
    }

GV_GL_GEN_AND_DELETE(Textures, Texture)
GV_GL_GEN_AND_DELETE(Framebuffers, Framebuffer)
GV_GL_GEN_AND_DELETE(Buffers, Buffer)
GV_GL_GEN_AND_DELETE(VertexArrays, VertexArray)
GV_GL_GEN_AND_DELETE(Queries, Query)

#undef GV_GL_GEN_AND_DELETE

inline auto CreateProgram() -> GLuint
{
    const GLuint program = glCreateProgram();
    metrics::CountGlCreated(metrics::GlObject::Program, program != 0 ? 1 : 0);
    return program;
}

inline void DeleteProgram(GLuint program)
{
    metrics::CountGlDeleted(metrics::GlObject::Program, program != 0 ? 1 : 0);
    glDeleteProgram(program);
}

inline auto CreateShader(GLenum type) -> GLuint
{
    const GLuint shader = glCreateShader(type);
    metrics::CountGlCreated(metrics::GlObject::Shader, shader != 0 ? 1 : 0);
    return shader;
}

inline void DeleteShader(GLuint shader)
{
    metrics::CountGlDeleted(metrics::GlObject::Shader, shader != 0 ? 1 : 0);
    glDeleteShader(shader);
}

inline auto FenceSync(GLenum condition, GLbitfield flags) -> GLsync
{
    GLsync fence = glFenceSync(condition, flags);
    metrics::CountGlCreated(metrics::GlObject::Sync, fence != nullptr ? 1 : 0);
    return fence;
}

inline void DeleteSync(GLsync fence)
{
    metrics::CountGlDeleted(metrics::GlObject::Sync, fence != nullptr ? 1 : 0);
    glDeleteSync(fence);
}

} // namespace gv::gl
