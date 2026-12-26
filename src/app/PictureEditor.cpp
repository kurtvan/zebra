// What the pointer does in the editor view (PictureEditor.hpp): picking a picture, dragging it by
// its handles, and turning that into edits of its node.

#include "app/PictureEditor.hpp"

#include <imgui_internal.h>

#include <algorithm>

namespace gv::app {

using model::DragPart;

namespace {

constexpr float kDragPixels = 3.f; //!< Moved less than this, a press is a click.
constexpr float kSnapPixels = 7.f; //!< How near a line a drag jumps to it.

auto OnFrame(const model::Node& node) -> const model::OnFrameDef*
{
    return model::Def(node.type).onFrame;
}

/// Whether an input of a switcher shows now: the live one's, or any when it isn't playing.
auto ShowsInputNow(NodeContext& context) -> model::ShowsInput
{
    return [&context](const model::Node& switcher, int input) {
        const auto state = context.Switcher(switcher);
        return !state || state->ShareOf(input) > 0.0;
    };
}

/// Shift, Option, and Cmd or Ctrl, as in Figma and Keynote.
struct DragKeys {
    bool even{ImGui::GetIO().KeyShift};
    bool aroundPivot{ImGui::GetIO().KeyAlt};
    bool snapsNothing{ImGui::GetIO().KeySuper || ImGui::GetIO().KeyCtrl};
};

} // namespace

auto PictureEditor::View::Find(const std::string& node) const -> const PlacedNode*
{
    const auto found = std::ranges::find(nodes, node, &PlacedNode::node);
    return found != nodes.end() ? &*found : nullptr;
}

auto PictureEditor::IsOffOutput(const std::string& selected, NodeContext& context) -> bool
{
    const model::Graph& graph = context.SceneGraph();
    const model::Node* node = graph.Find(selected);

    if (node == nullptr || OnFrame(*node) == nullptr)
        return false;

    const auto onOutput = model::PicturesOnOutput(graph, ShowsInputNow(context));
    return std::ranges::find(onOutput, selected) == onOutput.end();
}

auto PictureEditor::FindPlacedNodes(const std::string& selected,
                                    float frameHeight,
                                    NodeContext& context) -> std::vector<PlacedNode>
{
    const model::Graph& graph = context.SceneGraph();
    const model::SignalValues signals = context.Signals();
    std::vector<std::string> ids = model::PicturesOnOutput(graph, ShowsInputNow(context));

    if (std::ranges::find(ids, selected) == ids.end())
        ids.push_back(selected);

    std::vector<PlacedNode> nodes;

    for (const std::string& id : ids)
    {
        const model::Node* node = graph.Find(id);
        const model::OnFrameDef* onFrame = node != nullptr ? OnFrame(*node) : nullptr;

        if (onFrame == nullptr)
            continue;

        const model::Node now = model::ModulatedNode(graph, *node, signals);
        nodes.push_back({id, onFrame->place(*node, frameHeight), onFrame->place(now, frameHeight)});
    }

    return nodes;
}

auto PictureEditor::Draw(const ScreenBox& area,
                         const EditedPicture& picture,
                         const std::string& selected,
                         bool clean,
                         NodeContext& context) -> std::string
{
    ImGui::SetCursorScreenPos(area.min);
    ImGui::InvisibleButton("##editor-view", area.Size());
    const bool pressed = ImGui::IsItemActivated();
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    View view{area, zoom.Place(area, picture.height), picture, {}, context};
    ImGui::PushClipRect(area.min, area.max, true);
    DrawPicture(view);

    if (clean)
    {
        m_drag.reset();
        ImGui::PopClipRect();
        return selected;
    }

    view.nodes = FindPlacedNodes(selected, picture.height, context);
    std::string selectedNow = selected;

    if (pressed)
        selectedNow = Press(view, selected);
    if (m_drag && held)
        FollowPointer(view);
    if (m_drag && !held)
        selectedNow = Release(view, selectedNow);

    // One undo step a drag, like a slider's: it ends when the button is let go.
    context.EndEditIfReleased();

    const bool changed = m_drag || selectedNow != selected;

    if (changed) // shown at once
        view.nodes = FindPlacedNodes(selectedNow, picture.height, context);

    if (m_drag || hovered)
        ShapePointer(view, selectedNow);
    if (hovered && !m_drag)
        DrawHovered(view, selectedNow);

    DrawHandles(view, selectedNow);
    DrawSnapLines(view);
    DrawNote(view, selectedNow);
    ImGui::PopClipRect();
    return selectedNow;
}

// --- Picking -------------------------------------------------------------------------------------

auto PictureEditor::PickNode(const View& view, ImVec2 pointer, const std::string& selected)
    -> std::string
{
    if (view.picture.onItsOwn)
        return {};

    std::vector<model::PictureOnFrame> pictures;

    for (const PlacedNode& node : view.nodes)
        pictures.push_back({node.node, node.now});

    return model::PickPicture(pictures, view.frame.ToFrame(pointer), view.frame.Height(), selected);
}

auto PictureEditor::PartAt(const View& view, ImVec2 pointer, const std::string& selected)
    -> std::optional<DragPart>
{
    const PlacedNode* node = view.Find(selected);

    if (node == nullptr || node->placed.width <= 0.f || node->placed.height <= 0.f)
        return std::nullopt;

    const auto& parts = OnFrame(*view.context.SceneGraph().Find(selected))->parts;
    const auto handle = HandleAt(PlaceHandles(node->placed, view.frame, view.area), pointer, parts);

    if (handle)
        return handle;

    const model::FramePoint point = view.frame.ToFrame(pointer);
    const float frameHeight = view.frame.Height();
    const bool inside = model::IsOnPicture(node->placed, point, frameHeight) ||
                        model::IsOnPicture(node->now, point, frameHeight);
    return inside ? std::optional(DragPart::Inside) : std::nullopt;
}

auto PictureEditor::Press(const View& view, const std::string& selected) -> std::string
{
    const ImVec2 pointer = ImGui::GetIO().MousePos;
    const auto part = PartAt(view, pointer, selected);
    const std::string front = PickNode(view, pointer, {});
    const bool onHandle = part && *part != DragPart::Inside;

    // Picked as the one in front, it doesn't stand in the way of a picture lying over it. Picked
    // from behind another or on the graph, it does: that's the one to drag.
    const bool coveredHere = !front.empty() && front != selected && selected == m_pickedInFront;

    if (onHandle || (part && !coveredHere))
    {
        StartDrag(view, selected, *part);
        // The pivot is often where people click: the middle.
        m_drag->picksBehind = !onHandle || *part == DragPart::Pivot;
        return selected;
    }

    m_pickedInFront = front;

    if (!front.empty())
        StartDrag(view, front, DragPart::Inside);

    return front;
}

// --- Dragging ------------------------------------------------------------------------------------

void PictureEditor::StartDrag(const View& view, const std::string& node, DragPart part)
{
    m_drag = Drag{.node = node,
                  .start = view.context.SceneGraph().Find(node)->params,
                  .part = part,
                  .from = ImGui::GetIO().MousePos};
}

void PictureEditor::FollowPointer(const View& view)
{
    const model::Node* node = view.context.SceneGraph().Find(m_drag->node);
    const bool isSameNode = node != nullptr && node->params.index() == m_drag->start.index();

    if (!isSameNode)
        return m_drag.reset(); // deleted, or another scene is selected

    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        return CancelDrag(view);

    const ImVec2 pointer = ImGui::GetIO().MousePos;
    const ImVec2 from = m_drag->from;
    m_drag->moved = m_drag->moved || std::abs(pointer.x - from.x) >= kDragPixels ||
                    std::abs(pointer.y - from.y) >= kDragPixels;

    if (!m_drag->moved)
        return;

    std::vector<model::PicturePlacement> others;

    for (const PlacedNode& other : view.nodes)
    {
        if (other.node != m_drag->node && !view.picture.onItsOwn)
            others.push_back(other.placed);
    }

    const DragKeys keys;
    const model::PictureDrag drag{.part = m_drag->part,
                                  .from = view.frame.ToFrame(from),
                                  .to = view.frame.ToFrame(pointer),
                                  .even = keys.even,
                                  .aroundPivot = keys.aroundPivot};
    const auto reach = keys.snapsNothing ? model::FramePoint{} : view.frame.Reach(kSnapPixels);
    const float frameHeight = view.frame.Height();

    model::Node dragged = *node;
    dragged.params = m_drag->start;
    m_drag->snapped = OnFrame(*node)->drag(
        dragged, drag, model::LinesToSnapTo(others, frameHeight, reach), frameHeight);
    SetParams(view, dragged.params);
}

void PictureEditor::SetParams(const View& view, const model::NodeParams& params)
{
    const model::Node& node = *view.context.SceneGraph().Find(m_drag->node);

    if (node.params == params)
        return;

    const int param = model::ParamIndex(node, OnFrame(node)->param(m_drag->part));
    const char* undo = model::ParamsFor(node)[static_cast<size_t>(param)].undo;
    view.context.Edit(node, undo, "onFrame", [&](model::Node& edited) { edited.params = params; });
    ImGui::MarkItemEdited(ImGui::GetItemID()); // as a slider does, for EndEditIfReleased
}

void PictureEditor::CancelDrag(const View& view)
{
    SetParams(view, m_drag->start);
    m_drag.reset();
}

auto PictureEditor::Release(const View& view, const std::string& selected) -> std::string
{
    const Drag drag = *m_drag;
    m_drag.reset();

    if (drag.moved || !drag.picksBehind)
        return selected;

    const std::string behind = PickNode(view, drag.from, selected);
    const std::string front = PickNode(view, drag.from, {});
    m_pickedInFront = behind == front ? front : std::string();
    return behind.empty() ? selected : behind;
}

void PictureEditor::ShapePointer(const View& view, const std::string& selected) const
{
    const PlacedNode* node = view.Find(selected);

    if (node == nullptr)
        return;

    const auto part =
        m_drag ? std::optional(m_drag->part) : PartAt(view, ImGui::GetIO().MousePos, selected);

    if (part)
        ImGui::SetMouseCursor(PointerFor(*part, PlaceHandles(node->placed, view.frame, view.area)));
}

} // namespace gv::app
