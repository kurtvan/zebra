// The Timeline pane's scene cues: a row of markers under the ruler, each saying "show this scene from here".
// Add one at the playhead or by dropping a scene from the Scenes list; drag one to move it; right-click it to
// pick its scene or delete it. Playing the timeline follows them (App::CutToCuedScene).

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/Shell.hpp"
#include "app/TimelinePane.hpp"
#include "app/Widgets.hpp"

#include <imgui_internal.h>

#include <algorithm>

namespace gv::app {

namespace {

constexpr double kCueReach = 90.0; //!< How far right of its time a cue's flag and label reach, in pixels.

/// The scene's name, or a plain warning when the cue points at a scene that isn't in the show.
auto CueLabel(const model::Performance& performance, const model::SceneCue& cue) -> std::string
{
    const int scene = performance.SceneIndex(cue.sceneId);
    return scene >= 0 ? performance.scenes[static_cast<size_t>(scene)].DisplayName() : "(missing scene)";
}

/// Lists the show's scenes as menu items, ticking `ticked`, each explained by `help`. Returns the
/// index of the one picked, or -1.
auto PickSceneMenu(const model::Performance& performance,
                   const std::string& ticked,
                   const HelpText& help) -> int
{
    int picked = -1;

    for (int i = 0; i < static_cast<int>(performance.scenes.size()); ++i)
    {
        const auto& scene = performance.scenes[static_cast<size_t>(i)];
        const std::string name = scene.DisplayName();
        ImGui::PushID(i);

        if (ImGui::MenuItem(name.c_str(), nullptr, scene.id == ticked))
            picked = i;

        HelpText sceneHelp = help;
        sceneHelp.name = name;
        ExplainItem(sceneHelp);
        ImGui::PopID();
    }

    if (performance.scenes.empty())
        ImGui::TextDisabled("The show has no scenes yet.");

    return picked;
}

} // namespace

void TimelinePane::DrawAddCueButton(ShellState& state, AppActions& actions)
{
    const auto& performance = state.document->Get();
    const int selected = state.selectedScene != nullptr ? *state.selectedScene : -1;
    const bool valid = selected >= 0 && selected < static_cast<int>(performance.scenes.size());
    ImGui::BeginDisabled(!valid);
    if (ImGui::Button("Add Cue") && valid)
    {
        auto edited = performance;
        model::AddCue(edited.timeline, state.timeline->Seconds(), performance.scenes[static_cast<size_t>(selected)].id);
        actions.Edit(std::move(edited), "Add Cue");
    }
    ImGui::EndDisabled();

    ExplainItem(help::WithNow(help::kAddCue, valid ? "" : "Select a scene first."));
}

void TimelinePane::DrawCues(ShellState& state, AppActions& actions, ImVec2 min, float width)
{
    ImGui::GetWindowDrawList()->AddText(ImVec2(min.x + 6.f, min.y + 3.f), ImGui::GetColorU32(kDim), "Scene cues");
    const ImVec2 rowMin(min.x + kHeaderWidth, min.y);
    const ImVec2 rowMax(rowMin.x + width, rowMin.y + kCueRowHeight);

    const ImVec2 labelMax(rowMin.x, rowMax.y);
    const bool overLabel = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(min, labelMax);

    if (overLabel)
        ExplainArea(help::kCues, min, labelMax);

    ImGui::SetCursorScreenPos(rowMin);
    ImGui::InvisibleButton("##cues", ImVec2(width, kCueRowHeight), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    const double x = ImGui::GetIO().MousePos.x - rowMin.x;
    const double seconds = std::max(0.0, m_view.ToSeconds(x));
    const auto& cues = state.document->Get().timeline.cues;
    const int hit = hovered ? CueAt(m_view, cues, x, 6.0, kCueReach) : -1;

    DragCue(state, actions, hit, seconds);
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        m_cueMenu = hit;
        m_cueMenuSeconds = SnapPoint(state, seconds);
        ImGui::OpenPopup("##cue-menu");
    }
    if (hovered && m_cueDragging < 0)
        ExplainItem(hit >= 0 ? help::kCue : help::kCues);

    AcceptSceneDrop(state, actions, rowMin, rowMax);
    DrawCueMarkers(state, rowMin, rowMax);
    CueMenu(state, actions);
}

void TimelinePane::DragCue(ShellState& state, AppActions& actions, int hit, double seconds)
{
    const auto& cues = state.document->Get().timeline.cues;
    if (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hit >= 0)
    {
        m_cueDragging = hit;
        m_cueDragTo = cues[static_cast<size_t>(hit)].time;
        m_cueGrab = seconds - m_cueDragTo;
        m_cueMoved = false;
    }
    if (m_cueDragging >= 0 && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
    {
        m_cueDragTo = SnapPoint(state, std::max(0.0, seconds - m_cueGrab));
        m_cueMoved = true;
    }
    else if (m_cueDragging < 0 && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        state.timeline->Seek(seconds); // a blank spot scrubs, like the ruler
    }
    if (m_cueDragging >= 0 && ImGui::IsItemDeactivated())
    {
        auto edited = state.document->Get();
        if (m_cueMoved && model::MoveCue(edited.timeline, m_cueDragging, m_cueDragTo) >= 0)
            actions.Edit(std::move(edited), "Move Cue");
        m_cueDragging = -1;
    }
}

void TimelinePane::AcceptSceneDrop(ShellState& state, AppActions& actions, ImVec2 rowMin, ImVec2 rowMax)
{
    const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
    if (dragged == nullptr || !dragged->IsDataType(kSceneDragPayload))
        return;
    const ImRect target(ImVec2(rowMin.x, rowMin.y - kRulerHeight), rowMax); // the ruler and the cue row
    if (!ImGui::BeginDragDropTargetCustom(target, ImGui::GetID("##cue-drop")))
        return;
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kSceneDragPayload))
    {
        const int scene = *static_cast<const int*>(payload->Data);
        auto edited = state.document->Get();
        if (scene >= 0 && scene < static_cast<int>(edited.scenes.size()))
        {
            const double seconds = SnapPoint(state, std::max(0.0, m_view.ToSeconds(ImGui::GetIO().MousePos.x - rowMin.x)));
            model::AddCue(edited.timeline, seconds, edited.scenes[static_cast<size_t>(scene)].id);
            actions.Edit(std::move(edited), "Add Cue");
        }
    }
    ImGui::EndDragDropTarget();
}

