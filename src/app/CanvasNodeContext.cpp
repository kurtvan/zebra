// The canvas's NodeContext (CanvasNodeContext.hpp): answers a node's UI from the app's state, and turns its
// edits into graph edits. GraphEditor makes one per frame for the scene it draws.

#include "app/CanvasNodeContext.hpp"

#include "app/CanvasHelp.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "app/macos/FileDialog.hpp"
#include "app/nodes/ChoiceRow.hpp"
#include "common/FileStatus.hpp"
#include "common/ThumbnailVisible.hpp"
#include "io/VideoSource.hpp"
#include "library/PresetParsing.hpp"

#include <imgui_internal.h>
#include <imgui_node_editor.h>

namespace ed = ax::NodeEditor;

namespace gv::app {

CanvasNodeContext::CanvasNodeContext(GraphEditor& editor, ShellState& state, AppActions& actions, int scene)
    : m_editor(editor)
    , m_state(state)
    , m_actions(actions)
    , m_scene(scene)
    , m_performance(state.document->Get())
    , m_live(state.engine != nullptr && state.engine->LiveScene() == scene)
{
}

// --- The show and the engine ------------------------------------------------------------------------

auto CanvasNodeContext::Performance() const -> const model::Performance&
{
    return m_performance;
}

auto CanvasNodeContext::SceneGraph() const -> const model::Graph&
{
    return m_performance.scenes[static_cast<size_t>(m_scene)].graph;
}

auto CanvasNodeContext::Live() const -> bool
{
    return m_live;
}

auto CanvasNodeContext::IsLivePreset(const model::Node& node) const -> bool
{
    return !m_editor.m_livePresetNode.empty() && node.id == m_editor.m_livePresetNode;
}

auto CanvasNodeContext::IsLiveVideo(const model::Node& node) const -> bool
{
    return m_editor.m_liveVideoNodes.contains(node.id);
}

auto CanvasNodeContext::NodeError(const model::Node& node) const -> std::string
{
    return m_state.engine != nullptr ? m_state.engine->NodeError(m_scene, node) : std::string();
}

auto CanvasNodeContext::Switcher(const model::Node& node) const -> std::optional<engine::SwitcherState>
{
    if (m_state.engine == nullptr)
        return std::nullopt;
    return m_state.engine->Switcher(m_scene, node.id);
}

void CanvasNodeContext::ToggleSwitcherHold(const model::Node& node, int input)
{
    m_actions.ToggleSwitcherHold(m_scene, node.id, input);
}

void CanvasNodeContext::ResumeSwitcher(const model::Node& node)
{
    m_actions.ResumeSwitcher(m_scene, node.id);
}

void CanvasNodeContext::GoLiveOnInput(const model::Node& node, int input)
{
    m_actions.GoLiveOnInput(m_scene, node.id, input);
}

void CanvasNodeContext::ResetShader(const model::Node& node)
{
    m_actions.ResetShader(m_scene, node.id);
}

auto CanvasNodeContext::SceneReady() const -> bool
{
    return m_state.engine != nullptr && m_state.engine->Scene(m_scene).state == engine::ScenePool::State::Ready;
}

auto CanvasNodeContext::VideoState(const model::Node& node) const
    -> std::optional<std::pair<bool, std::string>>
{
    if (m_state.video == nullptr)
        return std::nullopt;

    const auto& source = model::ParamsOf<model::VideoSourceParams>(node).source;
    const auto state = m_state.video->StateOf(source);

    if (!state)
        return std::nullopt;

    const bool plays = *state == io::VideoState::Live;
    return std::pair{plays, std::string("Video: ") + io::ToString(*state)};
}

auto CanvasNodeContext::ParticlesAlive(const model::Node& node) const -> std::optional<int>
{
    if (m_state.engine == nullptr)
        return std::nullopt;

    return m_state.engine->ParticlesAlive(m_scene, node.id);
}

auto CanvasNodeContext::Signals() const -> model::SignalValues
{
    return model::EvaluateSignals(SceneGraph(), SignalInputs());
}

auto CanvasNodeContext::SignalInputs() const -> model::SignalInputs
{
    return m_state.engine != nullptr ? m_state.engine->SignalInputsNow(m_scene) : model::SignalInputs{};
}

// --- Files, pictures and the library -----------------------------------------------------------------

auto CanvasNodeContext::FileExists(const std::filesystem::path& path) const -> bool
{
    return files::StatusOf(path).isThere;
}

auto CanvasNodeContext::TexturesOf(const std::filesystem::path& preset) -> const std::vector<std::string>&
{
    auto it = m_editor.m_textures.find(preset.string());
    if (it == m_editor.m_textures.end())
    {
        std::vector<std::string> names;
        if (!preset.empty() && FileExists(preset))
            names = library::PresetTextures(preset);
        it = m_editor.m_textures.emplace(preset.string(), std::move(names)).first;
    }
    return it->second;
}

auto CanvasNodeContext::NodePicture(const model::Node& node) const -> std::optional<NodePictureView>
{
    const ChainPreviews& previews = m_editor.m_chainPreviews;

    if (!previews.Shows(node))
        return std::nullopt;

    const engine::NodePicture picture = previews.PictureOf(node.id);
    return NodePictureView{picture.texture,
                           picture.aspect,
                           picture.seeThrough,
                           picture.file,
                           previews.IsDrawnNow(node.id),
                           previews.FadingFromPictureOf(node.id).texture,
                           previews.FadeMix()};
}

auto CanvasNodeContext::Thumbnail(const std::filesystem::path& preset, ImVec2 min, ImVec2 max)
    -> unsigned int
{
    if (m_state.library == nullptr || m_state.thumbnails == nullptr || preset.empty())
        return 0;

    const std::string id = LibraryId(preset);

    if (id.empty())
        return 0;

    // Too small or out of sight: keep the last picture, but don't render new frames.
    const ImVec2 screenMin = ToScreen(min);
    const ImVec2 screenMax = ToScreen(max);
    const ScreenRect picture{screenMin.x, screenMin.y, screenMax.x, screenMax.y};
    const bool visible = ThumbnailVisible(picture, VisibleArea(), kMinThumbnailWidth);
    auto& list = visible ? m_editor.m_wantedThumbnails : m_editor.m_keptThumbnails;

    const library::PresetInfo& info = *m_state.library->Find(id);
    const std::string version = std::to_string(info.modified) + ":" + std::to_string(info.size);
    list.push_back({id, preset, version});

    const auto tile = m_state.thumbnails->Get(id);
    return tile ? tile->texture : 0;
}

auto CanvasNodeContext::IsFavourite(const std::filesystem::path& preset) const -> std::optional<bool>
{
    const std::string id = LibraryId(preset);
    if (id.empty() || m_state.favourites == nullptr)
        return std::nullopt;
    return m_state.favourites->Contains(id);
}

void CanvasNodeContext::ToggleFavourite(const std::filesystem::path& preset)
{
    if (const std::string id = LibraryId(preset); !id.empty())
        m_actions.ToggleFavourite(id);
}

auto CanvasNodeContext::FavouriteIds() const -> const std::set<std::string>&
{
    static const std::set<std::string> none;
    return m_state.favourites != nullptr ? m_state.favourites->Ids() : none;
}

auto CanvasNodeContext::PresetLibrary() const -> const library::Library*
{
    return m_state.library;
}

auto CanvasNodeContext::Random() -> std::mt19937&
{
    return m_editor.m_random;
}

auto CanvasNodeContext::ChooseFile(const char* title, const std::vector<std::string>& extensions) -> std::optional<std::filesystem::path>
{
    return app::ChooseFile(title, extensions);
}

void CanvasNodeContext::Reveal(const std::filesystem::path& path)
{
    RevealInFinder(path);
}

auto CanvasNodeContext::SyphonServers() -> std::vector<SyphonServer>
{
    std::vector<SyphonServer> servers;
    for (const auto& server : io::ListSyphonServers())
        servers.push_back({server.appName, server.serverName});
    return servers;
}

// --- Edits --------------------------------------------------------------------------------------------

void CanvasNodeContext::Edit(const model::Node& node, const char* label, const char* field, const std::function<void(model::Node&)>& change)
{
    EditNode(node, label, std::string(field) + ":" + SceneGraphId() + ":" + node.id, change);
}

void CanvasNodeContext::EditOnce(const model::Node& node, const char* label, const std::function<void(model::Node&)>& change)
{
    EditNode(node, label, {}, change);
}

void CanvasNodeContext::EndEditIfReleased()
{
    if (ImGui::IsItemDeactivatedAfterEdit())
        m_actions.EndEdit();
}

void CanvasNodeContext::EndEdit()
{
    m_actions.EndEdit();
}

void CanvasNodeContext::EditGraph(const std::function<void(model::Graph&)>& change,
                                  const char* label)
{
    auto errors = m_actions.EditGraph(m_scene, change, label);
    if (!errors.empty())
        ShowErrors(std::move(errors));
}

void CanvasNodeContext::ShowErrors(std::vector<model::GraphError> errors)
{
    m_editor.ShowErrors(std::move(errors));
}

void CanvasNodeContext::EditPerformance(const std::function<void(model::Performance&, model::Graph&)>& change, const char* label)
{
    auto edited = m_performance;
    change(edited, edited.scenes[static_cast<size_t>(m_scene)].graph);
    m_actions.Edit(std::move(edited), label);
    m_actions.EndEdit();
}

void CanvasNodeContext::EditNode(const model::Node& node, const char* label, const std::string& coalesceKey,
                                 const std::function<void(model::Node&)>& change)
{
    const std::string id = node.id;
    auto errors = m_actions.EditGraph(
        m_scene,
        [&](model::Graph& graph) {
            if (model::Node* edited = graph.Find(id))
                change(*edited);
        },
        label, coalesceKey);
    if (!errors.empty())
        m_editor.ShowErrors(std::move(errors));
}

// --- Drawing on the canvas ----------------------------------------------------------------------------

void CanvasNodeContext::ParamPin(const model::Node& node, const InputSpec& spec)
{
    m_editor.DrawPin(node, false, &spec, spec.kind, ImGui::GetFrameHeight());
}

auto CanvasNodeContext::InputRow(const model::Node& node, const InputSpec& spec) -> RowClick
{
    // The row grows to fit a pill, with the label centred beside it.
    const float base = ImGui::GetTextLineHeight() + 4.f;
    const float height = PinRowHeight(base, m_editor.WiresAt(node, false, &spec), PinSide::Left);
    const float left = ImGui::GetCursorScreenPos().x;
    m_editor.DrawPin(node, false, &spec, spec.kind, height);
    ImGui::SameLine(0.f, 6.f);

    const GraphEditor::Pin pin{node.id, false, spec.input, spec.texture, spec.kind};
    const bool accepts = m_editor.Accepts(*m_editor.m_graph, pin);

    if (spec.choice)
    {
        const float rest = left + width - ImGui::GetCursorScreenPos().x;
        return DrawChoiceRow(spec, rest, height, accepts);
    }

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.f + (height - base) * 0.5f);
    ImGui::TextColored(accepts ? CurrentTheme().text : kDim, "%s", spec.label.c_str());
    return RowClick::None;
}

