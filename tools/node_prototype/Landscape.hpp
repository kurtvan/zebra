#pragma once

// The scene's own picture: a landscape flown over, drawn in greys. It reads the graph's settings,
// so moving a slider on any node, at any level, shows behind the graph at once.

#include "graphview/Graph.hpp"
#include "graphview/draw/Program.hpp"

namespace gv::prototype {

class Landscape
{
public:
    Landscape();

    /// As Program's.
    auto Problem() const -> std::string
    {
        return graphview::FirstProblem({m_measure.Problem(), m_draw.Problem(), m_copy.Problem()});
    }

    /// Draws this frame: the scene's own picture, and that one paled.
    void Draw(const graphview::Graph& graph, float seconds, int width, int height);

    /// With mipmaps, as nodes show it small.
    auto Picture() const -> GLuint
    {
        return m_picture;
    }
    /// To lie behind the graph: nodes stand out on it.
    auto Paled() const -> GLuint
    {
        return m_paled;
    }

private:
    void Resize(int width, int height);
    void SetGround(const graphview::Program& program, const graphview::Graph& graph) const;

    /// How far away the ground is, in a small picture: a start for m_draw.
    graphview::Program m_measure;
    graphview::Program m_draw, m_copy;
    GLuint m_empty{0};
    GLuint m_random{0}; //!< The numbers the ground is made from.
    GLuint m_distanceTarget{0}, m_distance{0};
    GLuint m_target{0}, m_picture{0}, m_paledTarget{0}, m_paled{0};
    int m_width{0}, m_height{0};
    float m_flown{0.0f};
};

} // namespace gv::prototype
