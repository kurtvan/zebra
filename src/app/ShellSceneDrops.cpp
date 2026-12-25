// Putting presets, videos and dropped files into scenes: from the Library (drag, double-click, menu), from the
// Finder onto the window, and onto the picture behind the graph. Every change is one undoable edit.

#include "app/NewLiveScene.hpp"
#include "app/Shell.hpp"

#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <filesystem>

namespace gv::app {

void Shell::PutPreset(model::Performance& edited, int index, const std::filesystem::path& preset) const
{
    auto& scene = edited.scenes[static_cast<size_t>(index)];
    if (model::Node* node = scene.graph.Find(m_graph.SelectedNode(scene.id)); node != nullptr && node->type == model::NodeType::MilkdropPreset)
    {
        model::ParamsOf<model::MilkdropPresetParams>(*node).path = preset;
        scene.Refresh();
        return;
    }
    model::ReplacePreset(edited, index, 0, preset);
}

void Shell::AssignPreset(ShellState& state, AppActions& actions, const std::filesystem::path& preset, int scene)
{
    auto edited = state.document->Get();
    if (scene >= 0 && scene < static_cast<int>(edited.scenes.size()))
    {
        PutPreset(edited, scene, preset);
        actions.Edit(std::move(edited), "Change Preset");
        *state.selectedScene = scene;
    }
    else if (const int index = model::AddScene(edited, static_cast<int>(edited.scenes.size()) - 1, preset); index >= 0)
    {
        actions.Edit(std::move(edited), "Add Scene");
        *state.selectedScene = index;
        m_scrollToScene = index;
    }
    actions.EndEdit();
}

auto Shell::ReplaceLivePreset(const ShellState& state, AppActions& actions, const std::filesystem::path& preset) -> bool
{
    const int live = state.engine != nullptr ? state.engine->LiveScene() : -1;
    auto edited = state.document->Get();
    if (live < 0 || live >= static_cast<int>(edited.scenes.size()))
        return false;
    const auto& scene = edited.scenes[static_cast<size_t>(live)];
    const bool playlist = scene.SwitchesEntries();
    const std::string sceneId = scene.id;
    const int item = model::ReplacePreset(edited, live, state.engine->LiveItem(), preset);
    actions.Edit(std::move(edited), playlist ? "Replace Switcher Preset" : "Change Preset");
    actions.EndEdit();
    // The engine swaps in a changed first preset by itself; any other entry needs a jump to it.
    if (item > 0)
        actions.TriggerItem(live, item);
    *state.selectedScene = live;
    m_scrollToScene = live;
    return true;
}

void Shell::DoubleClickPreset(const ShellState& state,
                              AppActions& actions,
                              const std::filesystem::path& preset)
{
    if (ReplaceLivePreset(state, actions, preset))
        return;

    const int added = AddSceneAndGoLive(state.document->Get(), actions, preset);

    if (added < 0)
    {
        if (state.messages != nullptr)
            state.messages->Add("The show is full, so no scene was added for the preset.");

        return;
    }

    *state.selectedScene = added;
    m_scrollToScene = added;
}

void Shell::AcceptPresetDropOnPicture(const ShellState& state, AppActions& actions)
{
    const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
    const bool draggingPreset = dragged != nullptr && dragged->IsDataType(kPresetDragPayload);

    if (!m_graph.ShowsCleanView() || !draggingPreset)
        return;

    const ImGuiWindow* window = ImGui::GetCurrentWindow();

    if (!ImGui::BeginDragDropTargetCustom(window->InnerRect, window->ID))
        return;

    const ImGuiPayload* dropped = ImGui::AcceptDragDropPayload(kPresetDragPayload);

    if (dropped != nullptr)
        ReplaceLivePreset(state, actions, static_cast<const char*>(dropped->Data));

    ImGui::EndDragDropTarget();
}

void Shell::AcceptDroppedFiles(ShellState& state, AppActions& actions, int hoveredScene)
{
    if (state.droppedFiles == nullptr || state.droppedFiles->empty())
    {
        return;
    }
    if (m_timeline.Hovered() && !state.settings->panes.IsCollapsed(PaneArea::Bottom))
        return; // the Timeline pane takes them when it draws
    const int selected = *state.selectedScene;
    if (m_graph.Hovered() && selected >= 0 && selected < static_cast<int>(state.document->Get().scenes.size()))
    {
        // Dropped on the node canvas: preset, video and shader nodes where they land.
        auto files = std::move(*state.droppedFiles);
        state.droppedFiles->clear();
        m_graph.DropFiles(state, actions, selected, files);
        return;
    }
    PutDroppedFilesInScenes(state, actions, hoveredScene);
}

void Shell::PutDroppedFilesInScenes(ShellState& state, AppActions& actions, int hoveredScene)
{
    int& selected = *state.selectedScene;
    auto edited = state.document->Get();
    int changes = 0;
    for (const auto& file : *state.droppedFiles)
    {
        const auto extension = Lower(file.extension().string());
        if (extension == ".milk")
        {
            if (hoveredScene >= 0 && state.droppedFiles->size() == 1)
            {
                PutPreset(edited, hoveredScene, file);
                selected = hoveredScene;
            }
            else if (const int index = model::AddScene(edited, static_cast<int>(edited.scenes.size()) - 1, file); index >= 0)
            {
                selected = index;
                m_scrollToScene = index;
            }
            changes++;
        }
        else if (IsVideoFile(file) && hoveredScene < 0 && selected < 0)
        {
            // No scene to put it in: a video only lives on a node, so there's nothing to do.
        }
        else if (IsVideoFile(file))
        {
            const int target = hoveredScene >= 0 ? hoveredScene : selected;
            model::AssignVideo(edited, target, file);
            selected = target;
            changes++;
        }
        else if (extension == ".json")
        {
            state.droppedFiles->clear();
            actions.OpenPerformance(file);
            return;
        }
    }
    state.droppedFiles->clear();
    if (changes > 0)
        actions.Edit(std::move(edited), changes == 1 ? "Drop File" : "Drop Files");
}

} // namespace gv::app
