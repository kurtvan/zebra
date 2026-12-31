#pragma once

// The NodeContext a node's own controls are drawn and used through in the 3D graph and in the Node
// settings pane, also deep in groups, where the app's own context can't reach. SceneNodes finds the
// node and gives it the right one.

#include "app/LevelContext.hpp"
#include "graphview/Wishes.hpp"
#include "model/Groups.hpp"

#include <functional>
#include <optional>

namespace gv::app {

/// Edits one node as the app edits those in the scene: for one in groups, an edit is one of the
/// outermost group. Everything else a node does (pictures, lists, playing) goes to the app.
class LevelEditor : public LevelContext
{
public:
    using Change = std::function<void(model::Node&)>;

    /// `graph` is what the node is read from: the level's own, or the flat one, where it can have
    /// another id than in `name`.
    LevelEditor(NodeContext& app,
                const model::Graph& graph,
                const model::SignalValues& signals,
                graphview::NodeName name);

    void Edit(const model::Node& node,
              const char* label,
              const char* field,
              const Change& change) override;
    void EditOnce(const model::Node& node, const char* label, const Change& change) override;
    void EndEditIfReleased() override;
    void EndEdit() override;
    void ShowErrors(std::vector<model::GraphError> errors) override;

    void ToggleFavourite(const Path& preset) override;
    auto ChooseFile(const char* title, const std::vector<std::string>& extensions)
        -> std::optional<Path> override;
    void Reveal(const Path& path) override;
    void ToggleSwitcherHold(const Node& node, int input) override;
    void ResumeSwitcher(const Node& node) override;
    void GoLiveOnInput(const Node& node, int input) override;
    void ResetShader(const Node& node) override;

    auto Thumbnail(const Path& preset, ImVec2 min, ImVec2 max) -> unsigned int override;
    auto InputRow(const Node& node, const InputSpec& spec) -> RowClick override;
    void ParamPin(const Node& node, const InputSpec& spec) override;
    void OpenPopup(const Node& node, int kind) override;
    void Explain(const HelpText& help) override;
    auto Wheel(ImVec2 min, ImVec2 max) -> float override;
    auto IsFoldOpen(const Node& node, const std::string& heading) const -> bool override;
    void ToggleFold(const Node& node, const std::string& heading) override;
    void NoteClosedFoldRow(const Node& node, const std::string& heading) override;

private:
    /// The outermost group round the node. Null: it's gone, or there's none.
    auto FindOuterGroup() const -> const model::Node*;
    auto HasAnotherId(const model::Node& node) const -> bool;
    /// `node` under the id it has in its group.
    auto Named(const model::Node& node) const -> model::Node;
    /// `change`, to be made to the node from the outermost group.
    auto ChangeInGroup(const Change& change) const -> Change;

    NodeContext& m_app;
    graphview::NodeName m_name;
};

/// The nodes of the scene of `app` by name, to draw or edit, whichever group they're in. Good for
/// one frame. Laying out the groups is work, so it's done once, and only if it's needed.
class SceneNodes
{
public:
    /// Can edit the node, and with it the scene: it has copies.
    using Use = std::function<void(const model::Node&, NodeContext&)>;

    explicit SceneNodes(NodeContext& app)
        : m_app(app)
    {
    }

    /// Gives `use` the node called `name`, read as the 3D graph reads it (ReadSceneBlocks.hpp).
    /// Returns whether it's there.
    auto With(const graphview::NodeName& name, const Use& use) -> bool;

private:
    struct FlatScene {
        model::FlatGraph graph;
        model::SignalValues signals;
    };

    auto Flat() -> const FlatScene&;
    void UseWith(const graphview::NodeName& name,
                 const model::Node& node,
                 const model::Graph& graph,
                 const model::SignalValues& signals,
                 const Use& use);

    NodeContext& m_app;
    std::optional<FlatScene> m_flat;
};

} // namespace gv::app
