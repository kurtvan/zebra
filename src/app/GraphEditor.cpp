// The node canvas's frame: Draw runs each step in order (toolbar, the picture behind, scroll and
// zoom, nodes, wires, edits, popups, drops, keys), plus the view (fit, focus, scroll) and the
// stable ids of nodes, pins and wires. GraphEditor.hpp lists which file holds each step.

#include "app/GraphEditor.hpp"

#include "app/CanvasNodeContext.hpp"
#include "app/GraphEditorLook.hpp"
#include "app/GraphHelp.hpp"
#include "app/Help.hpp"
#include "app/MiniMapWidget.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "common/Profiler.hpp"

#include <imgui_node_editor.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <set>
#include <utility>

namespace ed = ax::NodeEditor;

namespace gv::app {

namespace {

/// 64-bit FNV-1a, never 0 (an invalid id for the editor).
auto HashText(const std::string& text) -> uint64_t
{
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text)
    {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash != 0 ? hash : 1;
}

/// The node's size on the canvas, or a guess before the editor has measured it.
auto NodeExtent(const model::Node& node, uint64_t key) -> ImVec2
{
    ImVec2 extent = ed::GetNodeSize(key);
    if (extent.x <= 0.f)
        extent = ImVec2(Ui(node.type).width, 120.f);
    return extent;
}

} // namespace

GraphEditor::~GraphEditor()
{
    for (auto& [id, canvas] : m_canvases)
        ed::DestroyEditor(canvas.context);
}

// --- Ids ----------------------------------------------------------------------------------------------

auto GraphEditor::NodeKey(const std::string& node) -> uint64_t
{
    return HashText("n|" + node);
}

auto GraphEditor::OutputKey(const std::string& node, int output) -> uint64_t
{
    if (output == 0)
        return HashText("o|" + node);

    return HashText("o|" + node + "|" + std::to_string(output));
}

auto GraphEditor::PinKey(const Pin& pin) -> uint64_t
{
    if (pin.output)
        return OutputKey(pin.node, pin.outputIndex);

    return InputKey(pin.node, pin.input, pin.texture);
}

auto GraphEditor::InputKey(const std::string& node, int input, const std::string& texture) -> uint64_t
{
    return HashText("i|" + node + "|" + std::to_string(input) + "|" + texture);
}

auto GraphEditor::WireKey(const model::Wire& wire) -> uint64_t
{
    return HashText("w|" + wire.toNode + "|" + std::to_string(wire.toInput) + "|" + wire.textureName);
}

// --- Canvases, one per scene --------------------------------------------------------------------------

auto GraphEditor::CanvasFor(const std::string& sceneId) -> Canvas&
{
    auto it = m_canvases.find(sceneId);
    if (it != m_canvases.end())
        return it->second;
    ed::Config config;
    config.SettingsName = nullptr; // positions are in the graph; zoom and pan aren't saved (plan §5)
    config.CustomZoomLevels.clear();
    for (float level : {0.25f, 0.35f, 0.5f, 0.6f, 0.75f, 0.9f, 1.0f, 1.25f, 1.5f, 2.0f})
        config.CustomZoomLevels.push_back(level);
    Canvas canvas;
    canvas.context = ed::CreateEditor(&config);
    return m_canvases.emplace(sceneId, std::move(canvas)).first->second;
}

void GraphEditor::ForgetDeletedSceneCanvases(const model::Performance& performance)
{
    constexpr std::size_t kSpareCanvases = 8; // so many pile up first
    if (m_canvases.size() <= performance.scenes.size() + kSpareCanvases)
        return;

    std::set<std::string> sceneIds;
    for (const model::Scene& scene : performance.scenes)
        sceneIds.insert(scene.id);

    for (auto canvas = m_canvases.begin(); canvas != m_canvases.end();)
    {
        const bool isInShow = sceneIds.contains(canvas->first);
        if (isInShow)
        {
            ++canvas;
            continue;
        }

        ed::DestroyEditor(canvas->second.context);
        m_graph3D.ForgetScene(canvas->first);
        canvas = m_canvases.erase(canvas);
    }
}

void GraphEditor::StyleCanvas()
{
    const Theme& theme = CurrentTheme();
    ed::Style& style = ed::GetStyle();
    style.NodePadding = theme.nodePadding;
    style.NodeRounding = theme.nodeRounding;
    style.NodeBorderWidth = theme.nodeBorderWidth;
    style.HoveredNodeBorderWidth = theme.nodeBorderWidthHovered;
    style.SelectedNodeBorderWidth = theme.nodeBorderWidthSelected;
    style.PinRounding = theme.pinRounding;
    style.LinkStrength = 80.f;

    // The canvas is see-through, over its picture (DrawPicture); the nodes stay solid, to be read
    // over it.
    ImVec4* colors = style.Colors;
    const ImVec4 accent = theme.accent;
    colors[ed::StyleColor_Bg] = kInvisible;
    colors[ed::StyleColor_Grid] = theme.grid;
    colors[ed::StyleColor_NodeBg] = theme.nodeBackground;
    colors[ed::StyleColor_NodeBorder] = theme.nodeBorder;
    colors[ed::StyleColor_HovNodeBorder] = FadeColor(accent, 0.8f);
    colors[ed::StyleColor_SelNodeBorder] = accent;
    colors[ed::StyleColor_HovLinkBorder] = FadeColor(accent, 0.8f);
    colors[ed::StyleColor_SelLinkBorder] = accent;
    colors[ed::StyleColor_NodeSelRect] = FadeColor(accent, 0.15f);
    colors[ed::StyleColor_NodeSelRectBorder] = FadeColor(accent, 0.5f);
    colors[ed::StyleColor_PinRect] = FadeColor(accent, 0.25f);
    colors[ed::StyleColor_PinRectBorder] = FadeColor(accent, 0.6f);
}

// --- Public -------------------------------------------------------------------------------------------

auto GraphEditor::SelectedNode(const std::string& sceneId) const -> std::string
{
    auto it = m_canvases.find(sceneId);
    if (it == m_canvases.end() || it->second.selectedNodes.size() != 1)
        return {};
    return it->second.selectedNodes.front();
}

void GraphEditor::FocusNode(const std::string& sceneId, const std::string& node)
{
    m_focusScene = sceneId;
    m_focusNode = node;
}

auto GraphEditor::TitleOf(ShellState& state, AppActions& actions, int scene, const model::Node& node) -> std::string
{
    CanvasNodeContext context(*this, state, actions, scene);
    return NodeTitle(node, context);
}

// --- The frame ----------------------------------------------------------------------------------------

void GraphEditor::Draw(ShellState& state, AppActions& actions, int sceneIndex)
{
    ForgetCanvasesOfClosedShow(state.showNumber);
    OpenSceneCanvas(state.document->Get(), sceneIndex);
    ReadCleanViewKey();
    m_editorViewShown = state.editorView != nullptr && *state.editorView;
    m_shows3D = Wants3D(state);
    DrawToolbar(state, actions);
    const CanvasArea area = MeasureCanvasArea();

    // The pane's first frame, before docking sizes it: a fit now would zoom in far too much.
    if (!area.hasRoom)
        return;

    if (m_editorViewShown)
        return DrawEditorView(state, actions, sceneIndex, area);

    const CanvasPicture picture = PictureBehindGraph(state);
    m_pictureBehind = picture.texture != 0;

    if (m_cleanView.IsClean())
        return DrawCleanView(picture, area);

    if (m_shows3D)
        return DrawIn3D(state, actions, sceneIndex, area, picture);

    DrawIn2D(state, actions, sceneIndex, area, picture);
}

void GraphEditor::DrawIn2D(ShellState& state,
                           AppActions& actions,
                           int sceneIndex,
                           const CanvasArea& area,
                           const CanvasPicture& picture)
{
    const float dim = state.settings != nullptr ? state.settings->pictureDim : kDefaultPictureDim;
    profiler::RunInZone("Graph: picture behind", [&] { DrawPicture(picture, area, dim); });
    profiler::RunInZone("Graph: canvas", [&] {
        DrawGraphOverPicture(state, actions, sceneIndex, area);
    });
    LabelPictureBehind(state, picture, sceneIndex, area.origin);

    AcceptLibraryDrop(state, actions, sceneIndex, *m_graph, area.origin, area.corner);
    RunKeyboardShortcuts(actions, sceneIndex, *m_graph);
    DrawErrors();
    m_canvas->frames++;
}

void GraphEditor::ForgetCanvasesOfClosedShow(uint64_t showNumber)
{
    if (showNumber == m_showNumber)
        return;

    for (auto& [id, canvas] : m_canvases)
        ed::DestroyEditor(canvas.context);

    m_canvases.clear();
    m_graph3D.ForgetEveryScene();
    m_canvas = nullptr;
    m_openFolds.clear();
    m_showNumber = showNumber;
}

void GraphEditor::OpenSceneCanvas(const model::Performance& performance, int scene)
{
    const auto& shown = performance.scenes[static_cast<size_t>(scene)];
    m_graph = &shown.graph;
    m_sceneId = shown.id;

    ForgetDeletedSceneCanvases(performance);
    m_canvas = &CanvasFor(shown.id);
}

void GraphEditor::DrawGraphOverPicture(ShellState& state,
                                       AppActions& actions,
                                       int scene,
                                       const CanvasArea& area)
{
    const ViewInput input = ReadViewInput(state.pinch);

    ed::SetCurrentEditor(m_canvas->context);
    StyleCanvas(); // every frame, so a changed theme shows at once
    ed::Begin("graph", area.size);
    const std::optional<MiniMapFrame> miniMap =
        DrawCanvasContents(state, actions, scene, area, input);
    ed::End();
    SelectClickedWire();
    ed::SetCurrentEditor(nullptr);

    if (!miniMap)
        return;

    DrawMiniMap(ImGui::GetWindowDrawList(), *miniMap);

    // Last, so it speaks in place of a node that lies under the map.
    const bool overMap = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                         ImGui::IsMouseHoveringRect(miniMap->map.min, miniMap->map.max);

    if (overMap)
        ExplainArea(help::kMiniMap, miniMap->map.min, miniMap->map.max);
}

auto GraphEditor::DrawCanvasContents(ShellState& state,
                                     AppActions& actions,
                                     int scene,
                                     const CanvasArea& area,
                                     const ViewInput& input) -> std::optional<MiniMapFrame>
{
    const model::Graph& graph = *m_graph;
    MoveView(graph, area.size, input, state.pinch);

    // Before the nodes, so it takes the pointer from them.
    const std::optional<MiniMapFrame> miniMap = ReadMiniMapInput(state, area);

    StartCanvasFrame(state, scene);
    ApplyFocus(graph, area.size); // a row of the Nodes pane was clicked

    CanvasNodeContext context(*this, state, actions, scene);
    PlanPreviews(state, context, scene);
    ReadNodeCosts(state, scene);
    ExplainCanvas(area);
    profiler::RunInZone("Graph: nodes", [&] { DrawNodes(graph, context); });
    SelectNodesFromEditorView();
    SelectDuplicatedNodes(graph);
    FindCarriedNode(state, scene, graph);
    profiler::RunInZone("Graph: wires", [&] { DrawWires(graph, context); });
    ExplainHoveredWire(graph, context);

    TrackWireDrag(actions, scene, graph);
    TellWireDrop(context);
    DeleteRequestedItems(actions, scene, graph);
    SaveMovedNodes(actions, scene);

    const bool arrangeRequested = std::exchange(m_arrangeRequested, false);

    if (arrangeRequested)
        Arrange(actions, scene, graph);

    ReadSelection();
    profiler::RunInZone("Graph: popups", [&] { DrawPopups(context, actions, graph, scene); });
    return miniMap;
}

auto GraphEditor::ReadMiniMapInput(const ShellState& state, const CanvasArea& area)
    -> std::optional<MiniMapFrame>
{
    const bool miniMapOn = state.settings == nullptr || state.settings->miniMap;

    if (!miniMapOn)
        return std::nullopt;

    return MiniMapInput(NodeRects(*m_graph), area.origin, area.corner, m_canvas->view);
}

void GraphEditor::DrawToolbar(ShellState& state, AppActions& actions)
{
    DrawEditorViewToggle(state);

    if (m_editorViewShown)
        return DrawEditorViewBar(actions);

    if (m_shows3D)
        return DrawToolbarFor3D(state, actions);

    Settings* settings = state.settings;
    DrawFitButton();
    DrawArrangeButton(help::kArrange);
    ImGui::TextColored(kDim, "%.0f%%", m_zoom * 100.f);
    ExplainItemWithOption(help::kGraphZoom);
    DrawDimSlider(settings, actions);
    DrawCleanViewToggle();
    DrawMiniMapToggle(settings, actions);
    DrawPreviewsToggle(settings, actions);
    DrawFullscreenButton(actions);

    HelpLine("Scroll: pan.  Pinch or Cmd+scroll: zoom.  F: fit.  Right-click: add.  "
             "Delete: remove.  Tab: clean view.");
}

void GraphEditor::DrawFitButton()
{
    if (ImGui::SmallButton("Fit"))
        m_fitRequested = true;

    ExplainItem(help::kFitGraph);
    ImGui::SameLine();
}

void GraphEditor::DrawArrangeButton(const HelpText& help)
{
    if (ImGui::SmallButton("Arrange"))
        m_arrangeRequested = true;

    ExplainItem(help);
    ImGui::SameLine();
}

void GraphEditor::DrawMiniMapToggle(Settings* settings, AppActions& actions)
{
    if (settings == nullptr)
        return;

    ImGui::SameLine(0.f, 16.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));

