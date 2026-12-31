// The 3D graph (Graph3DPane.hpp) in the canvas's place, while View > 3D Graph is on, and its
// toolbar. Its sliders and wires work. What else changes the graph is greyed until it works there.

#include "app/GraphEditor.hpp"

#include "app/CanvasNodeContext.hpp"
#include "app/GraphHelp.hpp"
#include "app/PaneHelp.hpp"
#include "app/Settings.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"

#include <utility>

namespace gv::app {

namespace {

/// Draws one of the 2D graph's controls greyed, saying so when it's pointed at. The control has to
/// be the last thing `draw` draws.
template<typename Draw>
void DrawGreyed(const HelpText& help, Draw&& draw)
{
    ImGui::BeginDisabled();
    draw();
    ImGui::EndDisabled();
    ExplainItem(help::WithNow(help, "Not in the 3D graph yet. Untick 3D Graph in the View menu to "
                                    "use it."));
}

} // namespace

auto GraphEditor::Wants3D(const ShellState& state) -> bool
{
    return state.settings != nullptr && state.settings->graph3D && state.graphArtist != nullptr;
}

void GraphEditor::DrawToolbarFor3D(ShellState& state, AppActions& actions)
{
    Settings* settings = state.settings;
    DrawFitButton();
    DrawGreyed(help::kArrange, [&] { DrawArrangeButton(); });
    DrawGreyed(help::kDim, [&] { DrawDimSlider(settings, actions); });
    DrawCleanViewToggle();
    DrawGreyed(help::kMiniMapSwitch, [&] { DrawMiniMapToggle(settings, actions); });
    DrawGreyed(help::kPreviews, [&] { DrawPreviewsToggle(settings, actions); });
    DrawFullscreenButton(actions);

    HelpLine("Drag a slider, or click it to type.  Drag from pin to pin: wire.  Scroll: move.  "
             "Pinch: zoom.  Double-click: into "
             "a group.  Esc: back.  F: fit.  "
             "R: turn all.  Right-drag: turn one.");
}

void GraphEditor::DrawIn3D(ShellState& state,
                           AppActions& actions,
                           int scene,
                           const CanvasArea& area)
{
    NoteLiveNodes(state, scene);
    SelectFocusedNode(); // a row of the Nodes pane was clicked: the Node settings pane shows it

    CanvasNodeContext context(*this, state, actions, scene);
    const Graph3DPlace place{.origin = area.origin,
                             .size = area.size,
                             .pinch = state.pinch,
                             .showsAll = std::exchange(m_fitRequested, false)};
    const bool wants2D = m_graph3D.Draw(m_sceneId, context, *state.graphArtist, place);

    if (wants2D)
    {
        state.settings->graph3D = false;
        actions.SettingsChanged();
    }

    DrawErrors();
}

} // namespace gv::app
