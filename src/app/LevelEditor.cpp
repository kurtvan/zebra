// Drawing and editing nodes in groups. See LevelEditor.hpp.

#include "app/LevelEditor.hpp"

#include <span>
#include <utility>

namespace gv::app {

LevelEditor::LevelEditor(NodeContext& app,
                         const model::Graph& graph,
                         const model::SignalValues& signals,
                         graphview::NodeName name)
    : LevelContext(app, graph, signals)
    , m_app(app)
    , m_name(std::move(name))
{
    width = app.width;
}

// --- Edits --------------------------------------------------------------------------------------

auto LevelEditor::FindOuterGroup() const -> const model::Node*
{
    return m_name.path.empty() ? nullptr : m_app.SceneGraph().Find(m_name.path.front());
}

auto LevelEditor::ChangeInGroup(const Change& change) const -> Change
{
    return [this, &change](model::Node& outer) {
        const std::span<const std::string> path(m_name.path);
        model::Graph& inner = *model::ParamsOf<model::GroupParams>(outer).inner;
        model::Graph* graph = model::GraphInside(inner, path.subspan(1));
        model::Node* edited = graph != nullptr ? graph->Find(m_name.node) : nullptr;

        if (edited != nullptr)
            change(*edited);
    };
}

void LevelEditor::Edit(const model::Node& node,
                       const char* label,
                       const char* field,
                       const Change& change)
{
    if (m_name.path.empty())
        return m_app.Edit(node, label, field, change);

    const model::Node* group = FindOuterGroup();
    if (group == nullptr)
        return;

    // Sliders of two nodes in one group are two undo steps.
    std::string inGroup = field;
    for (const std::string& id : std::span(m_name.path).subspan(1))
        inGroup += ":" + id;
    inGroup += ":" + m_name.node;

    m_app.Edit(*group, label, inGroup.c_str(), ChangeInGroup(change));
}

void LevelEditor::EditOnce(const model::Node& node, const char* label, const Change& change)
{
    if (m_name.path.empty())
        return m_app.EditOnce(node, label, change);

    const model::Node* group = FindOuterGroup();
    if (group != nullptr)
        m_app.EditOnce(*group, label, ChangeInGroup(change));
}

// Kept short: the rest is the app's to do.
// clang-format off
void LevelEditor::EndEditIfReleased() { m_app.EndEditIfReleased(); }
void LevelEditor::EndEdit() { m_app.EndEdit(); }
void LevelEditor::ShowErrors(std::vector<model::GraphError> errors)
{ m_app.ShowErrors(std::move(errors)); }

// --- The Mac, and playing ------------------------------------------------------------------------

void LevelEditor::ToggleFavourite(const Path& preset) { m_app.ToggleFavourite(preset); }
auto LevelEditor::ChooseFile(const char* title, const std::vector<std::string>& extensions)
    -> std::optional<Path>
{ return m_app.ChooseFile(title, extensions); }
void LevelEditor::Reveal(const Path& path) { m_app.Reveal(path); }
void LevelEditor::ToggleSwitcherHold(const Node& node, int input)
{ m_app.ToggleSwitcherHold(node, input); }
void LevelEditor::ResumeSwitcher(const Node& node) { m_app.ResumeSwitcher(node); }
void LevelEditor::GoLiveOnInput(const Node& node, int input) { m_app.GoLiveOnInput(node, input); }
void LevelEditor::ResetShader(const Node& node) { m_app.ResetShader(node); }

// --- Drawing -------------------------------------------------------------------------------------

auto LevelEditor::Thumbnail(const Path& preset, ImVec2 min, ImVec2 max) -> unsigned int
{ return m_app.Thumbnail(preset, min, max); }
auto LevelEditor::InputRow(const Node& node, const InputSpec& spec) -> RowClick
{ return m_app.InputRow(node, spec); }
void LevelEditor::ParamPin(const Node& node, const InputSpec& spec) { m_app.ParamPin(node, spec); }
void LevelEditor::OpenPopup(const Node& node, int kind) { m_app.OpenPopup(node, kind); }
void LevelEditor::Explain(const HelpText& help) { m_app.Explain(help); }
auto LevelEditor::Wheel(ImVec2 min, ImVec2 max) -> float { return m_app.Wheel(min, max); }
void LevelEditor::NoteClosedFoldRow(const Node& node, const std::string& heading)
{ m_app.NoteClosedFoldRow(node, heading); }
// clang-format on

/// In a group, the node can be read from the flat graph under another id. What's kept by id, it's
/// kept by its own.
auto LevelEditor::HasAnotherId(const model::Node& node) const -> bool
{
    return !m_name.path.empty() && node.id != m_name.node;
}

/// A copy, so only for a node that HasAnotherId.
auto LevelEditor::Named(const model::Node& node) const -> model::Node
{
    model::Node named = node;
    named.id = m_name.node;
    return named;
}

auto LevelEditor::IsFoldOpen(const model::Node& node, const std::string& heading) const -> bool
{
    if (HasAnotherId(node))
        return m_app.IsFoldOpen(Named(node), heading);

    return m_app.IsFoldOpen(node, heading);
}

void LevelEditor::ToggleFold(const model::Node& node, const std::string& heading)
{
    if (HasAnotherId(node))
        return m_app.ToggleFold(Named(node), heading);

    m_app.ToggleFold(node, heading);
}

// --- Finding nodes ------------------------------------------------------------------------------

auto SceneNodes::Flat() -> const FlatScene&
{
    if (!m_flat)
        m_flat = FlatScene{model::FlattenGroups(m_app.SceneGraph()), m_app.Signals()};
    return *m_flat;
}

void SceneNodes::UseWith(const graphview::NodeName& name,
                         const model::Node& node,
                         const model::Graph& graph,
                         const model::SignalValues& signals,
                         const Use& use)
{
    LevelEditor editor(m_app, graph, signals, name);
    use(node, editor);
}

auto SceneNodes::With(const graphview::NodeName& name, const Use& use) -> bool
{
    const model::Graph* level = model::GraphInside(m_app.SceneGraph(), name.path);
    const model::Node* found = level != nullptr ? level->Find(name.node) : nullptr;
    if (found == nullptr)
        return false;

    // Copies: an edit replaces the graph while the node is still being drawn from.
    const model::Node node = *found;
    if (name.path.empty())
    {
        use(node, m_app);
        return true;
    }

    // A group in a group isn't in the flat graph. Its numbers aren't told: they'd need its own ids.
    if (node.type == model::NodeType::Group)
    {
        const model::Graph around = *level;
        UseWith(name, node, around, {}, use);
        return true;
    }

    std::vector<std::string> path = name.path;
    path.push_back(name.node);
    const FlatScene& flat = Flat();
    const model::Node* inFlat = flat.graph.graph.Find(model::FlatIdOf(flat.graph, path));
    if (inFlat == nullptr)
        return false;

    UseWith(name, *inFlat, flat.graph.graph, flat.signals, use);
    return true;
}

} // namespace gv::app
