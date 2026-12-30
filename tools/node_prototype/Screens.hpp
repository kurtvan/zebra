#pragma once

// The small live pictures on nodes' faces, in ink on paper.

#include "Graph.hpp"
#include "Program.hpp"

namespace gv::prototype {

struct ScreenLook {
    Screen shows{Screen::Picture};
    Rect face{};        //!< On the node, from its centre.
    float height{0.0f}; //!< Above the node's middle.
    Mat4 body{};
    float strength{1.0f};
};

class Screens
{
public:
    Screens();

    void Begin(const Graph& graph, double seconds, const Mat4& view, GLuint picture, float shape);
    void Draw(const ScreenLook& look);

private:
    Program m_program;
    GLuint m_empty{0};
};

} // namespace gv::prototype
