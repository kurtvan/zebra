// The 3D graph's new nodes. See Graph3DAdding.hpp.

#include "app/Graph3DAdding.hpp"

#include "app/LevelContext.hpp"
#include "model/Groups.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace gv::app {

using graphview::CanvasPlace;
using graphview::GroundPlace;
using graphview::NodeName;

namespace {

/// The boxes of a level's nodes: those that were there, and those that weren't.
struct Boxes {
    std::vector<graphview::Rect> old{}, fresh{};
};

/// `before` is the level without the new ones. The nodes at a group's edge make room themselves.
auto SortBoxes(const graphview::Level& level, const model::Graph& before) -> Boxes
{
    Boxes boxes;
    for (const graphview::Node& node : level.nodes)
    {
        const bool isEdge = node.id == graphview::kInputsNode || node.id == graphview::kOutputsNode;
        if (isEdge)
            continue;

        const bool wasThere = before.Find(node.id) != nullptr;
        (wasThere ? boxes.old : boxes.fresh).push_back(BoundsOf(node));
    }
    return boxes;
}

} // namespace

/// Adds it to a copy, to see how big it is there.
auto FindLanding(const GroundPlace& wanted,
                 const AddToLevel& add,
                 NodeContext& app,
                 const BlockScreens& screens) -> Landing
{
    const model::Graph* before = model::GraphInside(app.SceneGraph(), wanted.path);
    if (before == nullptr)
        return {};

    model::Graph trial = app.SceneGraph();
    const std::string added = add(*model::GraphInside(trial, wanted.path), wanted.at);

    const model::SignalValues noSignals;
    LevelContext context(app, trial, noSignals);
    const graphview::Graph shown = graphview::LayOut(ReadSceneBlocks(context, screens));
    const graphview::Picked place = FindNode(shown, NodeName{wanted.path, added});
    if (place.level < 0)
        return {};

    Boxes boxes = SortBoxes(shown.levels[static_cast<std::size_t>(place.level)], *before);
    const graphview::Vec3 way = graphview::WayToClear(boxes.fresh, boxes.old);
    for (graphview::Rect& box : boxes.fresh)
        box = {box.left + way.x, box.bottom + way.y, box.right + way.x, box.top + way.y};

    const CanvasPlace by = graphview::OnCanvas(way);
    const CanvasPlace at{std::round(wanted.at.x + by.x), std::round(wanted.at.y + by.y)};
    return {{wanted.path, at}, std::move(boxes.fresh)};
}

auto AddThere(const Landing& landing, const AddToLevel& add, const char* label, NodeContext& app)
    -> std::optional<NodeName>
{
    if (landing.boxes.empty())
        return std::nullopt;

    const std::vector<std::string>& path = landing.ground.path;
    std::string added;
    const auto addThere = [&](model::Graph& scene) {
        added = add(*model::GraphInside(scene, path), landing.ground.at);
    };
    app.EditGraph(addThere, label);

    const model::Graph* level = model::GraphInside(app.SceneGraph(), path);
    const bool isThere = level != nullptr && level->Find(added) != nullptr;
    return isThere ? std::optional(NodeName{path, added}) : std::nullopt;
}

auto HowToBegin(const model::Graph& scene) -> const char*
{
    const bool isEmpty = std::ranges::all_of(scene.nodes, [](const model::Node& node) {
        return node.type == model::NodeType::Viewport;
    });
    return isEmpty
               ? "Nothing here yet. Right-click to add a node, or drop a preset, video, picture "
                 "or shader here."
               : nullptr;
}

auto Graph3DAdding::Draw(graphview::Hands& hands,
                         const std::string& scene,
                         NodeContext& app,
                         const BlockScreens& screens) -> std::optional<NodeName>
{
    if (std::optional<GroundPlace> clicked = hands.TakeGroundClick())
    {
        m_scene = scene;
        m_ground = std::move(*clicked);
        AddMenuPopup::Open();
    }

    // An undo, or another scene chosen by a cue or a controller: there's nowhere to add to now.
    const bool isGone =
        scene != m_scene || model::GraphInside(app.SceneGraph(), m_ground.path) == nullptr;
    if (isGone)
    {
        AddMenuPopup::Close();
        return std::nullopt;
    }

    const std::optional<AddEntry> picked = m_menu.Draw(app.SceneGraph());
    if (!picked)
        return std::nullopt;

    const auto add = [&](model::Graph& level, CanvasPlace at) {
        return AddEntryNode(level, *picked, at.x, at.y);
    };
    const Landing landing = FindLanding(m_ground, add, app, screens);
    return AddThere(landing, add, AddLabel(*picked).c_str(), app);
}

} // namespace gv::app
