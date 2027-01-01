#pragma once

// The NodeContext a node's own controls are drawn through on its block, and in what opens beside
// it. It passes everything on to the app's but what has to do with drawing: a block is zoomed, its
// pins are the 3D graph's, and what a control says or opens belongs on the screen, not the block.

#include "app/LevelEditor.hpp"
#include "common/ThumbnailVisible.hpp"

#include <optional>

namespace ImGuiEx {
struct Canvas;
}

namespace gv::app {

/// A control's list: `kind` as NodeContext::OpenPopup has it.
struct BlockList {
    graphview::NodeName node;
    int kind{0};
};

class BlockContext final : public LevelEditor
{
public:
    /// `signals`: the app's, worked out once.
    BlockContext(NodeContext& app, const model::SignalValues& signals);

    graphview::NodeName node{};         //!< The one being drawn, by its groups.
    ImGuiEx::Canvas* canvas{nullptr};   //!< What zooms it. Null: it isn't zoomed.
    ScreenRect block{};                 //!< With `canvas`: all of the block, on the screen.
    ScreenRect pane{};                  //!< The graph's: the picker opens in it.
    std::optional<BlockList> asksFor{}; //!< The list that a control was clicked for.

    // The scene as it is now: an edit replaces it.
    auto SceneGraph() const -> const model::Graph& override;
    void EditGraph(const std::function<void(model::Graph&)>& change, const char* label) override;
    void EditPerformance(const std::function<void(model::Performance&, model::Graph&)>& change,
                         const char* label) override;

    auto Thumbnail(const Path& preset, ImVec2 min, ImVec2 max) -> unsigned int override;
    auto InputRow(const Node& of, const InputSpec& spec) -> RowClick override;
    void ParamPin(const Node& of, const InputSpec& spec) override;
    void OpenPopup(const Node& of, int kind) override;
    void Explain(const HelpText& help) override;
    auto Wheel(ImVec2 min, ImVec2 max) -> float override;

private:
    auto OnScreen(ImVec2 point) const -> ImVec2;

    NodeContext& m_app;
};

} // namespace gv::app