void TimelinePane::DrawCueMarkers(ShellState& state, ImVec2 rowMin, ImVec2 rowMax)
{
    const auto& performance = state.document->Get();
    const auto& cues = performance.timeline.cues;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(rowMin, rowMax, ImGui::GetColorU32(ImGuiCol_ChildBg));
    draw->PushClipRect(rowMin, rowMax, true);
    const auto xOf = [&](int i) {
        const double time = i == m_cueDragging && m_cueMoved ? m_cueDragTo : cues[static_cast<size_t>(i)].time;
        return rowMin.x + static_cast<float>(m_view.ToX(time));
    };
    // The cue in effect at the playhead stands out.
    const double now = state.timeline->Seconds();
    const auto current = std::upper_bound(cues.begin(), cues.end(), now, [](double t, const model::SceneCue& cue) { return t < cue.time; });
    const int showing = static_cast<int>(current - cues.begin()) - 1;
    for (int i = 0; i < static_cast<int>(cues.size()); ++i)
    {
        const float x = xOf(i);
        const float next = i + 1 < static_cast<int>(cues.size()) && i + 1 != m_cueDragging ? xOf(i + 1) - 2.f : rowMax.x;
        const float right = std::min({next, x + static_cast<float>(kCueReach), rowMax.x});
        const bool missing = performance.SceneIndex(cues[static_cast<size_t>(i)].sceneId) < 0;
        const ImVec4 colour = missing ? kRed : kAccent;
        const float alpha = i == showing || i == m_cueDragging ? 0.85f : 0.4f;
        ImVec4 fill = colour;
        fill.w = alpha;
        draw->AddRectFilled(ImVec2(x, rowMin.y + 2.f), ImVec2(std::max(x + 3.f, right), rowMax.y - 2.f), ImGui::GetColorU32(fill), 3.f);
        draw->AddLine(ImVec2(x, rowMin.y), ImVec2(x, rowMax.y), ImGui::GetColorU32(colour), 2.f);
        draw->PushClipRect(ImVec2(x, rowMin.y), ImVec2(right, rowMax.y), true);
        draw->AddText(ImVec2(x + 4.f, rowMin.y + 3.f), ImGui::GetColorU32(ImGuiCol_Text), CueLabel(performance, cues[static_cast<size_t>(i)]).c_str());
        draw->PopClipRect();
    }
    draw->PopClipRect();
}

void TimelinePane::CueMenu(ShellState& state, AppActions& actions)
{
    if (!ImGui::BeginPopup("##cue-menu"))
        return;

    const auto& performance = state.document->Get();
    const int cueCount = static_cast<int>(performance.timeline.cues.size());

    if (m_cueMenu >= cueCount)
        ImGui::CloseCurrentPopup(); // gone (an undo)
    else if (m_cueMenu >= 0)
        DrawChangeCueItems(state, actions);
    else
        DrawNewCueItems(state, actions);

    ImGui::EndPopup();
}

void TimelinePane::DrawChangeCueItems(ShellState& state, AppActions& actions)
{
    const auto& performance = state.document->Get();
    const auto& cue = performance.timeline.cues[static_cast<size_t>(m_cueMenu)];
    ImGui::TextDisabled("Cue at %s: show", FormatTime(cue.time, 0.1).c_str());

    const int scene = PickSceneMenu(performance, cue.sceneId, help::kChangeCueScene);

    if (scene >= 0)
    {
        auto edited = performance;
        const auto& id = performance.scenes[static_cast<size_t>(scene)].id;
        model::SetCueScene(edited.timeline, m_cueMenu, id);
        actions.Edit(std::move(edited), "Change Cue Scene");
    }

    ImGui::Separator();
    const bool deleted = ImGui::MenuItem("Delete Cue");
    ExplainItem(help::kDeleteCue);

    if (!deleted)
        return;

    auto edited = state.document->Get();
    model::DeleteCue(edited.timeline, m_cueMenu);
    actions.Edit(std::move(edited), "Delete Cue");
}

void TimelinePane::DrawNewCueItems(ShellState& state, AppActions& actions)
{
    const auto& performance = state.document->Get();
    ImGui::TextDisabled("Add a cue at %s for", FormatTime(m_cueMenuSeconds, 0.1).c_str());

    const int scene = PickSceneMenu(performance, {}, help::kNewCueScene);

    if (scene < 0)
        return;

    auto edited = performance;
    const auto& id = performance.scenes[static_cast<size_t>(scene)].id;
    model::AddCue(edited.timeline, m_cueMenuSeconds, id);
    actions.Edit(std::move(edited), "Add Cue");
}

} // namespace gv::app
