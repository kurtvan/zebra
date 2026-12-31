#pragma once

// The NodeContext a node is read through when a scene is described as blocks (ReadSceneBlocks.cpp).
// It answers for the graph the node is in, with that graph's signals worked out once, and asks the
// app the rest. Nodes in groups are read in the flat graph (model/Groups.hpp): there they have the
// ids the app and the engine know, and the wires that come from outside their group.
//
// For reading only: edits and drawing do nothing. LevelEditor.hpp has one that does both.

#include "app/nodes/NodeUi.hpp"

namespace gv::app {

class LevelContext : public NodeContext
{
public:
    /// `signals`: by the ids in `graph`.
    LevelContext(NodeContext& app, const model::Graph& graph, const model::SignalValues& signals)
        : m_app(app)
        , m_graph(graph)
        , m_signals(signals)
    {
    }

    using Node = model::Node;
    using Path = std::filesystem::path;
    using VideoIs = std::optional<std::pair<bool, std::string>>;

    // Kept short: every answer is the graph's, or the app's passed on.
    // clang-format off

    // The graph.
    auto SceneGraph() const -> const model::Graph& override { return m_graph; }
    auto WholeScene() const -> const model::Graph& override { return m_app.WholeScene(); }
    auto Signals() const -> model::SignalValues override { return m_signals; }

    // About a node.
    auto IsLivePreset(const Node& node) const -> bool override
    { return m_app.IsLivePreset(node); }
    auto IsLiveVideo(const Node& node) const -> bool override
    { return m_app.IsLiveVideo(node); }
    auto VideoState(const Node& node) const -> VideoIs override
    { return m_app.VideoState(node); }
    auto Switcher(const Node& node) const -> std::optional<engine::SwitcherState> override
    { return m_app.Switcher(node); }
    auto ParticlesAlive(const Node& node) const -> std::optional<int> override
    { return m_app.ParticlesAlive(node); }
    auto NodeError(const Node& node) const -> std::string override
    { return m_app.NodeError(node); }
    auto NodePicture(const Node& node) const -> std::optional<NodePictureView> override
    { return m_app.NodePicture(node); }
    auto PresetBrowser(const Node& node) -> PresetBrowserState& override
    { return m_app.PresetBrowser(node); }
    auto IsFoldOpen(const Node& node, const std::string& heading) const -> bool override
    {
        const bool isKnownById = m_foldsId.empty() || m_foldsId == node.id;
        if (isKnownById)
            return m_app.IsFoldOpen(node, heading);

        Node named = node;
        named.id = m_foldsId;
        return m_app.IsFoldOpen(named, heading);
    }

    // About the show, the library and the Mac.
    auto Performance() const -> const model::Performance& override { return m_app.Performance(); }
    auto Live() const -> bool override { return m_app.Live(); }
    auto SceneReady() const -> bool override { return m_app.SceneReady(); }
    auto SignalInputs() const -> model::SignalInputs override { return m_app.SignalInputs(); }
    auto FileExists(const Path& path) const -> bool override { return m_app.FileExists(path); }
    auto TexturesOf(const Path& preset) -> const std::vector<std::string>& override
    { return m_app.TexturesOf(preset); }
    auto IsFavourite(const Path& preset) const -> std::optional<bool> override
    { return m_app.IsFavourite(preset); }
    auto FavouriteIds() const -> const std::set<std::string>& override
    { return m_app.FavouriteIds(); }
    auto PresetLibrary() const -> const library::Library* override { return m_app.PresetLibrary(); }
    auto Random() -> std::mt19937& override { return m_app.Random(); }
    auto SyphonServers() -> std::vector<SyphonServer> override { return m_app.SyphonServers(); }
    auto FoldsCanClose() const -> bool override { return m_app.FoldsCanClose(); }
    auto ShowsColourRows() const -> bool override { return m_app.ShowsColourRows(); }
    auto ColourPicker() -> ColourPickerState& override { return m_app.ColourPicker(); }

    // Edits, playing and drawing: not while reading.
    void Edit(const Node&, const char*, const char*, const std::function<void(Node&)>&) override {}
    void EditOnce(const Node&, const char*, const std::function<void(Node&)>&) override {}
    void EndEditIfReleased() override {}
    void EndEdit() override {}
    void EditGraph(const std::function<void(model::Graph&)>&, const char*) override {}
    void ShowErrors(std::vector<model::GraphError>) override {}
    void EditPerformance(const std::function<void(model::Performance&, model::Graph&)>&,
                         const char*) override {}
    void ToggleFavourite(const Path&) override {}
    auto ChooseFile(const char*, const std::vector<std::string>&) -> std::optional<Path> override
    { return std::nullopt; }
    void Reveal(const Path&) override {}
    void ToggleSwitcherHold(const Node&, int) override {}
    void ResumeSwitcher(const Node&) override {}
    void GoLiveOnInput(const Node&, int) override {}
    void ResetShader(const Node&) override {}
    auto Thumbnail(const Path&, ImVec2, ImVec2) -> unsigned int override { return 0; }
    auto InputRow(const Node&, const InputSpec&) -> RowClick override { return RowClick::None; }
    void ParamPin(const Node&, const InputSpec&) override {}
    void OpenPopup(const Node&, int) override {}
    void Explain(const HelpText&) override {}
    auto Wheel(ImVec2, ImVec2) -> float override { return 0.f; }
    void ToggleFold(const Node&, const std::string&) override {}
    void NoteClosedFoldRow(const Node&, const std::string&) override {}
    // clang-format on

    /// For reading a node of a group from the flat graph, where it can have another id: the
    /// headings that are open are kept by its own. Empty: by the node's.
    void ReadFoldsAs(std::string id)
    {
        m_foldsId = std::move(id);
    }

private:
    std::string m_foldsId;
    NodeContext& m_app;
    const model::Graph& m_graph;
    const model::SignalValues& m_signals;
};

} // namespace gv::app
