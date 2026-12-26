// Show files: the rules a loaded show must keep (Validate), the files it needs on disk (CheckFiles) and the loader's
// graph check (FollowSceneWires). Each problem is an Issue at a JSON path, with a message written for the artist.
// Declared in PerformanceJson.hpp and PerformanceValidation.hpp.

#include "model/PerformanceValidation.hpp"

#include "common/FileStatus.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <filesystem>
#include <set>

namespace gv::model {

namespace {

/// A graph rule's message, starting with the node that breaks it, if any.
auto DescribeGraphError(const GraphError& error) -> std::string
{
    return (error.nodeId.empty() ? std::string() : "node \"" + error.nodeId + "\": ") + error.message;
}

// --- Validate ---

void ValidateCanvas(const Canvas& canvas, std::vector<Issue>& issues)
{
    if (canvas.matchScreen)
        return;
    for (const auto& [key, size] : {std::pair{"width", canvas.width}, std::pair{"height", canvas.height}})
    {
        if (size < kMinCanvasSize || size > kMaxCanvasSize || size % 2 != 0)
            issues.push_back(JsonError(std::string("/canvas/") + key, "must be an even number from " + std::to_string(kMinCanvasSize) + " to " +
                                                                          std::to_string(kMaxCanvasSize) + " (found " + std::to_string(size) + ")"));
    }
}

/// The scene ids and CC 20 values taken so far: each must be unique.
struct SceneKeysInUse
{
    std::set<std::string> ids;
    std::set<int> ccValues;
};

void ValidateSceneKeys(const Scene& scene, const std::string& path, SceneKeysInUse& inUse, std::vector<Issue>& issues)
{
    if (scene.id.empty())
        issues.push_back(JsonError(path + "/id", "is empty"));
    else if (!inUse.ids.insert(scene.id).second)
        issues.push_back(JsonError(path + "/id", "\"" + scene.id + "\" is used by another scene"));

    if (scene.cc20Value < 0 || scene.cc20Value > 127)
        issues.push_back(JsonError(path + "/midi/cc20Value", "must be between 0 and 127"));
    else if (!inUse.ccValues.insert(scene.cc20Value).second)
        issues.push_back(JsonError(path + "/midi/cc20Value", std::to_string(scene.cc20Value) + " is used by another scene"));
}

/// Each node's own checks against the show (NodeDef::checkInShow). A node with nothing chosen yet (as the canvas adds
/// them) is unfinished, not broken: a warning, so the show still saves, opens and recovers after a crash.
void CheckNodesInShow(const Performance& performance, const Scene& scene, const std::string& path, std::vector<Issue>& issues)
{
    for (const auto& node : scene.graph.nodes)
    {
        std::vector<ShowProblem> problems;
        if (const NodeDef& def = Def(node.type); def.checkInShow != nullptr)
            def.checkInShow(performance, node, problems);
        for (const auto& problem : problems)
        {
            const std::string message = "node \"" + node.id + "\": " + problem.message;
            issues.push_back(problem.error ? JsonError(path + "/graph", message) : JsonWarning(path + "/graph", message));
        }
    }
}

void ValidateSceneGraph(const Performance& performance, const Scene& scene, const std::string& path, std::vector<Issue>& issues)
{
    for (const auto& error : ValidateGraph(scene.graph))
        issues.push_back(JsonError(path + "/graph", DescribeGraphError(error)));
    // A preset, a video or a shader on the viewport is all a scene needs; with nothing there it can't play.
    if (const Node* viewport = scene.graph.Viewport(); viewport != nullptr && scene.graph.Upstream(viewport->id, 0) == nullptr)
        issues.push_back(JsonWarning(path + "/graph", "Nothing is wired to the output."));
    CheckNodesInShow(performance, scene, path, issues);
}

void CheckGain(float gain, const std::string& path, std::vector<Issue>& issues)
{
    if (!(gain >= 0.f && gain <= kMaxTimelineGain))
        issues.push_back(JsonError(path, "must be between 0 and " + std::to_string(static_cast<int>(kMaxTimelineGain))));
}

void CheckTimeNotNegative(double seconds, const std::string& path, std::vector<Issue>& issues)
{
    if (!(seconds >= 0.0))
        issues.push_back(JsonError(path, "can't be negative"));
}

void ValidateTrack(const Track& track, const std::string& path, std::set<std::string>& ids, std::vector<Issue>& issues)
{
    if (track.id.empty())
        issues.push_back(JsonError(path + "/id", "is empty"));
    else if (!ids.insert(track.id).second)
        issues.push_back(JsonError(path + "/id", "\"" + track.id + "\" is used by another track"));
    CheckGain(track.volume, path + "/volume", issues);
    for (size_t c = 0; c < track.clips.size(); ++c)
    {
        const auto& clip = track.clips[c];
        const std::string clipPath = path + "/clips/" + std::to_string(c);
        if (clip.path.empty())
            issues.push_back(JsonError(clipPath + "/path", "is empty"));
        CheckTimeNotNegative(clip.start, clipPath + "/start", issues);
        CheckTimeNotNegative(clip.trimIn, clipPath + "/trimIn", issues);
        CheckTimeNotNegative(clip.trimOut, clipPath + "/trimOut", issues);
        CheckGain(clip.gain, clipPath + "/gain", issues);
    }
}

void ValidateCues(const Performance& performance, std::vector<Issue>& issues)
{
    const auto& cues = performance.timeline.cues;
    for (size_t i = 0; i < cues.size(); ++i)
    {
        const auto& cue = cues[i];
        const std::string path = "/timeline/cues/" + std::to_string(i);
        CheckTimeNotNegative(cue.time, path + "/time", issues);
        const bool found = std::any_of(performance.scenes.begin(), performance.scenes.end(), [&](const Scene& s) { return s.id == cue.sceneId; });
        if (!found) // e.g. the scene was deleted: the cue does nothing until it's pointed at another scene
            issues.push_back(JsonWarning(path + "/scene", "cues a scene that isn't in the show (\"" + cue.sceneId + "\")"));
    }
}

void ValidateTimeline(const Performance& performance, std::vector<Issue>& issues)
{
    std::set<std::string> ids;
    const auto& tracks = performance.timeline.tracks;
    for (size_t t = 0; t < tracks.size(); ++t)
        ValidateTrack(tracks[t], "/timeline/tracks/" + std::to_string(t), ids, issues);
    ValidateCues(performance, issues);
}

// --- CheckFiles ---

void CheckClipFiles(Timeline& timeline, std::vector<Issue>& issues)
{
    for (size_t t = 0; t < timeline.tracks.size(); ++t)
    {
        const std::string track = "/timeline/tracks/" + std::to_string(t);
        auto& clips = timeline.tracks[t].clips;

        for (size_t c = 0; c < clips.size(); ++c)
        {
            clips[c].missing = !clips[c].path.empty() && !files::StatusOf(clips[c].path).isThere;

            if (!clips[c].missing)
                continue;

            issues.push_back(JsonWarning(track + "/clips/" + std::to_string(c) + "/path",
                                         "audio file not found: " + clips[c].path.string()));
        }
    }
}

/// Each video source node whose file isn't there, wherever it's wired: warned about, and returned.
auto CheckVideoSourceFiles(const Scene& scene, const std::string& path, std::vector<Issue>& issues)
    -> std::set<std::filesystem::path>
{
    std::set<std::filesystem::path> missingVideos;

    for (const auto& node : scene.graph.nodes)
    {
        if (node.type != NodeType::VideoSource)
            continue;

        const auto& source = ParamsOf<VideoSourceParams>(node).source;
        const bool hasFile = source.type == VideoSourceType::File && !source.path.empty();

        if (!hasFile || files::StatusOf(source.path).isThere)
            continue;

        missingVideos.insert(source.path);
        issues.push_back(
            JsonWarning(path + "/graph",
                        "node \"" + node.id + "\": video file not found: " + source.path.string()));
    }

    return missingVideos;
}

/// The preset or ISF shader file a node draws from; empty for other nodes.
auto DrawnFile(const Node& node) -> std::filesystem::path
{
    if (node.type == NodeType::MilkdropPreset)
        return ParamsOf<MilkdropPresetParams>(node).path;
    if (node.type == NodeType::IsfShader)
        return ParamsOf<IsfShaderParams>(node).path;
    return {};
}

/// Sets the missing files of each of the scene's entries: its presets, chained ones too, its ISF shaders and its
/// videos. (Nodes that don't reach the viewport play nothing, so they don't count.) Warns once per missing file.
void CheckEntryFiles(Scene& scene, const std::string& path, const std::set<std::filesystem::path>& missingVideos, std::vector<Issue>& issues)
{
    std::set<std::filesystem::path> warned;
    scene.missingFiles.assign(scene.entries.size(), {});
    for (size_t e = 0; e < scene.entries.size(); ++e)
    {
        for (const auto& id : scene.entries[e].nodes)
        {
            const Node* node = scene.graph.Find(id);
            if (node == nullptr)
                continue;
            if (node->type == NodeType::VideoSource)
            {
                if (const auto& file = ParamsOf<VideoSourceParams>(*node).source.path; missingVideos.contains(file))
                    scene.missingFiles[e].push_back(file); // warned about with its node
                continue;
            }
            const auto file = DrawnFile(*node);
            if (file.empty() || files::StatusOf(file).isThere)
                continue;
            scene.missingFiles[e].push_back(file);
            if (warned.insert(file).second)
                issues.push_back(JsonWarning(path + "/graph", "file not found: " + file.string()));
        }
    }
}

} // namespace

void FollowSceneWires(Performance& performance, const std::vector<std::string>& paths, std::vector<Issue>& issues)
{
    for (size_t i = 0; i < performance.scenes.size(); ++i)
    {
        auto& graph = performance.scenes[i].graph;
        FollowWires(graph);
        const auto errors = ValidateGraph(graph);
        if (errors.empty() || graph.wires.empty())
            continue;
        for (const auto& error : errors)
            issues.push_back(JsonWarning(paths[i] + "/graph", DescribeGraphError(error)));
        issues.push_back(JsonWarning(paths[i] + "/graph", "the scene's wires were removed so it can load; rewire it on the node canvas"));
        graph.wires.clear();
        FollowWires(graph);
    }
}

auto Validate(const Performance& performance) -> std::vector<Issue>
{
    std::vector<Issue> issues;
    if (performance.scenes.size() > static_cast<size_t>(kMaxScenes))
        issues.push_back(JsonError("/scenes", "has " + std::to_string(performance.scenes.size()) + " scenes; the maximum is " + std::to_string(kMaxScenes)));
    ValidateCanvas(performance.canvas, issues);
    SceneKeysInUse inUse;
    for (size_t i = 0; i < performance.scenes.size(); ++i)
    {
        const auto& scene = performance.scenes[i];
        const std::string path = "/scenes/" + std::to_string(i);
        ValidateSceneKeys(scene, path, inUse, issues);
        if (scene.beatHit.strength < 0.f || scene.beatHit.strength > 1.f)
            issues.push_back(JsonError(path + "/beatHit/strength", "must be between 0 and 1"));
        ValidateSceneGraph(performance, scene, path, issues);
    }
    ValidateTimeline(performance, issues);
    return issues;
}

auto CheckFiles(Performance& performance) -> std::vector<Issue>
{
    std::vector<Issue> issues;
    CheckClipFiles(performance.timeline, issues);
    for (size_t i = 0; i < performance.scenes.size(); ++i)
    {
        auto& scene = performance.scenes[i];
        const std::string path = "/scenes/" + std::to_string(i);
        scene.Refresh();
        const auto missingVideos = CheckVideoSourceFiles(scene, path, issues);
        scene.videoMissing = !missingVideos.empty();
        CheckEntryFiles(scene, path, missingVideos, issues);
    }
    return issues;
}

} // namespace gv::model
