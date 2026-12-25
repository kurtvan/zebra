// GL pieces shared by moving particles and drawing them (ParticleGl.hpp).

#include "scene3d/ParticleGl.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"

#include <cstddef>

namespace gv::scene3d {

namespace {

constexpr const char* kLogCategory = "scene3d";

void AttachShader(GLuint program, GLenum type, const std::string& source, const char* name)
{
    const GLuint shader = gl::CreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);

    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == 0)
    {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        GV_LOG_ERROR(kLogCategory, "particle shader \"%s\" failed to compile: %s", name, log);
    }

    glAttachShader(program, shader);
    gl::DeleteShader(shader); // freed with the program
}

} // namespace

auto LinkParticleProgram(const char* name,
                         const std::string& vertex,
                         const std::string& fragment,
                         std::span<const char* const> kept) -> GLuint
{
    const GLuint program = gl::CreateProgram();
    AttachShader(program, GL_VERTEX_SHADER, vertex, name);

    if (!fragment.empty())
        AttachShader(program, GL_FRAGMENT_SHADER, fragment, name);

    if (!kept.empty())
    {
        glTransformFeedbackVaryings(program, static_cast<GLsizei>(kept.size()), kept.data(),
                                    GL_INTERLEAVED_ATTRIBS);
    }

    glLinkProgram(program);

    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == 0)
    {
        char log[1024] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        GV_LOG_ERROR(kLogCategory, "particle program \"%s\" failed to link: %s", name, log);
    }

    return program;
}

void ReadParticlesFrom(GLuint buffer, int first)
{
    glBindBuffer(GL_ARRAY_BUFFER, buffer);

    for (GLuint attribute = 0; attribute < 2; ++attribute)
    {
        const size_t offset =
            static_cast<size_t>(first) * sizeof(Particle) + attribute * 4 * sizeof(float);
        glEnableVertexAttribArray(attribute);
        glVertexAttribPointer(attribute, 4, GL_FLOAT, GL_FALSE, kParticleBytes,
                              reinterpret_cast<const void*>(offset));
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

} // namespace gv::scene3d
