#pragma once

// One OpenGL shader program, with its uniforms set by name.

#include "graphview/ScreenPictures.hpp"
#include "graphview/Space.hpp"

#include <OpenGL/gl3.h>

#include <initializer_list>
#include <string>

namespace gv::graphview {

/// Ink and paper: the only two colours besides the wires'.
inline constexpr Vec3 kInk{0.063f, 0.082f, 0.106f};
inline constexpr Vec3 kPaper{0.973f, 0.980f, 0.984f};

class Program
{
public:
    /// `draws` is what it's for, in plain words: "wires", say.
    Program(const char* draws, const std::string& vertex, const std::string& fragment);
    ~Program();
    Program(const Program&) = delete;
    auto operator=(const Program&) -> Program& = delete;

    /// Why it can't draw, in plain words and then the compiler's. Empty: it can.
    auto Problem() const -> const std::string&
    {
        return m_problem;
    }

    void Use() const;
    void Set(const char* name, float value) const;
    void Set(const char* name, int value) const;
    void Set(const char* name, float x, float y) const;
    void Set(const char* name, Vec3 value) const;
    void Set(const char* name, const Shade& value) const;
    void Set(const char* name, const Mat4& value) const;
    void SetFace(const char* name, float left, float bottom, float right, float top) const;

private:
    auto Place(const char* name) const -> GLint;

    GLuint m_program{0}; //!< 0 if there's a problem.
    std::string m_problem{};
};

/// The first that isn't empty, if any.
auto FirstProblem(std::initializer_list<std::string> problems) -> std::string;

/// Tells OpenGL the bound buffer holds `count` floats of vertex input `place`, `offset` floats into
/// each record of `stride` floats. `perCopy`: it moves on once a copy, not once a corner.
void ReadFloats(GLuint place, int count, int stride, int offset, bool perCopy);

} // namespace gv::graphview
