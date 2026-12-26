// Finding the files a scene draws from that aren't there.

#include "model/MissingFiles.hpp"

#include "common/FileStatus.hpp"
#include "model/Groups.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <map>
#include <ranges>

namespace gv::model {

auto PictureFileOf(const Node& node) -> std::filesystem::path
{
    switch (node.type)
    {
        case NodeType::MilkdropPreset:
            return ParamsOf<MilkdropPresetParams>(node).path;
        case NodeType::IsfShader:
            return ParamsOf<IsfShaderParams>(node).path;
        case NodeType::Image:
            return ParamsOf<ImageParams>(node).path;
        case NodeType::VideoSource: {
            const auto& source = ParamsOf<VideoSourceParams>(node).source;
            return source.type == VideoSourceType::File ? source.path : std::filesystem::path();
        }
        default:
            return {};
    }
}

auto IsFileMissing(const Graph& graph, const Node& node) -> bool
{
    return !graph.missingFiles.empty() && graph.missingFiles.contains(PictureFileOf(node));
}

namespace {

/// DrawsFromMissingFile, with what's known already in `answers`, by node id.
auto NeedsMissingFile(const Graph& graph,
                      const std::string& id,
                      std::map<std::string, bool>& answers) -> bool
{
    const auto [answer, isNew] = answers.emplace(id, false); // false for a loop back to it
    const Node* node = graph.Find(id);

    if (!isNew || node == nullptr)
        return answer->second;

    const auto needsMissing = [&](const Wire& wire) {
        return NeedsMissingFile(graph, wire.fromNode, answers);
    };

    if (IsFileMissing(graph, *node))
    {
        answers[id] = true;
    }
    else if (node->type == NodeType::Switcher)
    {
        const int inputCount = ParamsOf<SwitcherParams>(*node).inputCount;
        auto inputs = graph.wires | std::views::filter([&](const Wire& wire) {
                          return wire.toNode == id && wire.toInput < inputCount;
                      });
        answers[id] = !inputs.empty() && std::ranges::all_of(inputs, needsMissing);
    }
    else
    {
        answers[id] = std::ranges::any_of(
            graph.wires, [&](const Wire& wire) { return wire.toNode == id && needsMissing(wire); });
    }

    return answers[id];
}

} // namespace

auto DrawsFromMissingFile(const Graph& graph, const std::string& node) -> bool
{
    if (graph.missingFiles.empty())
        return false;

    std::map<std::string, bool> answers;
    return NeedsMissingFile(graph, node, answers);
}

void CheckSceneFiles(Scene& scene, const std::string& path, std::vector<Issue>& issues)
{
    Graph flat = Flatten(scene.graph); // the files inside groups too
    auto& missing = scene.graph.missingFiles;
    missing.clear();

    for (const Node& node : flat.nodes)
    {
        const auto file = PictureFileOf(node);

        if (file.empty() || files::StatusOf(file).isThere)
            continue;

        const bool isNew = missing.insert(file).second;

        if (node.type == NodeType::VideoSource)
            issues.push_back(
                JsonWarning(path + "/graph",
                            "node \"" + node.id + "\": video file not found: " + file.string()));
        else if (isNew)
            issues.push_back(JsonWarning(path + "/graph", "file not found: " + file.string()));
    }

    flat.missingFiles = missing;
    scene.missingFiles.assign(scene.entries.size(), {});
    scene.isIncomplete.assign(scene.entries.size(), false);

    for (size_t entry = 0; entry < scene.entries.size() && !missing.empty(); ++entry)
    {
        const int input = scene.entries[entry].input;
        const Node* top =
            input >= 0 ? flat.Upstream(scene.viewportSwitcher, input) : flat.Viewport();
        scene.isIncomplete[entry] = top != nullptr && DrawsFromMissingFile(flat, top->id);

        for (const std::string& id : scene.entries[entry].nodes)
        {
            const Node* node = flat.Find(id);

            if (node != nullptr && missing.contains(PictureFileOf(*node)))
                scene.missingFiles[entry].push_back(PictureFileOf(*node));
        }
    }
}

auto MissingFilesOf(const Scene& scene) -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> files;

    for (const auto& ofEntry : scene.missingFiles)
    {
        for (const auto& file : ofEntry)
        {
            if (std::ranges::find(files, file) == files.end())
                files.push_back(file);
        }
    }

    return files;
}

} // namespace gv::model
