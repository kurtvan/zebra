// The 3D graph (Graph3DPane.hpp) in the canvas's place, while View > 3D Graph is on, and its
// toolbar. Adding, selecting, nodes, sliders and wires work. What else changes the graph is greyed
// until it does.

#include "app/GraphEditor.hpp"

#include "app/BlockRows.hpp"
#include "app/CanvasNodeContext.hpp"
#include "app/Graph3DBackdrop.hpp"
#include "app/GraphHelp.hpp"
#include "app/PaneHelp.hpp"
#include "app/Settings.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "engine/Engine.hpp"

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

void Leave3D(Settings& settings, AppActions& actions)
{
    settings.graph3D = false;
    actions.SettingsChanged();
}

/// The canvas's, where there's no canvas: places are the screen's already.
class BlocksNodeContext final : public CanvasNodeContext
{
public:
    BlocksNodeContext(GraphEditor& editor,
                      ShellState& state,
                      AppActions& actions,
                      int scene,
                      const ScreenRect& pane)
        : CanvasNodeContext(editor, state, actions, scene)
        , m_pane(pane)
    {
    }

protected:
    auto ToScreen(ImVec2 point) const -> ImVec2 override
    {
        return point;
    }
    auto VisibleArea() const -> ScreenRect override
    {
        return m_pane;
    }

private:
    ScreenRect m_pane;
};

} // namespace

auto GraphEditor::Wants3D(const ShellState& state) -> bool
{
    return state.settings != nullptr && state.settings->graph3D && state.graphArtist != nullptr;
}

void GraphEditor::DrawToolbarFor3D(ShellState& state, AppActions& actions)
{
    Settings* settings = state.settings;
    DrawFitButton();
    DrawArrangeButton(help::kArrangeIn3D);
    DrawDimSlider(settings, actions);
    DrawCleanViewToggle();
    DrawGreyed(help::kMiniMapSwitch, [&] { DrawMiniMapToggle(settings, actions); });
    DrawPreviewsToggle(settings, actions);
    DrawFullscreenButton(actions);

    HelpLine(
        "Right-click: add, or a node's or wire's menu.  Click a node: its settings.  Shift-click "
        "or drag a box: select several, with Option only wires.  Option-click a wire: remove it.  "
        "Backspace: delete.  Cmd+D: duplicate.  Cmd+G: group, with Shift ungroup.  Cmd+A: all.  "
        "Tab: clean view.  E: editor view.  "
        "Drag a node by its title, onto a wire to go in between.  Drag a slider, or "
        "from pin to pin to wire.  "
        "Click a slider: type.  Scroll, or Space and drag: move.  Pinch: zoom.  Double-click: into "
        "a group.  Esc: back.  F: fit, or centre the selection, with Shift "
        "close up.  R: turn all.  Right-drag: turn one.  H: hide the sliders on all blocks, or "
        "show "
        "them.");
}

auto GraphEditor::ScreensOnBlocks(const ShellState& state) const -> BlockScreens
{
    BlockScreens screens{.areOn = state.settings == nullptr || state.settings->nodePreviews,
                         .leaveRoomForControls = true};
    screens.hideSliders = state.settings != nullptr && state.settings->hidesSliders;
    screens.heightsOf = [this](const std::string& node) {
        return m_graph3DPreviews.HeightsOf(node);
    };

    const engine::Engine* engine = state.engine;
    const bool hasSize =
        engine != nullptr && engine->RenderWidth() > 0 && engine->RenderHeight() > 0;

    if (hasSize)
        screens.pictureShape =
            static_cast<float>(engine->RenderWidth()) / static_cast<float>(engine->RenderHeight());

    return screens;
}

void GraphEditor::HideSlidersOnAll(bool hides, Settings& settings, AppActions& actions)
{
    ForgetSlidersButtons(m_openFolds);
    settings.hidesSliders = hides;
    actions.SettingsChanged();
}

auto GraphEditor::Draw3DSelecting(ShellState& state, NodeContext& context, Graph3DPlace place)
    -> bool
{
    place.showsSelected = SelectFocusedNode();
    const std::vector<graphview::NodeName> before = SelectedAnywhere();
    std::vector<graphview::NodeName> selected = before;
    place.selected = &selected;

    const bool wants2D = m_graph3D.Draw(m_sceneId, context, *state.graphArtist, place);

    if (selected != before)
        SelectAnywhere(selected);

    return wants2D;
}

auto GraphEditor::PicturesOfBlocks(const ShellState& state,
                                   NodeContext& context,
                                   int scene,
                                   const ScreenRect& pane) -> BlockPictures
{
    return [this, &state, &context, scene, pane](const graphview::PicturesSeen& seen) {
        const BlockPicturesFrom from{.frame = MakePreviewFrame(state, context, scene),
                                     .engine = state.engine,
                                     .scene = scene,
                                     .context = context,
                                     .pane = pane};
        return m_graph3DPreviews.Show(seen, from);
    };
}

void GraphEditor::DrawIn3D(ShellState& state,
                           AppActions& actions,
                           int scene,
                           const CanvasArea& area,
                           const CanvasPicture& picture)
{
    constexpr float kLabelRoom = 36.f; // at the bottom: the trail's at the top
    NoteLiveNodes(state, scene);

    const ScreenRect pane{area.origin.x, area.origin.y, area.corner.x, area.corner.y};
    BlocksNodeContext context(*this, state, actions, scene, pane);
    m_graph3DPreviews.RecordSignals(MakePreviewFrame(state, context, scene)); // for the displays

    const auto picturesOf = PicturesOfBlocks(state, context, scene, pane);
    const auto hideSliders = [&](bool hides) { HideSlidersOnAll(hides, *state.settings, actions); };
    const float dim = state.settings != nullptr ? state.settings->pictureDim : kDefaultPictureDim;
    const LivePicture live{picture.texture, picture.width, picture.height};
    const Graph3DPlace place{.origin = area.origin,
                             .size = area.size,
                             .pinch = state.pinch,
                             .showsAll = std::exchange(m_fitRequested, false),
                             .arranges = std::exchange(m_arrangeRequested, false),
                             .behind = MakeBackdrop(live, area.size, dim),
                             .screens = ScreensOnBlocks(state),
                             .hideSlidersOnAll = hideSliders,
                             .picturesOf = picturesOf,
                             .recentOf = [this](const std::string& node, int output) {
                                 return m_graph3DPreviews.RecentOf(node, output);
                             }};
    if (Draw3DSelecting(state, context, place))
        Leave3D(*state.settings, actions);

    LabelPictureBehind(state, picture, scene, {area.origin.x, area.corner.y - kLabelRoom});
    DrawErrors();
}

} // namespace gv::app
