// Compiling and linking full-screen shaders (see FullScreenShader.hpp).

#include "engine/FullScreenShader.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"

namespace gv::engine {

namespace {

constexpr const char* kLogCategory = "shaders";

// A full-screen triangle from gl_VertexID; no vertex buffer needed.
constexpr const char* kVertexShader = R"GLSL(#version 330 core
out vec2 vUv;
void main()
{
    vec2 position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = position;
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

auto Compile(GLenum type, const char* source) -> GLuint
{
    const GLuint shader = gl::CreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        GV_LOG_ERROR(kLogCategory, "shader failed to compile: %s", log);
    }
    return shader;
}

} // namespace

auto LinkFullScreenShader(const char* fragmentSource) -> GLuint
{
    return LinkShader(kVertexShader, fragmentSource);
}

auto LinkShader(const char* vertexSource, const char* fragmentSource) -> GLuint
{
    const GLuint vertex = Compile(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragment = Compile(GL_FRAGMENT_SHADER, fragmentSource);
    const GLuint program = gl::CreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDetachShader(program, vertex);
    glDetachShader(program, fragment);
    gl::DeleteShader(vertex);
    gl::DeleteShader(fragment);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[1024] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        GV_LOG_ERROR(kLogCategory, "program failed to link: %s", log);
    }
    return program;
}

} // namespace gv::engine
