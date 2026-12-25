// Compiling and linking a shader program, with the compiler's words when it fails (GlProgram.hpp).

#include "scene3d/GlProgram.hpp"

#include "common/metrics/GlObjects.hpp"

#include <array>

namespace gv::scene3d {

namespace {

constexpr const char* kFullScreenVertex = R"GLSL(#version 330 core
out vec2 vUv;
void main()
{
    vec2 position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = position;
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

using Log = std::array<char, 2048>;

/// Compiles one stage of `program` and attaches it, to be linked (and its log read) together.
auto AttachStage(GLuint program, GLenum type, const char* source) -> GLuint
{
    const GLuint shader = gl::CreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    glAttachShader(program, shader);
    return shader;
}

/// Why `program` didn't link: a shader's own errors if it has any, else the linker's.
auto LinkError(GLuint program, GLuint vertex, GLuint fragment) -> std::string
{
    Log log{};
    for (const GLuint shader : {fragment, vertex})
    {
        glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        if (log[0] != '\0')
            return log.data();
    }

    glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
    return log[0] != '\0' ? log.data() : "it didn't link";
}

} // namespace

auto FullScreenVertexGlsl() -> const char*
{
    return kFullScreenVertex;
}

auto LinkProgram(const char* vertex, const std::string& fragment, std::string& error) -> GLuint
{
    GLuint program = gl::CreateProgram();
    const GLuint vertexShader = AttachStage(program, GL_VERTEX_SHADER, vertex);
    const GLuint fragmentShader = AttachStage(program, GL_FRAGMENT_SHADER, fragment.c_str());
    glLinkProgram(program);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE)
    {
        error = LinkError(program, vertexShader, fragmentShader);
        gl::DeleteProgram(program);
        program = 0;
    }

    gl::DeleteShader(vertexShader); // freed with the program
    gl::DeleteShader(fragmentShader);
    return program;
}

} // namespace gv::scene3d
