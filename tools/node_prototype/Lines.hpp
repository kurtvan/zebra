#pragma once

// Square wires: flat straight lines that are the same number of pixels wide wherever they are.

#include "Program.hpp"

#include <vector>

namespace gv::prototype {

/// One straight piece. Plain floats, as the shader reads them.
struct Line {
    Vec3 from{};
    float width{2.0f}; //!< In pixels.
    Vec3 to{};
    float spare{0.0f};
    Vec3 colour{};
    float spareToo{0.0f};
};

class Lines
{
public:
    Lines();

    /// `isPixelled`: exactly `width` pixels in every row or column it crosses, so no gaps and no
    /// lumps.
    void Draw(const std::vector<Line>& lines,
              const Mat4& view,
              float width,
              float height,
              bool isPixelled);

private:
    Program m_program;
    GLuint m_shape{0}, m_copies{0};
};

} // namespace gv::prototype
