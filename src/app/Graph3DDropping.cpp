// Dropping files on the 3D graph. See Graph3DDropping.hpp.

#include "app/Graph3DDropping.hpp"

#include "app/Graph3DAdding.hpp"
#include "app/Help.hpp"
#include "app/MediaDrops.hpp"
#include "app/Widgets.hpp"
#include "library/LibraryPane.hpp"
#include "model/Groups.hpp"

#include <imgui_internal.h>

#include <utility>

namespace gv::app {

using graphview::CanvasPlace;
using graphview::NodeName;

namespace {

using Files = std::vector<std::filesystem::path>;

auto PointerIn(const DropTarget& target, ImVec2 onScreen) -> graphview::Pointer
{
    return {onScreen.x - target.origin.x, target.origin.y + target.size.y - onScreen.y};
}

/// Round a box in the pane, square and thin like the graph's own lines.
void Outline(const graphview::Rect& box, const DropTarget& target)
{
    constexpr float kLine = 2.f;
    const float bottom = target.origin.y + target.size.y;
    const ImVec2 corner(target.origin.x + target.size.x, bottom);
    const ImVec2 from(target.origin.x + box.left, bottom - box.top);
    const ImVec2 to(target.origin.x + box.right, bottom - box.bottom);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(target.origin, corner, true);
    draw->AddRect(from, to, ImGui::GetColorU32(kGreen), 0.f, ImDrawFlags_None, kLine);
    draw->PopClipRect();
}

/// `files` has to outlive it.
auto AddsFiles(const Files& files) -> AddToLevel
{
    return [&files](model::Graph& level, CanvasPlace at) {
        const std::vector<std::string> added = AddDroppedFiles(level, files, at.x, at.y);
        return added.empty() ? std::string() : added.front();
    };
}

/// How many of them make a node of their own.
auto CountNodes(const Files& files) -> std::size_t
{
    model::Graph nothing;
    return AddDroppedFiles(nothing, files, 0.f, 0.f).size();
}

/// Whether node `name` plays files of `file`'s kind, so that it would play this one instead.
auto PlaysSuch(const NodeName& name, const std::filesystem::path& file, const model::Graph& scene)
    -> bool
{
    const model::Graph* level = model::GraphInside(scene, name.path);
    const model::Node* node = level != nullptr ? level->Find(name.node) : nullptr;
    if (node == nullptr)
        return false;

    model::Graph alone;
    alone.nodes.push_back(*node);
    return library::UseMediaFile(alone, name.node, file);
}

void ChangeFile(const NodeName& name, const std::filesystem::path& file, NodeContext& app)
{
    const model::Graph& level = *model::GraphInside(app.SceneGraph(), name.path);
    const std::string label = ChangeFileLabel(level.Find(name.node)->type);
    const auto change = [&](model::Graph& scene) {
        library::UseMediaFile(*model::GraphInside(scene, name.path), name.node, file);
    };
    app.EditGraph(change, label.c_str());
}

/// A file dragged from the Library over the pane.
struct Dragged {
    std::filesystem::path file;
    bool isLetGo{false}; //!< In this frame.
};

auto DraggedOver(const DropTarget& target) -> std::optional<Dragged>
{
    constexpr ImGuiDragDropFlags kFlags =
        ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
    const ImRect pane(target.origin,
                      ImVec2(target.origin.x + target.size.x, target.origin.y + target.size.y));
    if (!ImGui::BeginDragDropTargetCustom(pane, ImGui::GetID("drop-in-3d")))
        return std::nullopt;

    std::optional<Dragged> dragged;
    for (const char* kind : kMediaDragPayloads)
    {
        const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kind, kFlags);
        if (payload != nullptr)
            dragged = Dragged{static_cast<const char*>(payload->Data), payload->IsDelivery()};
    }
    ImGui::EndDragDropTarget();
    return dragged;
}

/// Over a node that plays such files.
void DragOverNode(const NodeName& name,
                  const Dragged& dragged,
                  const graphview::Hands& hands,
                  NodeContext& app,
                  const DropTarget& target)
{
    if (dragged.isLetGo)
        return ChangeFile(name, dragged.file, app);

    const std::optional<graphview::Rect> box = hands.BoxOf(name);
    if (box)
        Outline(*box, target);

    const std::string file = dragged.file.stem().string();
    ShowTip("Let go to use %s here instead.", file.c_str());
}

} // namespace

void Graph3DDropping::TakeFiles(std::string scene,
                                std::vector<std::filesystem::path> files,
                                ImVec2 at)
{
    m_scene = std::move(scene);
    m_files = std::move(files);
    m_at = at;
}

auto Graph3DDropping::AddTaken(const graphview::Hands& hands,
                               NodeContext& app,
                               const DropTarget& target) -> std::optional<NodeName>
{
    const Files files = std::exchange(m_files, {});
    if (m_scene != target.scene)
        return std::nullopt;

    const AddToLevel add = AddsFiles(files);
    const Landing landing =
        FindLanding(hands.GroundAt(PointerIn(target, m_at)), add, app, target.screens);
    return AddThere(landing, add, DropLabel(CountNodes(files)), app);
}

auto Graph3DDropping::Draw(const graphview::Hands& hands,
                           NodeContext& app,
                           const DropTarget& target) -> std::optional<NodeName>
{
    if (!m_files.empty())
        return AddTaken(hands, app, target);

    const std::optional<Dragged> dragged = DraggedOver(target);
    if (!dragged)
        return std::nullopt;

    const graphview::Pointer pointer = PointerIn(target, ImGui::GetMousePos());
    const std::optional<NodeName> under = hands.NodeAt(pointer);
    if (under && PlaysSuch(*under, dragged->file, app.SceneGraph()))
    {
        DragOverNode(*under, *dragged, hands, app, target);
        return std::nullopt;
    }

    const Files files{dragged->file};
    const AddToLevel add = AddsFiles(files);
    const Landing landing = FindLanding(hands.GroundAt(pointer), add, app, target.screens);
    if (dragged->isLetGo)
        return AddThere(landing, add, DropLabel(files.size()), app);

    for (const graphview::Rect& box : landing.boxes)
        Outline(hands.BoxInWindow(box), target);
    return std::nullopt;
}

} // namespace gv::app
