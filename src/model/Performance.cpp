#include "model/Performance.hpp"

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

} // namespace

void Scene::Refresh()
{
    entries.clear();
    viewportSwitcher.clear();
    const Node* top = ViewportStart(graph); // through the effects on the preset's picture
    if (top != nullptr && top->type == NodeType::Switcher)
    {
        for (int input = 0; input < ParamsOf<SwitcherParams>(*top).inputCount; ++input)
        {
            const Node* preset = graph.Upstream(top->id, input);
            if (preset != nullptr && preset->type == NodeType::MilkdropPreset)
                entries.push_back({preset->id, ParamsOf<MilkdropPresetParams>(*preset).path, input, NodesBehindViewport(graph, top->id, input)});
        }
        if (!entries.empty())
            viewportSwitcher = top->id;
    }
    if (entries.empty())
    {
        // One entry: whatever is wired into the viewport (nothing yet, a preset, a video, a generator...).
        SceneEntry& entry = entries.emplace_back();
        if (top != nullptr && top->type == NodeType::MilkdropPreset)
            entry = {top->id, ParamsOf<MilkdropPresetParams>(*top).path, -1, {}};
        entry.nodes = NodesBehindViewport(graph, {}, -1);
    }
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
