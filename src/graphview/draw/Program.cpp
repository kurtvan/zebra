// Compiling and linking. See Program.hpp.

#include "graphview/draw/Program.hpp"

#include "common/metrics/GlObjects.hpp"

#include <algorithm>
#include <array>

namespace gv::graphview {

namespace {

using Message = std::array<char, 2048>;

/// Compiles one stage of `program`, and has it freed along with that.
auto AddStage(GLuint program, GLenum kind, const std::string& source) -> GLuint
{
    const std::string whole = "#version 410 core\n" + source;
    const char* text = whole.c_str();
    const GLuint shader = gl::CreateShader(kind);
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    glAttachShader(program, shader);
    gl::DeleteShader(shader);
    return shader;
}

/// What the compiler says about a stage. Empty: it compiled.
auto CompileError(GLuint shader) -> std::string
{
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != 0)
        return {};

    Message message{};
    glGetShaderInfoLog(shader, static_cast<GLsizei>(message.size()), nullptr, message.data());
    return std::string("a shader doesn't compile.\n") + message.data();
}

/// What's wrong with a whole program. Empty: it linked.
auto LinkError(GLuint program) -> std::string
{
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != 0)
        return {};

    Message message{};
    glGetProgramInfoLog(program, static_cast<GLsizei>(message.size()), nullptr, message.data());
    return std::string("its shaders don't fit together.\n") + message.data();
}

} // namespace

Program::Program(const char* draws, const std::string& vertex, const std::string& fragment)
    : m_program(gl::CreateProgram())
{
    const GLuint vertexShader = AddStage(m_program, GL_VERTEX_SHADER, vertex);
    const GLuint fragmentShader = AddStage(m_program, GL_FRAGMENT_SHADER, fragment);
    glLinkProgram(m_program);

    const std::string error = FirstProblem(
        {CompileError(vertexShader), CompileError(fragmentShader), LinkError(m_program)});
    if (error.empty())
        return;

    m_problem = std::string("The 3D graph can't draw its ") + draws + ": " + error;
    gl::DeleteProgram(m_program);
    m_program = 0;
}

Program::~Program()
{
    gl::DeleteProgram(m_program);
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

void Program::Set(const char* name, const Shade& value) const
{
    glUniform4fv(Place(name), 1, value.data());
}

void Program::Set(const char* name, const Mat4& value) const
{
    glUniformMatrix4fv(Place(name), 1, GL_FALSE, value.at.data());
}

void Program::SetFace(const char* name, float left, float bottom, float right, float top) const
{
    glUniform4f(Place(name), left, bottom, right, top);
}

auto FirstProblem(std::initializer_list<std::string> problems) -> std::string
{
    const auto* first =
        std::ranges::find_if(problems, [](const std::string& problem) { return !problem.empty(); });
    return first == problems.end() ? std::string{} : *first;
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
