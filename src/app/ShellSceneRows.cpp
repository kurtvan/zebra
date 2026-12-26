// The Scenes pane's rows: CC value, name (select, double-click to go live, drag to move, drop presets and videos
// on it, right-click menu), what it shows, and its state with badges. The pane around them is ShellScenes.cpp.

#include "app/Shell.hpp"

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"
#include "app/macos/FileDialog.hpp"
#include "model/MissingFiles.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <set>

namespace gv::app {

namespace {

/// True if a switcher in `graph` switches videos.
auto HasVideoSwitcher(const model::Graph& graph) -> bool
{
    return std::any_of(graph.nodes.begin(), graph.nodes.end(), [&](const model::Node& node) { return model::SwitchesVideos(graph, node); });
}

/// `missing`: a file it draws from isn't there.
auto StateLabel(const engine::Engine::SceneInfo& info, bool pending, bool missing, ImVec4& color) -> const char*
{
    using State = engine::ScenePool::State;
    color = kDim;
    if (pending)
    {
        color = kAmber;
        return "going live";
    }

    const bool isLive = info.state == State::Live;
    const bool canPlay = info.state != State::Failed && info.state != State::Unusable;

    if (missing && canPlay && !isLive)
    {
        color = kRed;
        return "file missing";
    }

    switch (info.state)
    {
        case State::Live:
            color = kGreen;
            return "LIVE";
        case State::Ready:
            color = CurrentTheme().ready;
            return "ready";
        case State::Preparing:
            return "preparing";
        case State::Failed:
            color = kRed;
            return "failed";
        case State::Unusable:
            color = kRed;
            return "nothing wired";
        case State::None:
            return "";
    }
    return "";
}

auto HasMissingFile(const model::Scene& scene) -> bool
{
    return !model::MissingFilesOf(scene).empty();
}

/// True if `scene` has a first preset and its file is there.
auto CanRevealPreset(const model::Scene& scene) -> bool
{
    const auto& preset = scene.FirstPreset();
    return !preset.empty() && !scene.graph.missingFiles.contains(preset);
}

/// Which files `scene` misses and what it shows without them; empty when they're all there.
auto DescribeMissingFiles(const model::Scene& scene) -> std::string
{
    std::string text;

    for (const auto& file : model::MissingFilesOf(scene))
        text += "File not found: " + file.string() + "\n";

    if (text.empty())
        return text;

    const auto start = engine::SelectionForItem(scene.graph, scene.StartEntry());
    const bool isBlack = engine::CompileProgram(scene.graph, start).DrawsNothing();

    return text + (isBlack ? "Nothing is left to draw, so the scene is black."
                           : "The rest of the scene plays.");
}

/// How often a preset switcher switches: "2 bars", "1 beat", "4 s".
auto SwitchInterval(const model::SwitcherParams& p) -> std::string
{
    char every[48];
    if (p.unit == model::IntervalUnit::Seconds)
        std::snprintf(every, sizeof(every), "%.3g s", p.intervalSeconds);
    else
        std::snprintf(every, sizeof(every), "%d %s", p.intervalCount, p.unit == model::IntervalUnit::Bars ? (p.intervalCount == 1 ? "bar" : "bars") : (p.intervalCount == 1 ? "beat" : "beats"));
    return every;
}

/// A preset-switching scene: the entry showing (when live) or the number of presets; the tooltip lists them all.
void DrawSwitcherPresets(const model::Scene& scene, const engine::Engine::SceneInfo& info, bool isLive)
{
    const auto& entries = scene.entries;
    const int item = isLive ? info.playlistItem : -1;
    if (item >= 0 && item < static_cast<int>(entries.size()))
        ImGui::TextColored(kAccent, "%d/%zu %s", item + 1, entries.size(), entries[static_cast<size_t>(item)].path.stem().c_str());
    else
        ImGui::TextColored(HasMissingFile(scene) ? kRed : kAccent, "Switcher: %zu presets",
                           entries.size());
    const model::Node* switcher = scene.graph.Find(scene.viewportSwitcher);
    if (!ImGui::IsItemHovered() || switcher == nullptr)
        return;
    std::string list;
    for (size_t p = 0; p < entries.size(); ++p)
        list += std::to_string(p + 1) + ". " + entries[p].path.stem().string() + "\n";
    const auto& p = model::ParamsOf<model::SwitcherParams>(*switcher);
    const std::string order = p.shuffle ? ", shuffled" : "";
    const std::string now = "Every " + SwitchInterval(p) + order + ":\n" + list;
    ExplainItem(help::WithNow(help::kSwitcherCell, now));
}

/// The Preset column without a preset: what's on the output instead, or that nothing is.
void DrawSceneOutputCell(const model::Scene& scene, const engine::Engine::SceneInfo& info)
{
    const auto firstEntry = engine::SelectionForItem(scene.graph, scene.StartEntry());
    const bool showsPicture = engine::CompileProgram(scene.graph, firstEntry).ShowsPicture();
    const ImVec4 colour = HasMissingFile(scene) ? kRed : kDim;
    const char* contents = showsPicture ? info.contents.c_str() : "nothing wired";

    ImGui::TextColored(colour, "(%s)", contents);

    const char* why = showsPicture ? "" : "Nothing is wired to the output.";
    ExplainItem(help::WithNow(help::kOutputCell, why));
}

/// The Preset column: the scene's preset, its switcher's presets, or what's on the output instead.
void DrawScenePresetCell(const model::Scene& scene,
                         const engine::Engine::SceneInfo& info,
                         bool isLive)
{
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();

    if (scene.SwitchesEntries())
    {
        DrawSwitcherPresets(scene, info, isLive);
        return;
    }

    const auto& preset = scene.FirstPreset();

    if (preset.empty())
    {
        DrawSceneOutputCell(scene, info);
        return;
    }

    const bool isMissing = scene.graph.missingFiles.contains(preset);
    ImGui::TextColored(isMissing ? kRed : kDim, "%s", preset.stem().c_str());

    if (ImGui::IsItemHovered())
        ExplainItem(help::WithNow(help::kPresetCell, preset.string()));
}

/// The videos on screen that can't keep up, a line of the "!"'s tooltip each, and what to do.
auto DescribeSlowVideos(const VideoManager& videos, const std::vector<model::VideoSource>& slow)
    -> std::string
{
    std::string text;

    for (const model::VideoSource& source : slow)
    {
        char fps[64];
        const double shown = videos.PaceOf(source)->ShownFps();
        std::snprintf(fps, sizeof(fps), " shows only %.0f frames a second.", shown);
        text += "\n" + videos.Describe(source) + fps;
    }

    if (!text.empty())
        text += "\nThe videos can't keep up: use fewer or smaller ones.";

    return text;
}

/// The videos of scene `index` that can't keep up now, each once. None unless it's live.
auto SlowVideosOf(const ShellState& state, int index) -> std::vector<model::VideoSource>
{
    const bool isLive = state.engine != nullptr && state.engine->LiveScene() == index;

    if (!isLive || state.video == nullptr)
        return {};

    auto videos = state.engine->VideosOf(index);
    std::set<const VideoPace*> seen; // nodes that share a file share its pace
    std::erase_if(videos, [&](const model::VideoSource& source) {
        const VideoPace* pace = state.video->PaceOf(source);
        return pace == nullptr || !pace->IsBehind() || !seen.insert(pace).second;
    });
    return videos;
}

/// "!" when the scene is heavy, drops frames or has videos that can't keep up, with the numbers in
/// its tooltip.
void DrawHeavySceneBadge(const ShellState& state, const engine::Engine::SceneInfo& info, int index)
{
    const auto slowVideos = SlowVideosOf(state, index);
    const bool dropsFrames = info.droppedFraction > 0.02;

    if (!info.heavy && !dropsFrames && slowVideos.empty())
        return;

    ImGui::SameLine(0, 4);
    ImGui::TextColored(kAmber, "!");

    if (!ImGui::IsItemHovered())
        return;

    const char* measured = info.measuredLive ? "measured live" : "estimated";
    const char* verdict = info.heavy ? ": can't reach 60 fps on this machine.\n" : ".\n";
    const double droppedPercent = std::max(0.0, info.droppedFraction) * 100.0;
    const std::string slow = slowVideos.empty() ? "" : DescribeSlowVideos(*state.video, slowVideos);

    ShowTip("Drawing %s: %.0f ms per frame (%s)%s%.0f%% of frames dropped while live%s",
            info.contents.c_str(), info.frameMs, measured, verdict, droppedPercent, slow.c_str());
}

/// How bad a video's state is: 2 can't play, 1 waits for its app, 0 fine.
auto VideoTrouble(const std::optional<io::VideoState>& state) -> int
{
    const bool cantPlay =
        !state || *state == io::VideoState::Missing || *state == io::VideoState::Failed;

    if (cantPlay)
        return 2;

    return *state == io::VideoState::Disconnected ? 1 : 0;
}

/// The badge's tooltip: a line for each of `sources`, the videos of a scene with `graph`.
auto DescribeSceneVideos(const VideoManager& videos,
                         const std::vector<model::VideoSource>& sources,
                         const model::Graph& graph) -> std::string
{
    std::string text;

    for (const model::VideoSource& source : sources)
    {
        const auto videoState = videos.StateOf(source);
        const std::string described = videos.Describe(source);

        text += text.empty() ? "Video: " : "\nVideo: ";
        text += described.empty() ? "none chosen" : described;
        text += std::string(" (") + (videoState ? io::ToString(*videoState) : "none") + ")";
    }

    if (HasVideoSwitcher(graph))
        text += "\nSwitched by a video switcher";

    return text;
}

/// The videos scene `index` shows now (live) or starts with: V, or S for one from Syphon, coloured
/// by the state of the worst off.
void DrawSceneVideoBadge(const ShellState& state, const model::Scene& scene, int index)
{
    if (state.engine == nullptr || state.video == nullptr)
        return;

    const auto sources = state.engine->VideosOf(index);

    if (sources.empty())
        return;

    int trouble = 0;

    for (const model::VideoSource& source : sources)
        trouble = std::max(trouble, VideoTrouble(state.video->StateOf(source)));

    const ImVec4 colours[] = {kDim, kAmber, kRed};
    const bool isSyphon = sources.front().type == model::VideoSourceType::Syphon;

    ImGui::SameLine(0, 4);
    ImGui::TextColored(colours[trouble], "%s", isSyphon ? "S" : "V");

    if (!ImGui::IsItemHovered())
        return;

    const std::string tooltip = DescribeSceneVideos(*state.video, sources, scene.graph);
    ShowTip("%s", tooltip.c_str());
}

/// The state column: live, ready, failed, a file missing... (why, in the tooltip), then the heavy
/// and video badges.
void DrawSceneStateCell(const ShellState& state,
                        const model::Scene& scene,
                        const engine::Engine::SceneInfo& info,
                        int index,
                        bool pending)
{
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();

    const bool isMissing = HasMissingFile(scene);
    ImVec4 color;
    const char* label = StateLabel(info, pending, isMissing, color);
    ImGui::TextColored(color, "%s", label);
    bool isHovered = ImGui::IsItemHovered();
    ExplainItemWithOption(help::kStateCell);

    const bool isLive = info.state == engine::ScenePool::State::Live;
    const bool saysSomethingElse = isLive || pending;

    if (isMissing && saysSomethingElse)
    {
        ImGui::SameLine(0, 4);
        ImGui::TextColored(kRed, "!");
        isHovered |= ImGui::IsItemHovered();
    }

    if (isHovered)
    {
        const std::string missing = DescribeMissingFiles(scene);
        const char* gap = info.error.empty() || missing.empty() ? "" : "\n";
        const std::string why = info.error + gap + missing;

        if (!why.empty())
            ShowTip("%s", why.c_str());
    }

    DrawHeavySceneBadge(state, info, index);
    DrawSceneVideoBadge(state, scene, index);
}

} // namespace

void Shell::DrawSceneTable(ShellState& state, AppActions& actions, SceneListFrame& frame)
{
    if (!ImGui::BeginTable("scenes", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("CC", ImGuiTableColumnFlags_WidthFixed, 30.f);
    ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthStretch, 1.2f);
    ImGui::TableSetupColumn("Preset", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 92.f);
    DrawTableHeaders(
        {help::kCcColumn, help::kSceneColumn, help::kPresetColumn, help::kStateColumn});
    for (int i = 0; i < frame.count; ++i)
        DrawSceneRow(state, actions, frame, i);
    ImGui::EndTable();
}

void Shell::DrawSceneRow(ShellState& state, AppActions& actions, SceneListFrame& frame, int index)
{
    const auto& scene = frame.performance.scenes[static_cast<size_t>(index)];
    const auto info = state.engine->Scene(index);
    ImGui::TableNextRow(ImGuiTableRowFlags_None, 30.f);
    if (index == frame.live)
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                               ImGui::GetColorU32(CurrentTheme().liveRow));
    ImGui::PushID(index);

    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kDim, "%d", scene.cc20Value);
    ExplainItemWithOption(help::kCcCell);