    if (ImGui::Checkbox("Mini-map", &settings->miniMap))
        actions.SettingsChanged();

    ImGui::PopStyleVar();
    ExplainItem(help::kMiniMapSwitch);
}

auto GraphEditor::MeasureCanvasArea() -> CanvasArea
{
    constexpr float kSmallestSide = 50.f;
    const ImVec2 available = ImGui::GetContentRegionAvail();

    CanvasArea area;
    area.origin = ImGui::GetCursorScreenPos();
    area.size = ImVec2(std::max(available.x, kSmallestSide), std::max(available.y, kSmallestSide));
    area.corner = ImVec2(area.origin.x + area.size.x, area.origin.y + area.size.y);
    area.hasRoom = available.x >= kSmallestSide && available.y >= kSmallestSide;
    m_canvasMin = area.origin;
    m_canvasMax = area.corner;

    const auto hoverFlags =
        ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem;
    const bool overCanvas = ImGui::IsMouseHoveringRect(area.origin, area.corner);
    m_hovered = overCanvas && ImGui::IsWindowHovered(hoverFlags);
    return area;
}

auto GraphEditor::ReadViewInput(float pinch) -> ViewInput
{
    // Scrolling, the Mac way: two fingers (or the wheel) pan, Cmd or Ctrl + scroll zooms at the pointer. The
    // editor's own wheel zoom is turned off by taking the wheel before it sees it.
    ImGuiIO& io = ImGui::GetIO();
    ViewInput input;
    input.wheel = ImVec2(io.MouseWheelH, io.MouseWheel);
    // The pointer on screen: once ed::Begin runs, ImGui's mouse is in canvas coordinates instead.
    input.mouse = io.MousePos;
    input.zoomKey = io.KeySuper || io.KeyCtrl;
    input.scrolled = m_hovered && (input.wheel.x != 0.f || input.wheel.y != 0.f) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    if (input.scrolled)
    {
        io.MouseWheel = 0.f;
        io.MouseWheelH = 0.f;
    }
    // Over a list inside a node (last frame's), the scroll is the list's instead.
    m_areaWheel = 0.f;
    if (input.scrolled && !input.zoomKey)
    {
        for (const auto& area : m_wheelAreas)
        {
            if (input.mouse.x >= area.left && input.mouse.x < area.right && input.mouse.y >= area.top && input.mouse.y < area.bottom)
            {
                m_areaWheel = input.wheel.y;
                input.scrolled = false;
            }
        }
    }
    m_wheelAreas.clear();
    // A trackpad pinch zooms at the pointer too; F fits, like the button, unless a text field is taking the keys.
    const bool noPopup = !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    input.pinched = m_hovered && pinch != 1.f && noPopup;
    if (m_hovered && noPopup && !io.WantTextInput && !io.KeySuper && !io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false))
        m_fitRequested = true;
    return input;
}

