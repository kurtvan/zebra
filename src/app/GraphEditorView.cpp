// The editor view in the Graph panel (PictureEditor.hpp), in the graph's place: which picture it
// shows, its key and its switch, and the selection, which is the graph's own.

#include "app/GraphEditor.hpp"

#include "app/CanvasNodeContext.hpp"
#include "app/GraphHelp.hpp"
#include "app/Help.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"

#include <cmath>
#include <utility>

namespace gv::app {

namespace {

/// Has `source`'s picture copied out of each live frame, as `node`'s.
void CopyPicture(const engine::Engine& engine,
                 int scene,
                 const std::string& node,
                 const std::string& source)
{
    engine.ShowFinishedNodePictures();
    engine.AskForNodePictures(scene, {{.node = node, .source = source}});
}

/// Makes `picture` `node`'s own picture, copied out of each live frame, so it moves.
void ShowOnItsOwn(EditedPicture& picture,
                  const engine::Engine& engine,
                  int scene,
                  const std::string& node)
{
    CopyPicture(engine, scene, node, node);
    picture.onItsOwn = true;
    picture.seeThrough = true;
    picture.texture = engine.LastNodePicture(scene, node).texture;
    picture.note = "On its own: this picture goes into another node, or isn't on the output now.";
}

/// What the line over the picture of a scene that isn't live says.
auto DescribeStillPicture(bool onItsOwn, bool hasPicture) -> const char*
{
    if (!hasPicture)
        return "This scene isn't live. Go live with it to see its picture.";

    if (onItsOwn)
        return "On its own, as it last looked: this scene isn't live.";

    return "This scene isn't live: this is how it last looked.";
}

} // namespace

void GraphEditor::ReadEditorViewKey(ShellState& state)
{
    const ImGuiIO& io = ImGui::GetIO();
    const bool typing = io.WantTextInput;
    const bool popupOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    const bool modified = io.KeyCtrl || io.KeySuper || io.KeyAlt || io.KeyShift;
    const bool dragging = ImGui::IsAnyItemActive();
    const bool busy = typing || popupOpen || modified || dragging;

    if (state.editorView == nullptr || busy || !ImGui::IsKeyPressed(ImGuiKey_E, false))
        return;

    *state.editorView = !*state.editorView;
}

void GraphEditor::DrawEditorViewToggle(ShellState& state)
{
    if (state.editorView == nullptr)
        return;

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));
    ImGui::Checkbox("Editor view", state.editorView);
    ImGui::PopStyleVar();

    ExplainItem({.name = "Editor view",
                 .what = "Shows the picture in the graph's place, to drag placed pictures on it.",
                 .next = "Press E for it, and again for the graph.",
                 .shortcut = "E"});
    ImGui::SameLine(0.f, 16.f);
}

void GraphEditor::DrawEditorViewBar(AppActions& actions)
{
    if (ImGui::SmallButton("Fit"))
        m_fitRequested = true;

    ExplainItem(help::kEditorFit);
    ImGui::SameLine();

    ImGui::TextColored(kDim, "%.0f%%", m_pictureEditor.zoom.Zoom() * 100.f);
    ExplainItemWithOption(help::kEditorZoom);
    DrawCleanViewToggle();
    DrawFullscreenButton(actions);

    HelpLine("Drag to move. Corners: size. Edges: crop. Round handle: turn. Shift: keep its shape. "
             "Option: around the cross. Cmd: no snapping. Click again: the one behind.");
}

void GraphEditor::DrawEditorView(ShellState& state,
                                 AppActions& actions,
                                 int scene,
                                 const CanvasArea& area)
{
    const ScreenBox box{area.origin, area.corner};
    const ViewInput input = ReadViewInput(state.pinch);
    MovePictureView(input, state.pinch, box);
    SelectFocusedNode();

    CanvasNodeContext context(*this, state, actions, scene);
    const std::string selected = SelectedNode(m_sceneId);
    const EditedPicture picture = PictureToEdit(state, scene, selected, context);
    const std::string selectedNow =
        m_pictureEditor.Draw(box, picture, selected, m_cleanView.IsClean(), context);

    if (selectedNow != selected)
        SelectInEditorView(selectedNow);

    DrawErrors();
}

