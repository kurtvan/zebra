#pragma once

// Wires: flat straight lines that are the same number of pixels wide wherever they are.

#include "graphview/draw/Owned.hpp"
#include "graphview/draw/Program.hpp"

#include <vector>

namespace gv::graphview {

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

    /// As Program's.
    auto Problem() const -> const std::string&
    {
        return m_program.Problem();
    }

    /// Exactly `width` pixels in every row or column a line crosses, so no gaps and no lumps.
    void Draw(const std::vector<Line>& lines, const Mat4& view, float width, float height);

private:
    Program m_program;
    OwnedVertexArray m_shape;
    OwnedBuffer m_copies;
};

} // namespace gv::graphview
