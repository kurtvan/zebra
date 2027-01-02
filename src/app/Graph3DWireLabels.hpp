#pragma once

// The labels on selected wires in the 3D graph, which say what the wires carry: a number with its
// recent line, a small picture, a sound's level. They only show: a click goes to the graph under
// them. With no wire selected they do nothing at all. Graph3DPane has one.

#include "app/Graph3DControls.hpp"
#include "app/WireLabels.hpp"
#include "app/WireSource.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/Hands.hpp"
#include "graphview/PicturesSeen.hpp"
#include "graphview/ScreenPictures.hpp"

#include <vector>

namespace gv::app {

class Graph3DWireLabels
{
public:
    /// Works out what the labels of this frame say, and where they go. None while the hand has a
    /// box or a wire.
    void Plan(graphview::Hands& hands,
              const graphview::Graph& graph,
              const NodeContext& context,
              const Graph3DArea& pane,
              const RecentValues& recentOf,
              bool hasPictures);
    /// Where they are, from the pane's bottom left.
    [[nodiscard]] auto Boxes() const -> std::vector<graphview::Rect>;
    /// Adds the pictures they show to those that can be seen. The block a wire comes from has
    /// turned away, so nothing else asks for its picture.
    void AskForPictures(graphview::PicturesSeen& seen) const;
    /// Over the graph, and over its controls.
    void Draw(const graphview::ScreenPictures& pictures) const;

private:
    struct Shown {
        WireLabel label;
        WireContents contents;
        graphview::Carries carries;
        graphview::Rect box{};
    };

    void AddShown(const std::vector<graphview::WireSeen>& wires,
                  const graphview::Graph& graph,
                  int level,
                  const NodeContext& context,
                  const ValuesNow& now);
    void Place(const graphview::WireWays& ways, const graphview::Graph& graph, int level);

    void DrawLabel(const Shown& shown, const graphview::ScreenPicture& picture) const;

    std::vector<Shown> m_shown;
    Graph3DArea m_pane;
};

} // namespace gv::app
