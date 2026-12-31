#pragma once

// The NodeContext the node canvas hands to each node's UI (nodes/NodeUi.hpp): the app's state for the scene
// being drawn, and edits through AppActions::EditGraph. Tests fake the same interface in tests/nodes/NodeTestKit.hpp.

#include "app/GraphEditor.hpp"
#include "app/nodes/NodeUi.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gv::app {

class AppActions;
struct ShellState;

/// What nodes draw with on the canvas: the app's state, and edits through AppActions::EditGraph.
class CanvasNodeContext : public NodeContext
{
public:
    CanvasNodeContext(GraphEditor& editor, ShellState& state, AppActions& actions, int scene);

    // The show and the engine.
    auto Performance() const -> const model::Performance& override;
    auto SceneGraph() const -> const model::Graph& override;
    auto Live() const -> bool override;
    auto IsLivePreset(const model::Node& node) const -> bool override;
    auto IsLiveVideo(const model::Node& node) const -> bool override;
    auto NodeError(const model::Node& node) const -> std::string override;
    auto Switcher(const model::Node& node) const -> std::optional<engine::SwitcherState> override;
    void ToggleSwitcherHold(const model::Node& node, int input) override;
    void ResumeSwitcher(const model::Node& node) override;
    void GoLiveOnInput(const model::Node& node, int input) override;
    void ResetShader(const model::Node& node) override;
    auto SceneReady() const -> bool override;
    auto VideoState(const model::Node& node) const
        -> std::optional<std::pair<bool, std::string>> override;
    auto ParticlesAlive(const model::Node& node) const -> std::optional<int> override;
    auto Signals() const -> model::SignalValues override;
    auto SignalInputs() const -> model::SignalInputs override;

    // Files, pictures and the library.
    auto FileExists(const std::filesystem::path& path) const -> bool override;
    auto TexturesOf(const std::filesystem::path& preset) -> const std::vector<std::string>& override;
    auto NodePicture(const model::Node& node) const -> std::optional<NodePictureView> override;
    auto Thumbnail(const std::filesystem::path& preset, ImVec2 min, ImVec2 max) -> unsigned int override;
    auto IsFavourite(const std::filesystem::path& preset) const -> std::optional<bool> override;
    void ToggleFavourite(const std::filesystem::path& preset) override;
    auto FavouriteIds() const -> const std::set<std::string>& override;
    auto PresetLibrary() const -> const library::Library* override;
    auto Random() -> std::mt19937& override;
    auto ChooseFile(const char* title, const std::vector<std::string>& extensions) -> std::optional<std::filesystem::path> override;
    void Reveal(const std::filesystem::path& path) override;
    auto SyphonServers() -> std::vector<SyphonServer> override;

    // Edits.
    void Edit(const model::Node& node, const char* label, const char* field, const std::function<void(model::Node&)>& change) override;
    void EditOnce(const model::Node& node, const char* label, const std::function<void(model::Node&)>& change) override;
    void EndEditIfReleased() override;
    void EndEdit() override;
    void EditGraph(const std::function<void(model::Graph&)>& change, const char* label) override;
    void ShowErrors(std::vector<model::GraphError> errors) override;
    void EditPerformance(const std::function<void(model::Performance&, model::Graph&)>& change, const char* label) override;

    // Drawing on the canvas.
    void ParamPin(const model::Node& node, const InputSpec& spec) override;
    auto InputRow(const model::Node& node, const InputSpec& spec) -> RowClick override;
    void OpenPopup(const model::Node& node, int kind) override;
    void Explain(const HelpText& help) override;
    auto Wheel(ImVec2 min, ImVec2 max) -> float override;
    auto PresetBrowser(const model::Node& node) -> PresetBrowserState& override;
    auto IsFoldOpen(const model::Node& node, const std::string& heading) const -> bool override;
    void ToggleFold(const model::Node& node, const std::string& heading) override;
    void NoteClosedFoldRow(const model::Node& node, const std::string& heading) override;
    auto ShowsColourRows() const -> bool override;
    auto ColourPicker() -> ColourPickerState& override;

protected:
    /// The last item is what the popup is opened from: the picker goes beside it.
    void NotePopupPlace();
    /// Where `point`, as ImGui has it while drawing, is on screen.
    virtual auto ToScreen(ImVec2 point) const -> ImVec2;
    /// The part of the screen nodes are drawn in.
    virtual auto VisibleArea() const -> ScreenRect;

private:
    auto SceneGraphId() const -> const std::string&;
    /// What m_editor's open headings are kept by.
    auto FoldKey(const model::Node& node, const std::string& heading) const -> std::string;
    /// The library's id for `preset`, or empty when the library doesn't have it.
    auto LibraryId(const std::filesystem::path& preset) const -> std::string;
    void EditNode(const model::Node& node, const char* label, const std::string& coalesceKey, const std::function<void(model::Node&)>& change);

    GraphEditor& m_editor;
    ShellState& m_state;
    AppActions& m_actions;
    const int m_scene;
    const model::Performance& m_performance;
    const bool m_live;
};

} // namespace gv::app
