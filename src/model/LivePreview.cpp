// Live web preview: the live scene, comparing its versions, its events and which files a request
// may read. See LivePreview.hpp.

#include "model/LivePreview.hpp"

#include "model/GraphJson.hpp"
#include "model/WebExport.hpp"
#include "model/WebExportFolder.hpp"
#include "model/nodes/NodeDef.hpp"

#include <cstdint>
#include <functional>

namespace gv::model {

namespace {

constexpr const char* kPresetsFolder = "media/presets/"; // As the export lays them out.

// The scene fills the window. Like embed.html it takes the browser's own colours.
constexpr const char* kLivePage = R"(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Zebra Live Preview</title>
<link rel="icon" href="data:,">
<style>
:root { color-scheme: light dark; }
html, body { margin: 0; height: 100%; }
[data-zebra-scene] { width: 100%; height: 100%; }
</style>
</head>
<body>
<div data-zebra-scene="./"></div>
<script src="zebra-player.js" defer></script>
</body>
</html>
)";

// --- Files ---

/// Tells `file` from others that had its place in the folder before it, and from itself before it
/// was last saved.
auto MakeFileVersion(const std::filesystem::path& file) -> std::string
{
    std::error_code ignored; // A missing file is still a different one from the last.
    const auto saved = std::filesystem::last_write_time(file, ignored).time_since_epoch().count();
    const auto savedText = std::to_string(static_cast<int64_t>(saved));
    return std::to_string(std::hash<std::string>()(file.string() + savedText));
}

/// Writes each file's version into the nodes of `scene` that use it.
void AddFileVersions(nlohmann::json& scene,
                     const std::map<std::string, std::filesystem::path>& files)
{
    for (auto& node : scene["graph"]["nodes"])
    {
        const auto& holder = node.contains("source") ? node["source"] : node;
        const auto file = files.find(holder.value("path", ""));
        if (file != files.end())
            node["fileVersion"] = MakeFileVersion(file->second);
    }
}

// --- Comparing versions ---

/// `graph` as the player reads it: without each node's place on the canvas, folded state and
/// preview, which only the editor shows.
auto ReadAsPlayer(const Graph& graph) -> nlohmann::json
{
    auto json = GraphJson(graph);
    for (auto& node : json["nodes"])
        for (const char* editorOnly : {"x", "y", "expanded", "preview"})
            node.erase(editorOnly);
    return json;
}

/// The param `name` of `node`, or null.
auto FindParam(const Node& node, const std::string& name) -> const ParamDef*
{
    const int index = ParamIndex(node, name);
    return index < 0 ? nullptr : &ParamsFor(node)[static_cast<size_t>(index)];
}

/// Every param of a node in both graphs whose value differs, with its value in `after`.
auto ListChangedValues(const Graph& before, const Graph& after) -> std::vector<LiveValue>
{
    std::vector<LiveValue> values;
    for (const auto& node : after.nodes)
    {
        const Node* old = before.Find(node.id);
        if (old == nullptr || old->type != node.type)
            continue;

        for (const auto& param : ParamsFor(node))
        {
            const ParamDef* oldParam = FindParam(*old, param.name);
            if (param.lost || oldParam == nullptr)
                continue;

            const float value = param.get(node, param);
            if (value != oldParam->get(*old, *oldParam))
                values.push_back({node.id, param.name, value});
        }
    }
    return values;
}

/// `graph` with each of `values` set in it.
auto SetValues(Graph graph, const std::vector<LiveValue>& values) -> Graph
{
    for (const auto& value : values)
    {
        Node& node = *graph.Find(value.node);
        const ParamDef& param = *FindParam(node, value.setting);
        param.set(node, param, value.value);
    }
    return graph;
}

// --- Events ---

/// One Server-Sent Events message.
auto FormatLiveEvent(const std::string& name, const nlohmann::json& data) -> std::string
{
    return "event: " + name + "\ndata: " + data.dump() + "\n\n";
}

// --- Requests ---

auto DecodeHexDigit(char c) -> int
{
    if (c >= '0' && c <= '9')
        return c - '0';

    const char lower = static_cast<char>(c | 0x20);
    return lower >= 'a' && lower <= 'f' ? lower - 'a' + 10 : -1;
}

/// `path` with its %-escapes decoded and its query left off.
auto DecodeUrlPath(const std::string& path) -> std::string
{
    std::string decoded;
    for (size_t i = 0; i < path.size() && path[i] != '?' && path[i] != '#'; ++i)
    {
        const bool isEscape = path[i] == '%' && i + 2 < path.size() &&
                              DecodeHexDigit(path[i + 1]) >= 0 && DecodeHexDigit(path[i + 2]) >= 0;
        if (!isEscape)
        {
            decoded += path[i];
            continue;
        }

        decoded +=
            static_cast<char>(DecodeHexDigit(path[i + 1]) * 16 + DecodeHexDigit(path[i + 2]));
        i += 2;
    }
    return decoded;
}

/// The preset whose browser copy is `jsonPath` ("media/presets/a.json"), or an empty path.
auto FindPresetFor(const std::map<std::string, std::filesystem::path>& files,
                   const std::string& jsonPath) -> std::filesystem::path
{
    for (const auto& [place, file] : files)
    {
        const bool isPreset = place.starts_with(kPresetsFolder);
        if (isPreset && PresetJsonPath(place) == jsonPath)
            return file;
    }
    return {};
}

} // namespace

