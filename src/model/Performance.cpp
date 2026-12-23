#include "model/Performance.hpp"

#include "model/Groups.hpp"
#include "model/nodes/NodeDef.hpp"

namespace gv::model {

namespace {

/// Every node upstream of the viewport, through every input of each, except the inputs of `switcher` other than
/// `input` (none skipped when `switcher` is empty). In the order they're reached.
auto NodesBehindViewport(const Graph& graph, const std::string& switcher, int input) -> std::vector<std::string>
{
    const Node* viewport = graph.Viewport();
    if (viewport == nullptr)
        return {};
    std::vector<std::string> queue{viewport->id};
    for (size_t next = 0; next < queue.size(); ++next)
    {
        for (const auto& wire : graph.wires)
        {
            if (wire.toNode != queue[next] || (wire.toNode == switcher && wire.toInput != input))
                continue;
            if (std::find(queue.begin(), queue.end(), wire.fromNode) == queue.end())
                queue.push_back(wire.fromNode);
        }
    }
    return {queue.begin() + 1, queue.end()};
}

/// One entry per preset wired into switcher `top`, in input order.
auto SwitcherEntries(const Graph& graph, const Node& top) -> std::vector<SceneEntry>
{
    std::vector<SceneEntry> entries;

    for (int input = 0; input < ParamsOf<SwitcherParams>(top).inputCount; ++input)
    {
        const Node* preset = graph.Upstream(top.id, input);
        const bool isPreset = preset != nullptr && preset->type == NodeType::MilkdropPreset;
        if (!isPreset)
            continue;

        const auto& path = ParamsOf<MilkdropPresetParams>(*preset).path;
        entries.push_back({preset->id, path, input, NodesBehindViewport(graph, top.id, input)});
    }
    return entries;
}

/// The one entry of a scene with no preset switcher: whatever is wired into the viewport (nothing yet, a
/// preset, a video, a generator...).
auto SingleEntry(const Graph& graph, const Node* top) -> SceneEntry
{
    SceneEntry entry;
    const bool isPreset = top != nullptr && top->type == NodeType::MilkdropPreset;
    if (isPreset)
        entry = {top->id, ParamsOf<MilkdropPresetParams>(*top).path, -1, {}};

    entry.nodes = NodesBehindViewport(graph, {}, -1);
    return entry;
}

} // namespace

void Scene::Refresh()
{
    const Graph flat = Flatten(graph);     // a group's presets are the scene's too
    const Node* top = ViewportStart(flat); // through the effects on the preset's picture
    const bool switched = top != nullptr && top->type == NodeType::Switcher;

    entries = switched ? SwitcherEntries(flat, *top) : std::vector<SceneEntry>{};
    viewportSwitcher = entries.empty() ? "" : top->id;

    if (entries.empty())
        entries.push_back(SingleEntry(flat, top));
}

auto Performance::SceneForCc20(int value) const -> std::optional<size_t>
{
    for (size_t i = 0; i < scenes.size(); ++i)
    {
        if (scenes[i].cc20Value == value)
        {
            return i;
        }
    }
    return std::nullopt;
}

auto Performance::SceneIndex(const std::string& id) const -> int
{
    for (size_t i = 0; i < scenes.size(); ++i)
    {
        if (scenes[i].id == id)
            return static_cast<int>(i);
    }
    return -1;
}

auto Performance::VideoFiles() const -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> files;
    for (const auto& scene : scenes)
    {
        for (auto& file : VideoFilesOf(scene.graph))
        {
            if (std::find(files.begin(), files.end(), file) == files.end())
                files.push_back(std::move(file));
        }
    }
    return files;
}

auto Performance::FreeCc20Value() const -> std::optional<int>
{
    std::vector<bool> used(kMaxScenes, false);
    for (const auto& scene : scenes)
    {
        if (scene.cc20Value >= 0 && scene.cc20Value < kMaxScenes)
        {
            used[static_cast<size_t>(scene.cc20Value)] = true;
        }
    }
    for (int value = 0; value < kMaxScenes; ++value)
    {
        if (!used[static_cast<size_t>(value)])
        {
            return value;
        }
    }
    return std::nullopt;
}

} // namespace gv::model
