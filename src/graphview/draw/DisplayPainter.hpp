#pragma once

// Puts displays (Displays.hpp) on nodes' faces as dots, each of them one big pixel.

#include "graphview/Dots.hpp"
#include "graphview/Sketch.hpp"
#include "graphview/draw/Program.hpp"

#include <vector>

namespace gv::graphview {

struct DisplayLook {
    std::vector<Mark> marks{};
    DotsPlace place{};  //!< Where it is on its node.
    float height{0.0f}; //!< Above the node's middle.
    Mat4 body{};
    float number{0.0f}; //!< Its node's block (Solid::number).
};

class DisplayPainter
{
public:
    DisplayPainter();

    /// On a Small paper that's noting surfaces, so each gets an outline like any surface. `isDark`:
    /// white on black instead of black on white.
    void Draw(const std::vector<DisplayLook>& looks, const Mat4& view, bool isDark) const;

private:
    Program m_program;
    GLuint m_empty{0};
    GLuint m_buffer{0}, m_dots{0}; //!< The texture reads the buffer.
};

} // namespace gv::graphview