auto PlanLiveScene(const Performance& show, const std::string& sceneId) -> std::optional<LiveScene>
{
    const int index = show.SceneIndex(sceneId);
    if (index < 0)
        return std::nullopt;

    const Scene& scene = show.scenes[static_cast<size_t>(index)];
    LiveScene live;
    live.graph = KeepNodesFeedingViewport(scene.graph);
    live.refusals = ListWebRefusals(live.graph);

    auto plan = PlanWebScene(scene, live.graph);
    live.scene = std::move(plan.scene);
    for (const auto& video : plan.unplayableVideos)
        live.refusals.push_back("Browsers can't play " + video + ".");
    for (const auto& copy : plan.copies)
        live.files[copy.to] = copy.from;
    AddFileVersions(live.scene, live.files);
    return live;
}

auto CompareLiveScenes(const Graph& before, const Graph& after) -> LiveChange
{
    const auto afterAsPlayer = ReadAsPlayer(after);
    if (ReadAsPlayer(before) == afterAsPlayer)
        return {};

    auto values = ListChangedValues(before, after);
    const bool onlyValuesChanged =
        !values.empty() && ReadAsPlayer(SetValues(before, values)) == afterAsPlayer;
    if (onlyValuesChanged)
        return {LiveChangeKind::Values, std::move(values)};

    return {LiveChangeKind::Graph, {}};
}

LiveFeed::LiveFeed(std::string session)
    : m_session(std::move(session))
{
}

auto LiveFeed::Publish(LiveScene next) -> std::vector<std::string>
{
    std::vector<std::string> events;
    const auto change = m_current ? CompareLiveScenes(m_current->graph, next.graph) : LiveChange{};
    if (change.kind != LiveChangeKind::None)
        ++m_revision;

    if (change.kind == LiveChangeKind::Values)
    {
        auto values = nlohmann::json::array();
        for (const auto& value : change.values)
            values.push_back(
                {{"node", value.node}, {"setting", value.setting}, {"value", value.value}});
        events.push_back(FormatLiveEvent("values", {{"revision", m_revision}, {"values", values}}));
    }

    if (change.kind == LiveChangeKind::Graph)
        events.push_back(FormatLiveEvent("graph", {{"revision", m_revision}}));

    const bool refusalsChanged = m_current && m_current->refusals != next.refusals;
    if (refusalsChanged)
        events.push_back(FormatLiveEvent("refusal", {{"refusals", next.refusals}}));

    next.scene["live"] = {{"session", m_session}, {"revision", m_revision}};
    m_current = std::move(next);
    return events;
}

auto LiveFeed::Current() const -> const LiveScene*
{
    return m_current ? &*m_current : nullptr;
}

auto LiveFeed::MakeHello() const -> std::string
{
    const auto refusals = m_current ? m_current->refusals : std::vector<std::string>{};
    return FormatLiveEvent(
        "hello", {{"session", m_session}, {"revision", m_revision}, {"refusals", refusals}});
}

auto ResolveLivePath(const std::map<std::string, std::filesystem::path>& files,
                     const std::string& urlPath) -> LiveTarget
{
    const std::string path = DecodeUrlPath(urlPath);
    const std::string folder = kLiveFolder;
    // The page's script and scene are relative to it, so "/live" without its slash isn't it.
    const bool isPage = path == folder || path == folder + "index.html";
    if (isPage)
        return {LiveTargetKind::Page, {}};

    if (!path.starts_with(folder))
        return {};

    const std::string place = path.substr(folder.size());
    if (place == "scene.json")
        return {LiveTargetKind::Scene, {}};
    if (place == kWebPlayerScriptName)
        return {LiveTargetKind::Player, {}};
    if (place == "events")
        return {LiveTargetKind::Events, {}};

    const auto found = files.find(place);
    if (found != files.end())
        return {LiveTargetKind::Media, found->second};

    const auto preset = FindPresetFor(files, place);
    if (!preset.empty())
        return {LiveTargetKind::PresetJson, preset};

    return {};
}

auto MakeLivePage() -> std::string
{
    return kLivePage;
}

} // namespace gv::model
