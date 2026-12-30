// Compiling and linking. See Program.hpp.

#include "graphview/draw/Program.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace gv::graphview {

namespace {

void StopWith(const char* what, const char* message)
{
    std::fprintf(stderr, "3D graph: %s\n%s\n", what, message);
    std::exit(1);
}

auto Compiled(GLenum kind, const std::string& source) -> GLuint
{
    const std::string whole = "#version 410 core\n" + source;
    const char* text = whole.c_str();
    const GLuint shader = glCreateShader(kind);
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);

    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == 0)
    {
        std::array<char, 2048> message{};
        glGetShaderInfoLog(shader, static_cast<GLsizei>(message.size()), nullptr, message.data());
        StopWith("a shader doesn't compile", message.data());
    }
    return shader;
}

} // namespace

Program::Program(const std::string& vertex, const std::string& fragment)
    : m_program(glCreateProgram())
{
    const GLuint vertexShader = Compiled(GL_VERTEX_SHADER, vertex);
    const GLuint fragmentShader = Compiled(GL_FRAGMENT_SHADER, fragment);
    glAttachShader(m_program, vertexShader);
    glAttachShader(m_program, fragmentShader);
    glLinkProgram(m_program);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint linked = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
    if (linked == 0)
    {
        std::array<char, 2048> message{};
        glGetProgramInfoLog(m_program, static_cast<GLsizei>(message.size()), nullptr,
                            message.data());
        StopWith("a shader doesn't link", message.data());
    }
}

Program::~Program()
{
    glDeleteProgram(m_program);
}

void Program::Use() const
{
    glUseProgram(m_program);
}

auto Program::Place(const char* name) const -> GLint
{
    return glGetUniformLocation(m_program, name);
}

void Program::Set(const char* name, float value) const
{
    glUniform1f(Place(name), value);
}

void Program::Set(const char* name, int value) const
{
    glUniform1i(Place(name), value);
}

void Program::Set(const char* name, float x, float y) const
{
    glUniform2f(Place(name), x, y);
}

void Program::Set(const char* name, Vec3 value) const
{
    glUniform3f(Place(name), value.x, value.y, value.z);
}

void Program::Set(const char* name, const Mat4& value) const
{
    glUniformMatrix4fv(Place(name), 1, GL_FALSE, value.at.data());
}

void Program::SetFace(const char* name, float left, float bottom, float right, float top) const
{
    glUniform4f(Place(name), left, bottom, right, top);
}

void ReadFloats(GLuint place, int count, int stride, int offset, bool perCopy)
{
    const auto bytes = static_cast<GLsizei>(sizeof(float));
    glEnableVertexAttribArray(place);
    glVertexAttribPointer(
        place, count, GL_FLOAT, GL_FALSE, stride * bytes,
        reinterpret_cast<const void*>(static_cast<std::intptr_t>(offset * bytes)));
    glVertexAttribDivisor(place, perCopy ? 1 : 0);
}

} // namespace gv::graphview