void GraphEditor::StartCanvasFrame(const ShellState& state, int scene)
{
    m_zoom = ed::GetCurrentZoom();
    m_mouseCanvas = ImGui::GetMousePos(); // in canvas coordinates, inside the canvas

    m_closedFoldRows.clear();
    m_pins.clear();
    m_nodeIds.clear();
    m_wires.clear();
    m_accepts.clear();
    m_bodyTooltip.clear();
    m_openNodePopup = false;

    NoteLiveNodes(state, scene);
}

void GraphEditor::NoteLiveNodes(const ShellState& state, int scene)
{
    m_livePresetNode.clear();
    m_liveVideoNodes.clear();

    const bool sceneIsLive = state.engine != nullptr && state.engine->LiveScene() == scene;

    if (!sceneIsLive)
        return;

    const engine::RenderProgram& live = state.engine->LiveProgram();
    m_livePresetNode = live.TopPresetNode();

    for (const engine::ShownVideo& video : live.videos)
        m_liveVideoNodes.insert(video.node);
}

// --- The view -----------------------------------------------------------------------------------------

void GraphEditor::MoveView(const model::Graph& graph, ImVec2 size, const ViewInput& input, float pinch)
{
    if (m_canvas->frames == 1 || m_fitRequested) // node sizes are known after the first frame
    {
        FitView(graph, size);
        m_fitRequested = false;
    }
    else if (input.scrolled)
    {
        Scroll(m_canvas->view, input.wheel, input.zoomKey, input.mouse);
    }
    else if (input.pinched)
    {
        m_canvas->view.Zoom(pinch, input.mouse);
    }
}

