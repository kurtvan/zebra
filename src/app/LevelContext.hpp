#pragma once

// The NodeContext a node is read through when a scene is described as blocks (ReadSceneBlocks.cpp).
// It answers for one level, the scene or the inside of a group, where the app's own context only
// knows the scene. The app and the engine know a node inside a group by its id in the flat graph
// (model/Groups.hpp), so questions about one are passed on under that id.
//
// For reading only: edits and drawing do nothing.

#include "app/nodes/NodeUi.hpp"
#include "model/Groups.hpp"

#include <string>
#include <utility>
#include <vector>

namespace gv::app {

class LevelContext final : public NodeContext
{
public:
    /// `path`: the groups round the level, outermost first. `signals`: by the ids on the level.
    LevelContext(NodeContext& app,
                 const model::Graph& graph,
                 const model::FlatGraph& flat,
                 std::vector<std::string> path,
                 const model::SignalValues& signals)
        : m_app(app)
        , m_graph(graph)
        , m_flat(flat)
        , m_path(std::move(path))
        , m_signals(signals)
    {
    }

    /// What the app and the engine call `node`.
    auto FlatIdOf(const model::Node& node) const -> std::string
    {
        const bool isKnownAsItIs = m_path.empty() || node.type == model::NodeType::Group;

        if (isKnownAsItIs)
            return node.id;

        std::vector<std::string> path = m_path;
        path.push_back(node.id);
        return model::FlatIdOf(m_flat, path);
    }

    using Node = model::Node;
    using Path = std::filesystem::path;
    using VideoIs = std::optional<std::pair<bool, std::string>>;

    // Kept short: every answer is the level's, or the app's passed on.
    // clang-format off

    // The level.
    auto SceneGraph() const -> const model::Graph& override { return m_graph; }
    auto Signals() const -> model::SignalValues override { return m_signals; }

    // About a node: the app is asked by the id it knows.
    auto IsLivePreset(const Node& node) const -> bool override
    { return m_app.IsLivePreset(AsAppKnows(node)); }
    auto IsLiveVideo(const Node& node) const -> bool override
    { return m_app.IsLiveVideo(AsAppKnows(node)); }
    auto VideoState(const Node& node) const -> VideoIs override
    { return m_app.VideoState(AsAppKnows(node)); }
    auto Switcher(const Node& node) const -> std::optional<engine::SwitcherState> override
    { return m_app.Switcher(AsAppKnows(node)); }
    auto ParticlesAlive(const Node& node) const -> std::optional<int> override
    { return m_app.ParticlesAlive(AsAppKnows(node)); }
    auto NodeError(const Node& node) const -> std::string override
    { return m_app.NodeError(AsAppKnows(node)); }
    auto NodePicture(const Node& node) const -> std::optional<NodePictureView> override
    { return m_app.NodePicture(AsAppKnows(node)); }
    auto PresetBrowser(const Node& node) -> PresetBrowserState& override
    { return m_app.PresetBrowser(AsAppKnows(node)); }
    auto IsFoldOpen(const Node& node, const std::string& heading) const -> bool override
    { return m_app.IsFoldOpen(AsAppKnows(node), heading); }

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

    // Edits, playing and drawing: not while reading.
    void Edit(const Node&, const char*, const char*, const std::function<void(Node&)>&) override {}
    void EditOnce(const Node&, const char*, const std::function<void(Node&)>&) override {}
    void EndEditIfReleased() override {}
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

private:
    /// `node` under the id the app and the engine know it by.
    auto AsAppKnows(const model::Node& node) const -> model::Node
    {
        model::Node known = node;
        known.id = FlatIdOf(node);
        return known;
    }

    NodeContext& m_app;
    const model::Graph& m_graph;
    const model::FlatGraph& m_flat;
    const std::vector<std::string> m_path;
    const model::SignalValues& m_signals;
};

} // namespace gv::app
