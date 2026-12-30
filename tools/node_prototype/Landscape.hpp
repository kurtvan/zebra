#pragma once

// The scene's own picture: a landscape flown over, drawn in greys. It reads the graph's settings,
// so moving a slider on any node, at any level, shows behind the graph at once.

#include "Graph.hpp"
#include "Program.hpp"

namespace gv::prototype {

class Landscape
{
public:
    Landscape();

    /// Draws this frame. Nothing about it depends on the style: it's the scene's own picture.
    void Draw(const Graph& graph, float seconds, int width, int height);
    /// Fills the window with it, paled so nodes stand out.
    void FillWindow() const;

    auto Picture() const -> GLuint
    {
        return m_picture;
    }
    /// The same, paled as the window shows it.
    auto Paled() const -> GLuint
    {
        return m_paled;
    }

private:
    void Resize(int width, int height);
    void SetGround(const Program& program, const Graph& graph) const;

    Program m_measure; //!< How far away the ground is, in a small picture: a start for m_draw.
    Program m_draw, m_copy;
    GLuint m_empty{0};
    GLuint m_random{0}; //!< The numbers the ground is made from.
    GLuint m_distanceTarget{0}, m_distance{0};
    GLuint m_target{0}, m_picture{0}, m_paledTarget{0}, m_paled{0};
    int m_width{0}, m_height{0};
    float m_flown{0.0f};
};

} // namespace gv::prototype
