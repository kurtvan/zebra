// The Node settings pane's contents: every setting of the node selected on the graph or in the
// editor view, drawn by the code that draws them on the node, with more room. It's a mirror:
// nothing is found only here.

#include "app/GraphEditor.hpp"

#include "app/Help.hpp"

#include "app/PaneNodeContext.hpp"
#include "app/SettingsHint.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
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

} // namespace

void GraphEditor::DrawNodeSettings(ShellState& state, AppActions& actions, int scene)
{
    ForgetCanvasesOfClosedShow(state.showNumber);
    OpenSceneCanvas(state.document->Get(), scene);
    NoteLiveNodes(state, scene); // the canvas isn't drawn while the editor view is open

    const model::Node* found = m_graph->Find(SelectedNode(m_sceneId));

    if (found == nullptr)
    {
        const std::string hint = DescribeSettingsSelection(m_canvas->selectedNodes.size());
        DimTextWrapped("%s", hint.c_str());
        return;
    }

    // A copy: an edit replaces the graph while the node is still being drawn from.
    const model::Node node = *found;
    PaneNodeContext context(*this, state, actions, scene);
    context.width = std::max(ImGui::GetContentRegionAvail().x, kNarrowestSettings);

    ImGui::PushID(node.id.c_str());
    DrawSettingsTitle(node, context);
    ImGui::PushItemWidth(context.width);
    DrawNodeBody(node, context);
    ImGui::PopItemWidth();
    DrawSettingsPopup(node.id, context);
    ImGui::PopID();
}

void GraphEditor::DrawSettingsPopup(const std::string& node, PaneNodeContext& context)
{
    const std::optional<int> opened = context.OpenedPopup();

    if (opened)
    {
        m_settingsPopup = *opened;
        ImGui::OpenPopup("node-popup");
    }

    if (!ImGui::BeginPopup("node-popup"))
        return;

    // Found again: a control above may have replaced the graph.
    if (const model::Node* found = context.SceneGraph().Find(node))
    {
        const model::Node shown = *found;
        context.width = Ui(shown.type).width; // a list is as wide as it is on the node
        DrawNodePopup(shown, m_settingsPopup, context);
    }

    ImGui::EndPopup();
}

} // namespace gv::app