void GraphEditor::MovePictureView(const ViewInput& input, float pinch, const ScreenBox& area)
{
    constexpr float kPanPixelsPerStep = 40.f; // as on the graph
    constexpr float kZoomPerStep = 1.12f;
    const bool fitRequested = std::exchange(m_fitRequested, false);
    FrameZoom& zoom = m_pictureEditor.zoom;

    if (m_pictureEditor.IsDragging())
        return; // the picture would slide away under the pointer

    if (fitRequested)
        zoom.Fit();
    else if (input.scrolled && input.zoomKey)
        zoom.ZoomAt(std::pow(kZoomPerStep, input.wheel.y + input.wheel.x), input.mouse, area);
    else if (input.scrolled)
        zoom.Pan(ImVec2(input.wheel.x * kPanPixelsPerStep, input.wheel.y * kPanPixelsPerStep));
    else if (input.pinched)
        zoom.ZoomAt(pinch, input.mouse, area);
}

auto GraphEditor::PictureToEdit(const ShellState& state,
                                int scene,
                                const std::string& selected,
                                NodeContext& context) -> EditedPicture
{
    const engine::Engine* engine = state.engine;
    EditedPicture picture;
    picture.scene = m_sceneId;

    if (engine == nullptr || engine->RenderWidth() <= 0)
        return picture;

    picture.height =
        static_cast<float>(engine->RenderHeight()) / static_cast<float>(engine->RenderWidth());

    const bool isLive = engine->LiveScene() == scene;
    const bool offOutput = PictureEditor::IsOffOutput(selected, context);
    const model::Node* viewport = m_graph->Viewport();

    if (offOutput)
        ShowOnItsOwn(picture, *engine, scene, selected);
    else if (isLive)
        picture.texture = state.preview;
    else if (viewport != nullptr)
        picture.texture = engine->LastNodePicture(scene, viewport->id).texture;

    const bool showsOutput = !offOutput && viewport != nullptr;

    if (isLive && showsOutput) // kept for when it isn't live
        CopyPicture(*engine, scene, viewport->id, engine::kFinishedPicture);

    if (!isLive)
        picture.note = DescribeStillPicture(offOutput, picture.texture != 0);

    return picture;
}

// --- The selection -------------------------------------------------------------------------------

void GraphEditor::SelectInEditorView(const std::string& node)
{
    m_canvas->selectedLinks.clear();
    m_canvas->selectedNodes.clear();
    m_canvas->selectedInGroup.clear();

    if (!node.empty())
        m_canvas->selectedNodes.push_back(node);

    m_canvas->selectedInEditorView = true;
}

auto GraphEditor::SelectFocusedNode() -> bool
{
    if (m_focusNode.empty() || m_focusScene != m_sceneId)
        return false;

    SelectInEditorView(std::exchange(m_focusNode, {}));
    m_focusScene.clear();
    return true;
}

auto GraphEditor::SelectedAnywhere() const -> std::vector<graphview::NodeName>
{
    if (!m_canvas->selectedInGroup.empty())
        return m_canvas->selectedInGroup;

    std::vector<graphview::NodeName> names;
    for (const std::string& id : m_canvas->selectedNodes)
        names.push_back({.node = id});
    return names;
}

void GraphEditor::SelectAnywhere(const std::vector<graphview::NodeName>& names)
{
    SelectInEditorView({});

    for (const graphview::NodeName& name : names)
    {
        if (name.path.empty())
            m_canvas->selectedNodes.push_back(name.node);
        else
            m_canvas->selectedInGroup.push_back(name);
    }
}

} // namespace gv::app
