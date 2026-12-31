#pragma once

// The nodes' own controls in the 3D graph: buttons, lists, checkboxes and the like, drawn flat over
// the fronts of the blocks by the code that draws them in the 2D graph (nodes/NodeUi.hpp). Only
// where they can be used: elsewhere the block's own words stand in for them. A control too big for
// a block, the preset browser, opens beside it. Graph3DPane has one.

#include "app/nodes/NodeUi.hpp"
#include "graphview/Fronts.hpp"

#include <memory>
#include <optional>
#include <vector>

namespace gv::app {

class BlockContext;
struct BlockList;

/// The pane, on the screen.
struct Graph3DArea {
    ImVec2 origin{0, 0}; //!< Its top left.
    ImVec2 size{0, 0};
};

class Graph3DControls
{
public:
    Graph3DControls();
    ~Graph3DControls();

    /// The node with a control at `point`, as the last frame had them. A press there is the
    /// control's, and not the graph's.
    auto NodeAt(ImVec2 point) const -> std::optional<graphview::NodeName>;
    /// Whether something is open beside a block, which Esc closes.
    auto HasPanel() const -> bool
    {
        return m_hasPanel;
    }
    void ClosePanels()
    {
        m_closesPanels = true;
    }

    /// Draws what can be used from here, with the 3D graph's look, and tells `graph` so. What's
    /// clicked changes the show. `picked` is the selected node.
    void Draw(graphview::Graph& graph,
              const graphview::View& view,
              const graphview::Picked& picked,
              NodeContext& app,
              const Graph3DArea& pane);
    /// For when the scene isn't shown any more: closes the open list, and ends the edit of a
    /// control that was being used.
    void LetGo(NodeContext& app);

private:
    struct Place {
        graphview::NodeName node;
        ImVec2 min{}, max{};
    };
    struct Drawing; //!< What a frame is drawn with.

    void DrawOnFront(Drawing& drawing, const graphview::Front& front);
    /// Draws the control of `row` of `node`, which stands for `shown`, if it still has it.
    void DrawRow(BlockContext& context,
                 const model::Node& shown,
                 NodeContext& its,
                 graphview::Node& node,
                 int row);
    void DrawPanel(Drawing& drawing, const graphview::Front& front);
    void DrawList(BlockContext& context);

    std::vector<Place> m_places;       //!< Where the controls are.
    bool m_isUsed{false};              //!< One of them is held, or typed into.
    std::unique_ptr<BlockList> m_list; //!< The open one. Null: none.
    bool m_hasPanel{false};
    bool m_closesPanels{false};
    float m_panelHeight{0.f}; //!< In the last frame.
};

} // namespace gv::app
