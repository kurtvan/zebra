// The NodeContext the Node settings pane hands to a node's UI (GraphEditorSettings.cpp): the
// canvas's own, but for what is drawn on the canvas alone. The same controls make the same edits;
// a wire shows as a dot, and is made on the graph.
#pragma once

#include "app/CanvasNodeContext.hpp"

#include <optional>

namespace gv::app {

class PaneNodeContext final : public CanvasNodeContext
{
public:
    using CanvasNodeContext::CanvasNodeContext;

    void ParamPin(const model::Node& node, const InputSpec& spec) override;
    auto InputRow(const model::Node& node, const InputSpec& spec) -> RowClick override;
    void OpenPopup(const model::Node& node, int kind) override;
    void Explain(const HelpText& help) override;
    auto Wheel(ImVec2 min, ImVec2 max) -> float override;
    auto FoldsCanClose() const -> bool override
    {
        return false;
    }

    /// The control whose list was opened this frame, if any.
    [[nodiscard]] auto OpenedPopup() const -> std::optional<int>
    {
        return m_openedPopup;
    }

protected:
    auto ToScreen(ImVec2 point) const -> ImVec2 override;
    auto VisibleArea() const -> ScreenRect override;

private:
    std::optional<int> m_openedPopup;
};

} // namespace gv::app
