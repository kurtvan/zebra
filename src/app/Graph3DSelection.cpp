// The 3D graph's edits of all that's selected. See Graph3DSelection.hpp.

#include "app/Graph3DSelection.hpp"

#include "app/Deleting.hpp"
#include "app/Graph3DArrange.hpp"
#include "app/Graph3DWires.hpp"
#include "app/SelectionEdits.hpp"
#include "model/Groups.hpp"

#include <algorithm>
#include <functional>

namespace gv::app {

using graphview::NodeName;
using graphview::PickedAct;
using graphview::PickedWish;

namespace {

using Errors = std::vector<model::GraphError>;
using Ids = std::vector<std::string>;

/// The groups round what's selected, outermost first. It's all on one level.
auto PathOf(const PickedWish& wish) -> Ids
{
    if (!wish.nodes.empty())
        return wish.nodes.front().path;

    return wish.wires.empty() ? Ids{} : wish.wires.front().node.path;
}

auto IdsOf(const PickedWish& wish) -> Ids
{
    Ids ids;
    for (const NodeName& name : wish.nodes)
        ids.push_back(name.node);
    return ids;
}

/// Edits the level as one undo step. `change` returns the nodes it makes there.
auto EditLevel(const Ids& path,
               NodeContext& app,
               const char* label,
               const std::function<Ids(model::Graph&)>& change) -> std::vector<NodeName>
{
    Ids made;
    const auto edit = [&](model::Graph& scene) { made = change(*model::GraphInside(scene, path)); };
    app.EditGraph(edit, label);

    std::vector<NodeName> names;
    const model::Graph* level = model::GraphInside(app.SceneGraph(), path);
    for (const std::string& id : made)
    {
        const bool isThere = level != nullptr && level->Find(id) != nullptr; // else it was refused
        if (isThere)
            names.push_back({path, id});
    }
    return names;
}

void Append(Errors& errors, const Errors& more)
{
    errors.insert(errors.end(), more.begin(), more.end());
}

/// Whether one of the group's own pins or sliders leads to this node in it.
auto IsPartOf(const model::Node& group, const std::string& id) -> bool
{
    const auto& params = model::ParamsOf<model::GroupParams>(group);
    const auto leadsTo = [&](const model::GroupPort& port) { return port.node == id; };
    return std::ranges::any_of(params.inputs, leadsTo) ||
           std::ranges::any_of(params.outputs, leadsTo) ||
           std::ranges::any_of(params.settings, leadsTo);
}

/// Takes the nodes out of `ids` that are part of the group round them, and says which: they can't
/// be `done` ("deleted") in there.
auto LeaveOutPartsOfGroup(const Ids& path, Ids& ids, const char* done, NodeContext& app) -> Errors
{
    const model::Node* group = GroupRound(app.SceneGraph(), path);
    if (group == nullptr)
        return {};

    const model::Graph& level = *model::GraphInside(app.SceneGraph(), path);
    std::string titles;
    std::erase_if(ids, [&](const std::string& id) {
        const model::Node* node = level.Find(id);
        const bool isPart = node != nullptr && IsPartOf(*group, id);
        if (isPart)
            titles += (titles.empty() ? "" : ", ") + NodeTitle(*node, app);
        return isPart;
    });
    if (titles.empty())
        return {};

    return {{"", "Can't be " + std::string(done) + " in here yet: " + titles +
                     ". The group's own pins or sliders lead there. To ungroup it first, go out "
                     "with Esc, click the group and press Shift+Cmd+G."}};
}

/// Whether it's the block at a group's edge that has its pins, from the inside.
auto IsGroupsOwnPins(const std::string& id) -> bool
{
    return id == graphview::kInputsNode || id == graphview::kOutputsNode;
}

/// Takes the nodes out of `ids` that can't be deleted, and says why.
auto LeaveOutWhatStaysThere(const Ids& path, Ids& ids, NodeContext& app) -> Errors
{
    Errors errors;
    if (std::erase_if(ids, IsGroupsOwnPins) > 0)
        errors.push_back({"", "A group's own pins can't be deleted. To delete the whole group, "
                              "press Esc to go out of it first."});
    Append(errors, LeaveOutPartsOfGroup(path, ids, "deleted", app));

    Deletion wanted{.nodes = std::move(ids)};
    Append(errors, LeaveOutWhatStays(*model::GraphInside(app.SceneGraph(), path), wanted));
    ids = std::move(wanted.nodes);
    return errors;
}

/// The wires that go into these pins. A group's own stay, and `errors` says why.
auto WiresInto(const std::vector<graphview::PinName>& pins,
               const model::Graph& scene,
               Errors& errors) -> std::vector<model::Wire>
{
    std::vector<model::Wire> wires;
    Errors refused; // once: it's the same for each of them
    for (const graphview::PinName& pin : pins)
    {
        if (const model::Wire* wire = WireInto(scene, pin))
        {
            wires.push_back(*wire);
            continue;
        }

        const std::optional<WireEdit> edit = WireEditFor(graphview::RewireWish{.was = pin}, scene);
        if (edit) // else it has gone
            refused = WhyNot(*edit, scene);
    }
    Append(errors, refused);
    return wires;
}

/// What can go goes, in one step, and what stays is said.
void Delete(const PickedWish& wish, const Ids& path, Ids ids, NodeContext& app)
{
    Errors errors = LeaveOutWhatStaysThere(path, ids, app);
    Deletion deletion{.nodes = std::move(ids)};
    deletion.wires = WiresInto(wish.wires, app.SceneGraph(), errors);

    if (!errors.empty())
        app.ShowErrors(std::move(errors));
    if (deletion.IsEmpty())
        return;

    const auto remove = [&](model::Graph& level) {
        DeleteFrom(level, deletion);
        return Ids{};
    };
    EditLevel(path, app, DeleteLabel(deletion), remove);
}

auto Duplicate(const Ids& path, const Ids& ids, NodeContext& app) -> std::vector<NodeName>
{
    const Ids copyable = CopyableAmong(*model::GraphInside(app.SceneGraph(), path), ids);
    if (copyable.empty())
        return {};

    const auto copy = [&](model::Graph& level) { return CopyBeside(level, copyable); };
    return EditLevel(path, app, DuplicateLabel(copyable.size()), copy);
}

/// All of them, or none.
auto Group(const Ids& path, Ids ids, NodeContext& app) -> std::vector<NodeName>
{
    const model::Graph& level = *model::GraphInside(app.SceneGraph(), path);
    Errors errors = WhyNotGrouped(level, ids);
    if (std::ranges::any_of(ids, IsGroupsOwnPins))
        errors.push_back({"", "A group's own pins can't go in another group."});
    Append(errors, LeaveOutPartsOfGroup(path, ids, "grouped", app));
    if (!errors.empty())
    {
        app.ShowErrors(std::move(errors));
        return {};
    }
    if (!model::CanGroup(level, ids))
        return {};

    const auto group = [&](model::Graph& graph) { return Ids{model::GroupNodes(graph, ids)}; };
    return EditLevel(path, app, kGroupLabel, group);
}

/// All the groups among them, or none.
auto Ungroup(const Ids& path, const Ids& ids, NodeContext& app) -> std::vector<NodeName>
{
    Ids groups = GroupsAmong(*model::GraphInside(app.SceneGraph(), path), ids);
    Errors errors = LeaveOutPartsOfGroup(path, groups, "ungrouped", app);
    if (!errors.empty())
    {
        app.ShowErrors(std::move(errors));
        return {};
    }
    if (groups.empty())
        return {};

    const auto ungroup = [&](model::Graph& level) { return UngroupEach(level, groups); };
    return EditLevel(path, app, UngroupLabel(groups.size()), ungroup);
}

/// Folds them all up, or opens them all. Nothing to change: no step.
void Expand(const Ids& path, const Ids& ids, bool isExpanded, NodeContext& app)
{
    const model::Graph& level = *model::GraphInside(app.SceneGraph(), path);
    const auto changes = std::ranges::count_if(ids, [&](const std::string& id) {
        const model::Node* node = level.Find(id);
        return node != nullptr && node->expanded != isExpanded;
    });
    if (changes == 0)
        return;

    const auto set = [&](model::Graph& graph) {
        SetExpanded(graph, ids, isExpanded);
        return Ids{};
    };
    EditLevel(path, app, ExpandLabel(isExpanded, static_cast<std::size_t>(changes)), set);
}

/// Switches the previews that the 3D graph shows. A Number node's graph is left as it is.
void SwitchPreviews(const Ids& path, Ids ids, bool isOn, NodeContext& app)
{
    const model::Graph& level = *model::GraphInside(app.SceneGraph(), path);
    std::erase_if(ids, [&](const std::string& id) {
        const model::Node* node = level.Find(id);
        return node == nullptr || !HasScreenPreview(*node) || node->preview == isOn;
    });
    if (ids.empty())
        return;

    const auto set = [&](model::Graph& graph) {
        SetPreview(graph, ids, isOn);
        return Ids{};
    };
    EditLevel(path, app, PreviewLabel(isOn, ids.size()), set);
}

} // namespace

auto WhatFits(const PickedWish& picked, const model::Graph& scene) -> std::vector<PickedAct>
{
    if (!picked.wires.empty())
        return {PickedAct::TurnEnds, PickedAct::Delete};

    const model::Graph* level = model::GraphInside(scene, PathOf(picked));
    const Ids ids = IdsOf(picked);
    const bool isAnyFree = level != nullptr && !CopyableAmong(*level, ids).empty();
    if (!isAnyFree)
        return {}; // the Viewport, or a group's own pins

    const auto isOnLevel = [&](const std::string& id) { return level->Find(id) != nullptr; };
    std::vector<PickedAct> acts{PickedAct::Duplicate};
    if (model::CanGroup(*level, ids))
        acts.push_back(PickedAct::Group);
    if (std::ranges::count_if(ids, isOnLevel) > 1)
        acts.push_back(PickedAct::Arrange);

    acts.push_back(PickedAct::Delete);
    return acts;
}

auto EditSelection(const PickedWish& wish, NodeContext& app, const BlockScreens& screens)
    -> std::vector<NodeName>
{
    const Ids path = PathOf(wish);
    if (model::GraphInside(app.SceneGraph(), path) == nullptr)
        return {};

    Ids ids = IdsOf(wish);

    switch (wish.act)
    {
        case PickedAct::Delete:
            Delete(wish, path, std::move(ids), app);
            return {};
        case PickedAct::Duplicate:
            return Duplicate(path, ids, app);
        case PickedAct::Group:
            return Group(path, std::move(ids), app);
        case PickedAct::Ungroup:
            return Ungroup(path, ids, app);
        case PickedAct::Arrange:
            Arrange({path, std::move(ids)}, app, screens);
            return {};
        case PickedAct::Collapse:
        case PickedAct::Expand:
            Expand(path, ids, wish.act == PickedAct::Expand, app);
            return {};
        case PickedAct::ShowPreview:
        case PickedAct::HidePreview:
            SwitchPreviews(path, std::move(ids), wish.act == PickedAct::ShowPreview, app);
            return {};
        case PickedAct::TurnEnds: // the hands': it's no edit
            return {};
    }
    return {};
}

} // namespace gv::app
