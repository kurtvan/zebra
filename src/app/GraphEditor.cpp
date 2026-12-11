// The node canvas's frame: Draw runs each step in order (toolbar, scroll and zoom, the preview behind, nodes,
// wires, edits, popups, drops, keys), plus the view (fit, focus, scroll) and the stable ids of nodes, pins and
// wires. GraphEditor.hpp lists which file holds each step.

#include "app/GraphEditor.hpp"

#include "app/CanvasNodeContext.hpp"
#include "app/GraphEditorLook.hpp"
#include "app/MiniMapWidget.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "common/FitRect.hpp"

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

auto GraphEditor::OutputKey(const std::string& node) -> uint64_t
{
    return HashText("o|" + node);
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
    ed::SetCurrentEditor(canvas.context);
    StyleCanvas();
    ed::SetCurrentEditor(nullptr);
    return m_canvases.emplace(sceneId, std::move(canvas)).first->second;
}

void GraphEditor::ForgetDeletedSceneCanvases(const model::Performance& performance)
{
    if (m_canvases.size() <= performance.scenes.size() + 8)
        return;
    std::set<std::string> ids;
    for (const auto& s : performance.scenes)
        ids.insert(s.id);
    for (auto it = m_canvases.begin(); it != m_canvases.end();)
    {
        if (ids.count(it->first) == 0)
        {
            ed::DestroyEditor(it->second.context);
            it = m_canvases.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void GraphEditor::StyleCanvas()
{
    ed::Style& style = ed::GetStyle();
    style.NodePadding = ImVec4(8, 6, 8, 8);
    style.NodeRounding = kNodeRounding;
    style.NodeBorderWidth = 1.f;
    style.HoveredNodeBorderWidth = 2.f;
    style.SelectedNodeBorderWidth = 2.f;
    style.PinRounding = 4.f;
    style.LinkStrength = 80.f;
    style.Colors[ed::StyleColor_Bg] = ImVec4(0.085f, 0.09f, 0.10f, 1.f);
    style.Colors[ed::StyleColor_Grid] = ImVec4(1.f, 1.f, 1.f, 0.035f);
    style.Colors[ed::StyleColor_NodeBg] = ImVec4(0.15f, 0.155f, 0.17f, 0.97f);
    style.Colors[ed::StyleColor_NodeBorder] = ImVec4(1.f, 1.f, 1.f, 0.10f);
    style.Colors[ed::StyleColor_HovNodeBorder] = FadeColor(kAccent, 0.8f);
    style.Colors[ed::StyleColor_SelNodeBorder] = kAccent;
    style.Colors[ed::StyleColor_HovLinkBorder] = FadeColor(kAccent, 0.8f);
    style.Colors[ed::StyleColor_SelLinkBorder] = kAccent;
    style.Colors[ed::StyleColor_NodeSelRect] = FadeColor(kAccent, 0.15f);
    style.Colors[ed::StyleColor_NodeSelRectBorder] = FadeColor(kAccent, 0.5f);
    style.Colors[ed::StyleColor_PinRect] = FadeColor(kAccent, 0.25f);
    style.Colors[ed::StyleColor_PinRectBorder] = FadeColor(kAccent, 0.6f);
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
    const auto& performance = state.document->Get();
    const auto& scene = performance.scenes[static_cast<size_t>(sceneIndex)];
    const model::Graph& graph = scene.graph;
    m_graph = &graph;
    m_sceneId = scene.id;
    ForgetDeletedSceneCanvases(performance);
    Canvas& canvas = CanvasFor(scene.id);
    m_canvas = &canvas;

    DrawToolbar(state.settings, actions);
    const CanvasArea area = MeasureCanvasArea();
    const ViewInput input = ReadViewInput(state.pinch);
    const bool liveHere = state.engine != nullptr && state.engine->LiveScene() == sceneIndex;
    DrawPreviewBehind(state, liveHere, area);

    ed::SetCurrentEditor(canvas.context);
    if (m_previewBehind)
        ed::PushStyleColor(ed::StyleColor_Bg, ImVec4(0, 0, 0, 0));
    ed::Begin("graph", area.size);
    const std::optional<MiniMapFrame> miniMap = DrawCanvasContents(state, actions, sceneIndex, area, input);
    ed::End();
    SelectClickedWire();
    if (m_previewBehind)
        ed::PopStyleColor();
    ed::SetCurrentEditor(nullptr);

    if (m_previewBehind && !liveHere)
        LabelPreviewBehind(performance, *state.engine, area.origin);
    if (miniMap)
        DrawMiniMap(ImGui::GetWindowDrawList(), *miniMap);
    AcceptLibraryDrop(state, actions, sceneIndex, graph, area.origin, area.corner);
    RunKeyboardShortcuts(actions, sceneIndex, graph);
    AddChosenPreset(actions, sceneIndex);
    DrawErrors();
    canvas.frames++;
}

auto GraphEditor::DrawCanvasContents(ShellState& state, AppActions& actions, int scene, const CanvasArea& area, const ViewInput& input)
    -> std::optional<MiniMapFrame>
{
    const model::Graph& graph = *m_graph;
    MoveView(graph, area.size, input, state.pinch);
    std::optional<MiniMapFrame> miniMap; // before the nodes, so it takes the pointer from them
    if (state.settings == nullptr || state.settings->miniMap)
        miniMap = MiniMapInput(NodeRects(graph), area.origin, area.corner, m_canvas->view);
    StartCanvasFrame(state, scene);
    ApplyFocus(graph, area.size); // a row of the Nodes pane was clicked

    CanvasNodeContext context(*this, state, actions, scene);
    DrawNodes(graph, context);
    SelectDuplicatedNodes(graph);
    DrawWires(graph);
    TrackWireDrag(actions, scene, graph);
    DeleteRequestedItems(actions, scene, graph);
    SaveMovedNodes(actions, scene);
    if (std::exchange(m_arrangeRequested, false))
        Arrange(actions, scene, graph);
    ReadSelection();
    DrawPopups(context, actions, graph, scene);
    return miniMap;
}

void GraphEditor::DrawToolbar(Settings* settings, AppActions& actions)
{
    if (ImGui::SmallButton("Fit"))
        m_fitRequested = true;
    ImGui::SameLine();
    if (ImGui::SmallButton("Arrange"))
        m_arrangeRequested = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Lays out the whole scene from its wires: sources on the left, the viewport on the right. Cmd+Z undoes it.");
    ImGui::SameLine();
    ImGui::TextColored(kDim, "%.0f%%", m_zoom * 100.f);
    if (settings != nullptr)
    {
        DrawPreviewBehindSettings(*settings, actions);
        DrawMiniMapToggle(*settings, actions);
    }
    ImGui::SameLine(0.f, 16.f);
    ImGui::TextColored(kDim, "Scroll: pan.  Pinch or Cmd+scroll: zoom.  F: fit.  Right-click: add.  Delete: remove.");
}

void GraphEditor::DrawPreviewBehindSettings(Settings& settings, AppActions& actions)
{
    ImGui::SameLine(0.f, 16.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));
    if (ImGui::Checkbox("Preview behind", &settings.graphPreview))
        actions.SettingsChanged();
    ImGui::PopStyleVar();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Shows the live output behind the nodes. Dimmed further while the scene on the canvas isn't the live one.");
    if (!settings.graphPreview)
        return;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));
    float dim = settings.graphPreviewDim * 100.f;
    if (ImGui::SliderFloat("##dim", &dim, 0.f, 90.f, "dim %.0f%%"))
        settings.graphPreviewDim = dim / 100.f;
    if (ImGui::IsItemDeactivatedAfterEdit())
        actions.SettingsChanged();
    ImGui::PopStyleVar();
}

