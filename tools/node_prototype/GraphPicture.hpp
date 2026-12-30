#pragma once

// Draws the graph: every level that can be seen, outermost first, each inside a hollow in the one before.

#include "Lettering.hpp"
#include "Places.hpp"
#include "Screens.hpp"
#include "Solids.hpp"
#include "Wires.hpp"

namespace gv::prototype {

/// What the graph is drawn onto and how it's seen, for one frame.
struct Drawing {
    const Graph& graph;
    const View& view;
    const std::vector<PlacedLevel>& placed;
    Picked picked{};
    double seconds{0.0};
    float width{1.0f}, height{1.0f}; //!< In pixels.
    float line{1.5f};                //!< The outlines' width, in pixels.
    GLuint picture{0};               //!< The scene's picture, for nodes that show it.
    GLuint paled{0};                 //!< The same as it is behind the graph.
};

class GraphPicture
{
public:
    explicit GraphPicture(Lettering& lettering);

    void Draw(const Drawing& drawing);

private:
    void GatherLevel(const Drawing& drawing, const PlacedLevel& level);
    void GatherNode(const Drawing& drawing, const PlacedLevel& level, const PlacedNode& placed);
    void GatherSliders(const Drawing& drawing,
                       const Node& node,
                       const PlacedNode& placed,
                       bool isPicked);
    void GatherPins(const Level& level, const Node& node, const PlacedNode& placed);
    void GatherWires(const Drawing& drawing, const PlacedLevel& level);
    void DrawShapes(const Drawing& drawing, const PlacedLevel& level, int depth);
    void DrawFaces(const Drawing& drawing, const PlacedLevel& level);
    void
    WriteFace(const Drawing& drawing, const Node& node, const PlacedNode& placed, bool isPicked);
    void WriteSides(const Node& node, const PlacedNode& placed);

    Solids m_solids;
    Wires m_wires;
    Screens m_screens;
    Lettering& m_lettering;
    std::vector<Solid> m_blocks{};
    std::vector<Tube> m_tubes{};
};

auto ColourOf(Carries carries) -> Vec3;

} // namespace gv::prototype