void GraphEditor::ApplyFocus(const model::Graph& graph, ImVec2 size)
{
    if (m_focusNode.empty() || m_focusScene != m_sceneId || m_canvas->frames < 2) // wait for the first fit
        return;
    const std::string id = std::exchange(m_focusNode, {});
    m_focusScene.clear();
    const model::Node* node = graph.Find(id);
    if (node == nullptr)
        return;
    const uint64_t key = NodeKey(id);
    const ImVec2 extent = NodeExtent(*node, key);
    const ed::ViewState view = ed::GetViewState();
    const float scale = size.x / std::max(view.VisibleMax.x - view.VisibleMin.x, 1.f); // screen pixels per canvas unit
    const ImVec2 half(size.x / scale * 0.5f, size.y / scale * 0.5f);
    const ImVec2 centre(node->x + extent.x * 0.5f, node->y + extent.y * 0.5f);
    ed::SetViewState({ImVec2(centre.x - half.x, centre.y - half.y), ImVec2(centre.x + half.x, centre.y + half.y)});
    ed::SelectNode(key);
}

void GraphEditor::Scroll(EditorView& view, ImVec2 wheel, bool zoom, ImVec2 mouse)
{
    constexpr float kPanPixelsPerStep = 40.f; //!< Screen pixels per wheel step (trackpads send fractions).
    constexpr float kZoomPerStep = 1.12f;
    if (zoom)
    {
        view.Zoom(std::pow(kZoomPerStep, wheel.y + wheel.x), mouse);
        return;
    }
    // Like scrolling a page: the canvas follows the fingers (ImGui's wheel signs, as in its own windows).
    view.Pan(ImVec2(-wheel.x * kPanPixelsPerStep, -wheel.y * kPanPixelsPerStep));
}