void GraphEditor::DrawMiniMapToggle(Settings& settings, AppActions& actions)
{
    ImGui::SameLine(0.f, 16.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));
    if (ImGui::Checkbox("Mini-map", &settings.miniMap))
        actions.SettingsChanged();
    ImGui::PopStyleVar();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Shows the whole graph in the canvas's corner. Click or drag on it to look there.");
}

auto GraphEditor::MeasureCanvasArea() -> CanvasArea
{
    CanvasArea area;
    area.origin = ImGui::GetCursorScreenPos();
    area.size = ImVec2(std::max(ImGui::GetContentRegionAvail().x, 50.f), std::max(ImGui::GetContentRegionAvail().y, 50.f));
    area.corner = ImVec2(area.origin.x + area.size.x, area.origin.y + area.size.y);
    m_canvasMin = area.origin;
    m_canvasMax = area.corner;
    m_hovered = ImGui::IsMouseHoveringRect(area.origin, area.corner) &&
                ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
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

void GraphEditor::DrawPreviewBehind(const ShellState& state, bool liveHere, const CanvasArea& area)
{
    const engine::Engine* engine = state.engine;
    const Settings* settings = state.settings;
    m_previewBehind = settings != nullptr && settings->graphPreview && state.preview != 0 && engine != nullptr;
    if (!m_previewBehind)
        return;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Rect fit = FitRect(engine->RenderWidth(), engine->RenderHeight(), static_cast<int>(area.size.x), static_cast<int>(area.size.y));
    const ImVec2 min(area.origin.x + static_cast<float>(fit.x), area.origin.y + static_cast<float>(fit.y));
    const ImVec2 max(min.x + static_cast<float>(fit.width), min.y + static_cast<float>(fit.height));
    draw->AddRectFilled(area.origin, area.corner, IM_COL32_BLACK);
    draw->AddImage(static_cast<ImTextureID>(state.preview), min, max, ImVec2(0, 1), ImVec2(1, 0)); // GL is bottom-up
    float dim = settings->graphPreviewDim;
    if (!liveHere)
        dim += (1.f - dim) * 0.6f; // another scene's output: mostly out of the way
    draw->AddRectFilled(area.origin, area.corner, IM_COL32(0, 0, 0, static_cast<int>(dim * 255.f)));
}

void GraphEditor::LabelPreviewBehind(const model::Performance& performance, const engine::Engine& engine, ImVec2 origin)
{
    const int live = engine.LiveScene();
    const std::string label = live >= 0 && live < static_cast<int>(performance.scenes.size())
                                  ? "Behind: live scene \"" + performance.scenes[static_cast<size_t>(live)].DisplayName() + "\""
                                  : std::string("Behind: nothing is live");
    ImGui::GetWindowDrawList()->AddText(ImVec2(origin.x + 10.f, origin.y + 8.f), ImGui::GetColorU32(kDim), label.c_str());
}

void GraphEditor::StartCanvasFrame(const ShellState& state, int scene)
{
    m_zoom = ed::GetCurrentZoom();
    m_mouseCanvas = ImGui::GetMousePos(); // inside the canvas, ImGui's mouse is in canvas coordinates
    m_pins.clear();
    m_nodeIds.clear();
    m_wires.clear();
    m_accepts.clear();
    m_bodyTooltip.clear();
    m_openNodePopup = false;

    // The preset node and video source node on screen.
    m_livePresetNode.clear();
    m_liveVideoNode.clear();

    const bool sceneIsLive = state.engine != nullptr && state.engine->LiveScene() == scene;

    if (!sceneIsLive)
        return;

    const engine::RenderProgram& live = state.engine->LiveProgram();
    m_livePresetNode = live.TopPresetNode();
    m_liveVideoNode = live.sourceNode;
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
    ImVec2 min(FLT_MAX, FLT_MAX);
    ImVec2 max(-FLT_MAX, -FLT_MAX);
    for (const auto& node : graph.nodes)
    {
        const ImVec2 extent = NodeExtent(node, NodeKey(node.id));
        min = ImVec2(std::min(min.x, node.x), std::min(min.y, node.y));
        max = ImVec2(std::max(max.x, node.x + extent.x), std::max(max.y, node.y + extent.y));
    }
    constexpr float kMargin = 40.f;
    const float width = max.x - min.x + kMargin * 2.f;
    const float height = max.y - min.y + kMargin * 2.f;
    // Fit the whole graph, but never so small that titles can't be read, nor bigger than 100%.
    const float zoom = std::clamp(std::min(size.x / width, size.y / height), 0.6f, 1.0f);
    const ImVec2 visible(size.x / zoom, size.y / zoom);
    // Centred when it fits; otherwise from the top left, where the graph starts.
    const float left = visible.x >= width ? (min.x + max.x - visible.x) * 0.5f : min.x - kMargin;
    const float top = visible.y >= height ? (min.y + max.y - visible.y) * 0.5f : min.y - kMargin;
    ed::SetViewState({ImVec2(left, top), ImVec2(left + visible.x, top + visible.y)});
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
