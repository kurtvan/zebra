#pragma once

// Wires as soft coloured tubes through the same cartoon shading, with the signal seen running along
// them.

#include "Solids.hpp"

namespace gv::prototype {

/// One wire: a curve through four points, and how thick and what colour it is. Plain floats.
struct Tube {
    Vec3 start{};
    float thickness{4.0f};
    Vec3 leaves{};
    float pulse{0.0f}; //!< How much the beat swells it, 0..1.
    Vec3 arrives{};
    float ran{0.0f}; //!< How far along the last pulse is, 0..1.
    Vec3 end{};
    float spare{0.0f};
    Vec3 colour{};
    float spareToo{0.0f};
};

class Wires
{
public:
    Wires();

    void Draw(const std::vector<Tube>& tubes, Stage stage, const Sheet& sheet);

private:
    Program m_program;
    GLuint m_shape{0}, m_corners{0}, m_order{0}, m_copies{0};
    GLsizei m_orderCount{0};
};

} // namespace gv::prototype