    DrawSceneNameCell(actions, frame, index);
    AcceptDropOnSceneRow(state, actions, frame, index);
    DrawSceneRowMenu(actions, frame, index);
    DrawScenePresetCell(scene, info, index == frame.live);
    DrawSceneStateCell(state, scene, info, index, index == frame.pending);
    ImGui::PopID();
}

void Shell::DrawSceneNameCell(AppActions& actions, SceneListFrame& frame, int index)
{
    const auto& scene = frame.performance.scenes[static_cast<size_t>(index)];
    ImGui::TableNextColumn();
    // The selection and hover are drawn as row backgrounds, so they fill the whole row like the live one.
    const ImVec4 clear{};
    ImGui::PushStyleColor(ImGuiCol_Header, clear);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, clear);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, clear);
    if (ImGui::Selectable(scene.DisplayName().c_str(), index == frame.selected,
                          ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, 26.f)))
    {
        frame.selected = index;
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            actions.Trigger(index);
    }
    ImGui::PopStyleColor(3);

    const std::string name = scene.DisplayName();
    HelpText rowHelp = help::kSceneRow;
    rowHelp.name = name;
    ExplainItemWithOption(rowHelp);

    const bool rowHovered = ImGui::IsItemHovered();
    if (ImGui::IsItemActive() || rowHovered || index == frame.selected)
    {
        const ImGuiCol color = ImGui::IsItemActive() ? ImGuiCol_HeaderActive : (rowHovered ? ImGuiCol_HeaderHovered : ImGuiCol_Header);
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(color));
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
        frame.hoveredScene = index;
    if (m_scrollToScene == index)
    {
        ImGui::SetScrollHereY();
        m_scrollToScene = -1;
    }
    // Drag to reorder.
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
    {
        ImGui::SetDragDropPayload(kSceneDragPayload, &index, sizeof(int));
        ImGui::Text("Move \"%s\", or drop it on the Timeline's ruler to cue it", scene.DisplayName().c_str());
        ImGui::EndDragDropSource();
    }
}

