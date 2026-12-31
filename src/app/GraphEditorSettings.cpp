// The Node settings pane's contents: every setting of the node selected on the graph or in the
// editor view, drawn by the code that draws them on the node, with more room. It's a mirror:
// nothing is found only here.

#include "app/GraphEditor.hpp"

#include "app/Help.hpp"

#include "app/LevelEditor.hpp"
#include "app/PaneNodeContext.hpp"
#include "app/SettingsHint.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "app/nodes/ColourPicker.hpp"
#include "model/nodes/NodeHelp.hpp"

#include <algorithm>

namespace gv::app {

namespace {

constexpr float kNarrowestSettings = 120.f;

/// The node's name, and its type where that says more.
void DrawSettingsTitle(const model::Node& node, NodeContext& context)
{
    const std::string title = NodeTitle(node, context);
    const std::string type = model::Def(node.type).displayName;
    ImGui::TextUnformatted(title.c_str());

    const model::NodeHelp help = model::HelpFor(node);
    ExplainItemWithOption({.name = title, .what = help.what, .next = help.next});

    if (title != type)
    {
        ImGui::SameLine();
        ImGui::TextColored(kDim, "%s", type.c_str());
    }

    ImGui::Separator();
}

/// `node`'s title and everything on it, as wide as `context` says.
void DrawSettings(const model::Node& node, NodeContext& context)
{
    ImGui::PushID(node.id.c_str());
    DrawSettingsTitle(node, context);
    ImGui::PushItemWidth(context.width);
    DrawNodeBody(node, context);
    ImGui::PopItemWidth();
    ImGui::PopID();
}

} // namespace

void GraphEditor::DrawNodeSettings(ShellState& state, AppActions& actions, int scene)
{
    ForgetCanvasesOfClosedShow(state.showNumber);
    OpenSceneCanvas(state.document->Get(), scene);
    NoteLiveNodes(state, scene); // the canvas isn't drawn while the editor view is open

    const std::vector<graphview::NodeName> selected = SelectedAnywhere();
    PaneNodeContext pane(*this, state, actions, scene);
    pane.width = std::max(ImGui::GetContentRegionAvail().x, kNarrowestSettings);

    const auto draw = [&](const model::Node& node, NodeContext& context) {
        pane.TellWiresOf(context);
        DrawSettings(node, context);
        pane.TellWiresOf(pane);
    };
    const bool isDrawn = selected.size() == 1 && SceneNodes(pane).With(selected.front(), draw);

    if (!isDrawn)
    {
        const std::string hint = DescribeSettingsSelection(selected.size());
        DimTextWrapped("%s", hint.c_str());
        return;
    }

    DrawSettingsPopup(selected.front(), pane);
}

void GraphEditor::DrawSettingsPopup(const graphview::NodeName& node, PaneNodeContext& context)
{
    const std::optional<int> opened = context.OpenedPopup();
    ImGui::PushID(node.node.c_str());

    if (opened)
    {
        m_settingsPopup = *opened;
        ImGui::OpenPopup("node-popup");
    }

    DrawOpenSettingsPopup(node, context);
    ImGui::PopID();
}

void GraphEditor::DrawOpenSettingsPopup(const graphview::NodeName& node, PaneNodeContext& context)
{
    const NodePopup popup("node-popup", m_settingsPopup, context);
    if (!popup.IsOpen())
        return;

    // Found again: a control above may have replaced the graph.
    SceneNodes(context).With(node, [&](const model::Node& shown, NodeContext& its) {
        its.width = Ui(shown.type).width; // a list is as wide as it is on the node
        DrawNodePopup(shown, m_settingsPopup, its);
    });
}

} // namespace gv::app