void GraphEditor::FitView(const model::Graph& graph, ImVec2 size)
{
    if (graph.nodes.empty())
        return;

    CanvasRect bounds{ImVec2(FLT_MAX, FLT_MAX), ImVec2(-FLT_MAX, -FLT_MAX)};

    for (const CanvasRect& node : NodeRects(graph))
    {
        bounds.min.x = std::min(bounds.min.x, node.min.x);
        bounds.min.y = std::min(bounds.min.y, node.min.y);
        bounds.max.x = std::max(bounds.max.x, node.max.x);
        bounds.max.y = std::max(bounds.max.y, node.max.y);
    }

    const model::Node* viewport = graph.Viewport();
    const model::Node& anchor = viewport != nullptr ? *viewport : graph.nodes.front();
    const ImVec2 extent = NodeExtent(anchor, NodeKey(anchor.id));
    const ImVec2 anchorCentre(anchor.x + extent.x * 0.5f, anchor.y + extent.y * 0.5f);

    const CanvasRect view = FitCanvas(bounds, size, anchorCentre);
    ed::SetViewState({view.min, view.max});
}

auto GraphEditor::NodeRects(const model::Graph& graph) -> std::vector<CanvasRect>
{
    std::vector<CanvasRect> rects;
    rects.reserve(graph.nodes.size());
    for (const auto& node : graph.nodes)
    {
        const ImVec2 extent = NodeExtent(node, NodeKey(node.id));
        rects.push_back({ImVec2(node.x, node.y), ImVec2(node.x + extent.x, node.y + extent.y)});
    }
    return rects;
}

} // namespace gv::app