void Shell::AcceptDropOnSceneRow(ShellState& state, AppActions& actions, SceneListFrame& frame, int index)
{
    if (!ImGui::BeginDragDropTarget())
        return;
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kSceneDragPayload))
    {
        frame.moveFrom = *static_cast<const int*>(payload->Data);
        frame.moveTo = index;
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPresetDragPayload))
    {
        frame.pendingEdit = [this, &state, &actions, preset = std::filesystem::path(static_cast<const char*>(payload->Data)), index] {
            AssignPreset(state, actions, preset, index);
        };
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kVideoDragPayload))
    {
        const auto& scene = frame.performance.scenes[static_cast<size_t>(index)];
        auto edited = frame.performance;
        model::AssignVideo(edited, index, std::filesystem::path(static_cast<const char*>(payload->Data)));
        frame.selected = index;
        QueueSceneEdit(frame, actions, std::move(edited), HasVideoSwitcher(scene.graph) ? "Add to Video Switcher" : "Assign Video");
    }
    ImGui::EndDragDropTarget();
}

void Shell::DrawSceneRowMenu(AppActions& actions, SceneListFrame& frame, int index)
{
    if (!ImGui::BeginPopupContextItem("scene-menu"))
        return;

    const auto& scene = frame.performance.scenes[static_cast<size_t>(index)];
    frame.selected = index;

    if (ImGui::MenuItem("Go Live"))
        actions.Trigger(index);

    ExplainItem(help::kGoLive);
    DrawDuplicateSceneItem(actions, frame, index);
    DrawDeleteSceneItem(actions, frame, index);
    ImGui::Separator();

    const bool canReveal = CanRevealPreset(scene);

    if (ImGui::MenuItem("Reveal Preset in Finder", nullptr, false, canReveal))
        RevealInFinder(scene.FirstPreset());

    const char* now = canReveal ? "" : "This scene has no preset file to show.";
    ExplainItem(help::WithNow(help::kRevealPreset, now));
    ImGui::EndPopup();
}

void Shell::DrawDuplicateSceneItem(AppActions& actions, SceneListFrame& frame, int index)
{
    const bool chosen = ImGui::MenuItem("Duplicate");
    ExplainItem(help::kDuplicateScene);

    if (!chosen)
        return;

    auto edited = frame.performance;
    const int duplicate = model::DuplicateScene(edited, index);

    if (duplicate < 0)
        return;

    QueueSceneEdit(frame, actions, std::move(edited), "Duplicate Scene");
    frame.selected = duplicate;
}

void Shell::DrawDeleteSceneItem(AppActions& actions, SceneListFrame& frame, int index)
{
    const bool chosen = ImGui::MenuItem("Delete");
    ExplainItem(help::kDeleteScene);

    if (!chosen)
        return;

    auto edited = frame.performance;

    if (model::DeleteScene(edited, index))
        QueueSceneEdit(frame, actions, std::move(edited), "Delete Scene");
}

} // namespace gv::app
