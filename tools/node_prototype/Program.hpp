#pragma once

// One OpenGL shader program for the prototype, with its uniforms set by name.

#include "Space.hpp"

#include <OpenGL/gl3.h>

#include <string>

namespace gv::prototype {

/// Ink and paper: the only two colours besides the wires'.
inline constexpr Vec3 kInk{0.063f, 0.082f, 0.106f};
inline constexpr Vec3 kPaper{0.973f, 0.980f, 0.984f};

class Program
{
public:
    /// Stops the prototype with the compiler's message if a shader doesn't compile.
    Program(const std::string& vertex, const std::string& fragment);
    ~Program();
    Program(const Program&) = delete;
    auto operator=(const Program&) -> Program& = delete;

    void Use() const;
    void Set(const char* name, float value) const;
    void Set(const char* name, int value) const;
    void Set(const char* name, float x, float y) const;
    void Set(const char* name, Vec3 value) const;
    void Set(const char* name, const Mat4& value) const;
    void SetFace(const char* name, float left, float bottom, float right, float top) const;

private:
    auto Place(const char* name) const -> GLint;

    GLuint m_program{0};
};

/// Tells OpenGL the bound buffer holds `count` floats of vertex input `place`, `offset` floats into
/// each record of `stride` floats. `perCopy`: it moves on once a copy, not once a corner.
void ReadFloats(GLuint place, int count, int stride, int offset, bool perCopy);

} // namespace gv::prototype
