#pragma once

// The nodes' own controls in the 3D graph: buttons, lists, checkboxes and the like, drawn flat over
// the fronts of the blocks by the code that draws them in the 2D graph (nodes/NodeUi.hpp). Only
// where they can be used: elsewhere the block's own words stand in for them. A control too big for
// a block, the preset browser, opens beside it. By what's selected there's a bar, with what can be
// done with it. Graph3DPane has one.

#include "app/BlockContext.hpp"
#include "graphview/Fronts.hpp"
#include "graphview/Hands.hpp"

#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace gv::app {

/// The pane, on the screen.
struct Graph3DArea {
    ImVec2 origin{0, 0}; //!< Its top left.
    ImVec2 size{0, 0};
    /// The labels on wires, from its bottom left: the bar goes beside them too.
    std::vector<graphview::Rect> labels{};
};

class Graph3DControls
{
public:
    /// The node with a control at `point`, as the last frame had them. A press there is the
    /// control's, and not the graph's.
    auto NodeAt(ImVec2 point) const -> std::optional<graphview::NodeName>;
    /// Whether the bar was there in the last frame.
    auto IsOnBar(ImVec2 point) const -> bool;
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
    /// clicked changes the show. `hands` say what's selected.
    void Draw(graphview::Graph& graph,
              const graphview::View& view,
              const graphview::Hands& hands,
              NodeContext& app,
              const Graph3DArea& pane);
    /// The button of the bar that was pressed since the last time.
    auto TakePressed() -> std::optional<graphview::PickedAct>
    {
        return std::exchange(m_pressed, std::nullopt);
    }
    /// For when the scene isn't shown any more: closes the open list, forgets a press on the bar,
    /// and ends the edit of a control that was being used.
    void LetGo(NodeContext& app);

private:
    struct Place {
        graphview::NodeName node;
        ImVec2 min{}, max{};
    };
    struct Shot;
    struct Drawing; //!< What a frame is drawn with.
    struct Shown;

    void DrawOnFront(Drawing& drawing, const graphview::Front& front);
    /// Draws the control of `row` of `node`, which stands for `shown`, if it still has it.
    void DrawRow(BlockContext& context, const Shown& shown, graphview::Node& node, int row);
    /// Draws the control that stays in reach of a selected block that's small from here, at its
    /// usual size.
    void DrawInReach(Drawing& drawing, const graphview::Front& front);
    static void PlanBar(Shot& shot, const graphview::Hands& hands, const model::Graph& scene);
    /// Draws the bar beside what's selected: what `drawRow` draws, and under it the buttons.
    /// Returns where, from the pane's bottom left.
    auto DrawBar(const Shot& shot, const std::function<void()>& drawRow) -> graphview::Rect;
    /// `beside`: what it mustn't cover, from the pane's bottom left.
    void DrawPanel(Drawing& drawing, const graphview::Front& front, const graphview::Rect& beside);
    void DrawList(BlockContext& context);
    void DrawAll(Drawing& drawing, const std::vector<graphview::Front>& fronts);
    auto HasAnythingToDraw(const Shot& shot, const std::vector<graphview::Front>& fronts) const
        -> bool;

    std::vector<Place> m_places;     //!< Where the controls are.
    bool m_isUsed{false};            //!< One of them is held, or typed into.
    std::optional<BlockList> m_list; //!< The open one.
    bool m_hasPanel{false};
    bool m_closesPanels{false};
    float m_panelHeight{0.f}; //!< In the last frame.
    ImVec2 m_barSize{0, 0};   //!< In the last frame.
    ImVec2 m_barAt{0, 0};     //!< Its top left, on the screen.
    bool m_hasBar{false};
    std::optional<graphview::PickedAct> m_pressed; //!< On the bar.
};

} // namespace gv::app
