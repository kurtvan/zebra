#pragma once

// Draws the graph's shapes: every level that can be seen, outermost first, each inside a hollow in
// the one before. The text on them is NodeText's.

#include "Blocks.hpp"
#include "DisplayPainter.hpp"
#include "Drawing.hpp"
#include "Figures.hpp"
#include "Lines.hpp"
#include "Paper.hpp"
#include "Route.hpp"
#include "Screens.hpp"
#include "Solids.hpp"
#include "Wires.hpp"

#include <vector>

namespace gv::prototype {

class GraphPicture
{
public:
    /// Draws them on `paper`: all of it, or in big pixels all but what the little screens show.
    void DrawShapes(const Drawing& drawing, const Paper& paper);
    /// Fills in the little screens at full size, once `small` has been enlarged this many times.
    void FillScreens(const Drawing& drawing, const Paper& small, int times);

private:
    /// A level's square wires, kept until something on it moves.
    struct RoutedLevel {
        std::vector<WireEnds> wires{};
        std::vector<Rect> nodes{};
        std::vector<Way> ways{};
    };

    void GatherLevel(const Drawing& drawing, const PlacedLevel& level);
    void GatherNode(const Drawing& drawing, const PlacedLevel& level, const PlacedNode& placed);
    void GatherSliders(const Drawing& drawing,
                       const Node& node,
                       const PlacedNode& placed,
                       bool isPicked);
    void GatherPins(const Drawing& drawing, const PlacedLevel& level, const PlacedNode& placed);
    void GatherWires(const Drawing& drawing, const PlacedLevel& level);
    void GatherTube(const Drawing& drawing, const PlacedLevel& level, const Wire& wire);
    void GatherLines(const Drawing& drawing,
                     const PlacedLevel& level,
                     const Wire& wire,
                     const std::vector<Piece>& pieces);
    void GatherWireInHand(const Drawing& drawing, const PlacedLevel& level, const WireInHand& held);
    void GatherTagLines(const Drawing& drawing, const PlacedLevel& level);
    void AddLine(const PlacedLevel& level, const Piece& piece, float width, Vec3 colour);
    auto RouteLevel(const Drawing& drawing, const PlacedLevel& level) -> const RoutedLevel&;
    void AddBlock(const Solid& block);
    void DrawLevel(const Drawing& drawing, const PlacedLevel& level, int depth, const Paper& paper);
    void DrawShadows(const Sheet& sheet, int depth);
    void GatherScreen(const Drawing& drawing, const PlacedLevel& level, const PlacedNode& placed);
    void GatherDisplay(const Drawing& drawing, const ScreenShown& shown, const ScreenLook& on);

    Solids m_solids;
    Wires m_wires;
    Lines m_wireLines;
    Screens m_screens;
    DisplayPainter m_displays;
    std::vector<Solid> m_blocks{};
    std::vector<Tube> m_tubes{};
    std::vector<Line> m_lines{};
    std::vector<DisplayLook> m_displayLooks{}; //!< This level's.
    std::vector<ScreenLook> m_looks{};         //!< This level's.
    std::vector<ScreenLook> m_allLooks{};      //!< Every level's so far.
    int m_numbered{0};                         //!< Blocks numbered so far this frame.
    std::vector<RoutedLevel> m_routed{};
};

} // namespace gv::prototype