void CanvasNodeContext::OpenPopup(const model::Node& node, int kind)
{
    m_editor.m_popupNode = node.id;
    m_editor.m_popupKind = kind;
    m_editor.m_openNodePopup = true;
    NotePopupPlace();
}

void CanvasNodeContext::Explain(const HelpText& help)
{
    const bool isInPopup = (ImGui::GetCurrentWindow()->Flags & ImGuiWindowFlags_Popup) != 0;
    if (isInPopup) // outside the zoomed canvas
        return ExplainItem(help);

    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        return;

    // A slider also says how to type a number into it.
    const std::string next = AddSliderHint(help.next);
    HelpText hinted = help;
    hinted.next = next;

    if (HelpIsShowing())
        return ExplainCanvasItem(hinted);

    const bool dragging = ImGui::IsMouseDragging(ImGuiMouseButton_Left);

    if (IsHoveredForTip(help) && !dragging)
        m_editor.m_bodyTooltip = PlainTip(hinted);
}

auto CanvasNodeContext::Wheel(ImVec2 min, ImVec2 max) -> float
{
    // Remembered on screen: next frame decides, before the canvas starts, whether the wheel pans it.
    const ImVec2 screenMin = ed::CanvasToScreen(min);
    const ImVec2 screenMax = ed::CanvasToScreen(max);
    m_editor.m_wheelAreas.push_back({screenMin.x, screenMin.y, screenMax.x, screenMax.y});
    return ImGui::IsMouseHoveringRect(min, max, false) ? m_editor.m_areaWheel : 0.f;
}

auto CanvasNodeContext::PresetBrowser(const model::Node& node) -> PresetBrowserState&
{
    return m_editor.m_browsers[SceneGraphId() + ":" + node.id];
}

auto CanvasNodeContext::FoldKey(const model::Node& node, const std::string& heading) const
    -> std::string
{
    return SceneGraphId() + ":" + node.id + ":" + heading;
}

auto CanvasNodeContext::IsFoldOpen(const model::Node& node, const std::string& heading) const
    -> bool
{
    return m_editor.m_openFolds.contains(FoldKey(node, heading));
}

void CanvasNodeContext::ToggleFold(const model::Node& node, const std::string& heading)
{
    const std::string key = FoldKey(node, heading);

    if (m_editor.m_openFolds.erase(key) == 0)
        m_editor.m_openFolds.insert(key);
}

void CanvasNodeContext::NoteClosedFoldRow(const model::Node& node, const std::string& heading)
{
    m_editor.m_closedFoldRows.push_back({node.id, heading, FoldKey(node, heading),
                                         ImGui::GetItemRectMin(), ImGui::GetItemRectMax()});
}

auto CanvasNodeContext::ShowsColourRows() const -> bool
{
    return true;
}

auto CanvasNodeContext::ColourPicker() -> ColourPickerState&
{
    return m_editor.m_colourPicker;
}

void CanvasNodeContext::NotePopupPlace()
{
    m_editor.m_colourPicker.besideMin = ToScreen(ImGui::GetItemRectMin());
    m_editor.m_colourPicker.besideMax = ToScreen(ImGui::GetItemRectMax());
}

auto CanvasNodeContext::ToScreen(ImVec2 point) const -> ImVec2
{
    return ed::CanvasToScreen(point);
}

auto CanvasNodeContext::VisibleArea() const -> ScreenRect
{
    const ImVec2 min = m_editor.m_canvasMin;
    const ImVec2 max = m_editor.m_canvasMax;
    return {min.x, min.y, max.x, max.y};
}

// --- Helpers ------------------------------------------------------------------------------------------

auto CanvasNodeContext::SceneGraphId() const -> const std::string&
{
    return m_performance.scenes[static_cast<size_t>(m_scene)].id;
}

auto CanvasNodeContext::LibraryId(const std::filesystem::path& preset) const -> std::string
{
    if (m_state.library == nullptr || preset.empty())
        return {};
    std::string id = m_state.library->IdForPath(preset);
    return !id.empty() && m_state.library->Find(id) != nullptr ? id : std::string();
}

} // namespace gv::app
