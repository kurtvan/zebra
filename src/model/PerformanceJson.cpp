// Show files: a whole show read from and written to JSON in the current format (scenes, canvas, timeline), and the
// file-level load, save and backup. Graphs are in GraphJson.cpp, older formats' conversions in FormatMigrations.cpp,
// and the checks run after loading in PerformanceValidation.cpp.

#include "model/PerformanceJson.hpp"

#include "model/FormatMigrations.hpp"
#include "model/GraphJson.hpp"
#include "model/PerformanceValidation.hpp"
#include "model/nodes/NodeJson.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <optional>
#include <sstream>

namespace gv::model {

using nlohmann::json;

namespace {

// --- The timeline ---

/// Calls `parse(object, path)` for each object in the optional array `key` of `parent`.
template <class Parse>
void ForEachObject(const json& parent, const char* key, const std::string& path, const char* what, std::vector<Issue>& issues, Parse parse)
{
    const auto array = parent.find(key);
    if (array == parent.end() || array->is_null())
        return;
    if (!array->is_array())
    {
        issues.push_back(JsonError(path + "/" + key, "must be an array"));
        return;
    }
    for (size_t i = 0; i < array->size(); ++i)
    {
        const std::string itemPath = path + "/" + key + "/" + std::to_string(i);
        if ((*array)[i].is_object())
            parse((*array)[i], itemPath);
        else
            issues.push_back(JsonError(itemPath, std::string(what) + " must be an object"));
    }
}

auto ParseClip(const json& object, const std::string& path, std::vector<Issue>& issues) -> Clip
{
    Clip clip;
    std::string file;
    ReadField(object, "path", file, path, issues);
    clip.path = file;
    ReadField(object, "start", clip.start, path, issues);
    ReadField(object, "trimIn", clip.trimIn, path, issues);
    ReadField(object, "trimOut", clip.trimOut, path, issues);
    ReadField(object, "gain", clip.gain, path, issues);
    return clip;
}

/// A track and its clips, sorted by start.
auto ParseTrack(const json& object, const std::string& path, std::vector<Issue>& issues) -> Track
{
    Track track;
    ReadField(object, "id", track.id, path, issues);
    ReadField(object, "name", track.name, path, issues);
    ReadField(object, "volume", track.volume, path, issues);
    ReadField(object, "mute", track.mute, path, issues);
    ReadField(object, "solo", track.solo, path, issues);
    ReadField(object, "inMix", track.inMix, path, issues); // missing in older shows: in the mix
    ForEachObject(object, "clips", path, "clip", issues, [&](const json& clip, const std::string& clipPath) {
        track.clips.push_back(ParseClip(clip, clipPath, issues));
    });
    std::stable_sort(track.clips.begin(), track.clips.end(), [](const Clip& a, const Clip& b) { return a.start < b.start; });
    return track;
}

/// The tracks, and the scene cues sorted by time.
auto ParseTimeline(const json& object, std::vector<Issue>& issues) -> Timeline
{
    Timeline timeline;
    ForEachObject(object, "tracks", "/timeline", "track", issues, [&](const json& item, const std::string& path) {
        timeline.tracks.push_back(ParseTrack(item, path, issues));
    });
    ForEachObject(object, "cues", "/timeline", "cue", issues, [&](const json& item, const std::string& path) {
        SceneCue cue;
        ReadField(item, "time", cue.time, path, issues);
        ReadField(item, "scene", cue.sceneId, path, issues);
        timeline.cues.push_back(std::move(cue));
    });
    std::stable_sort(timeline.cues.begin(), timeline.cues.end(), [](const SceneCue& a, const SceneCue& b) { return a.time < b.time; });
    return timeline;
}

auto TrackJson(const Track& track) -> json
{
    json clips = json::array();
    for (const auto& clip : track.clips)
    {
        clips.push_back({{"path", clip.path.string()}, {"start", clip.start}, {"trimIn", clip.trimIn}, {"trimOut", clip.trimOut},
                         {"gain", clip.gain}});
    }
    json object = {{"id", track.id}, {"volume", track.volume}, {"mute", track.mute}, {"solo", track.solo}, {"inMix", track.inMix},
                   {"clips", std::move(clips)}};
    if (!track.name.empty())
        object["name"] = track.name;
    return object;
}

auto TimelineJson(const Timeline& timeline) -> json
{
    json tracks = json::array();
    for (const auto& track : timeline.tracks)
        tracks.push_back(TrackJson(track));
    json cues = json::array();
    for (const auto& cue : timeline.cues)
        cues.push_back({{"time", cue.time}, {"scene", cue.sceneId}});
    return {{"tracks", std::move(tracks)}, {"cues", std::move(cues)}};
}

// --- Scenes ---

void ParseBeatHit(const json& object, const std::string& path, BeatHit& hit, std::vector<Issue>& issues)
{
    ReadField(object, "enabled", hit.enabled, path, issues);
    ReadField(object, "strength", hit.strength, path, issues);
    std::string every = "beat";
    ReadField(object, "every", every, path, issues);
    if (every == "beat")
        hit.every = BeatHitEvery::Beat;
    else if (every == "2beats")
        hit.every = BeatHitEvery::TwoBeats;
    else if (every == "bar")
        hit.every = BeatHitEvery::Bar;
    else
        issues.push_back(JsonError(path + "/every", "unknown value \"" + every + "\" (expected \"beat\", \"2beats\" or \"bar\")"));
    std::string sound = "kick";
    ReadField(object, "sound", sound, path, issues);
    if (sound == "kick")
        hit.sound = BeatHitSound::Kick;
    else if (sound == "snare")
        hit.sound = BeatHitSound::Snare;
    else if (sound == "burst")
        hit.sound = BeatHitSound::Burst;
    else
        issues.push_back(JsonError(path + "/sound", "unknown sound \"" + sound + "\" (expected \"kick\", \"snare\" or \"burst\")"));
}

auto BeatHitJson(const BeatHit& hit) -> json
{
    return {{"enabled", hit.enabled},
            {"every", hit.every == BeatHitEvery::Beat ? "beat" : hit.every == BeatHitEvery::TwoBeats ? "2beats" : "bar"},
            {"sound", hit.sound == BeatHitSound::Kick ? "kick" : hit.sound == BeatHitSound::Snare ? "snare" : "burst"},
            {"strength", hit.strength}};
}

/// A scene in any format. Formats 1-2 scenes have no graph: their settings go to `classic`, to be converted later.
auto ParseScene(const json& object, const std::string& path, std::vector<Issue>& issues, ClassicScene& classic) -> Scene
{
    Scene scene;
    ReadField(object, "id", scene.id, path, issues);
    ReadField(object, "name", scene.name, path, issues);
    if (auto graph = object.find("graph"); graph != object.end() && graph->is_object())
        scene.graph = ParseGraph(*graph, path + "/graph", issues);
    classic = ParseClassicScene(object, path, issues);
    if (auto hit = object.find("beatHit"); hit != object.end() && hit->is_object())
        ParseBeatHit(*hit, path + "/beatHit", scene.beatHit, issues);
    if (auto midi = object.find("midi"); midi != object.end() && midi->is_object())
        ReadField(*midi, "cc20Value", scene.cc20Value, path + "/midi", issues);
    else
        scene.cc20Value = -1; // Validate() reports it.
    return scene;
}

auto SceneJson(const Scene& scene) -> json
{
    json object;
    object["id"] = scene.id;
    if (!scene.name.empty())
        object["name"] = scene.name;
    object["graph"] = GraphJson(scene.graph);
    object["midi"] = {{"cc20Value", scene.cc20Value}};
    if (scene.beatHit != BeatHit{})
        object["beatHit"] = BeatHitJson(scene.beatHit);
    return object;
}

// --- The whole show ---

/// The text as JSON, or nothing (with an error) when it isn't JSON or its top level isn't an object.
auto ParseRootObject(const std::string& text, std::vector<Issue>& issues) -> std::optional<json>
{
    json root;
    try
    {
        root = json::parse(text);
    }
    catch (const json::parse_error& error)
    {
        issues.push_back(JsonError("", std::string("not valid JSON: ") + error.what()));
        return std::nullopt;
    }
    if (!root.is_object())
    {
        issues.push_back(JsonError("", "the top level must be an object"));
        return std::nullopt;
    }
    return root;
}

/// The file's format version, or 0 (with an error) when it's missing or newer than this app supports.
auto ReadFormatVersion(const json& root, std::vector<Issue>& issues) -> int
{
    int version = 0;
    ReadField(root, "version", version, "", issues);
    if (version < 1)
    {
        issues.push_back(JsonError("/version", "missing or invalid format version"));
        return 0;
    }
    if (version > kCurrentFormatVersion)
    {
        issues.push_back(JsonError("/version", "file format version " + std::to_string(version) + " is newer than this app supports (" +
                                                   std::to_string(kCurrentFormatVersion) + ")"));
        return 0;
    }
    return version;
}

/// The optional "canvas": a fixed size. Without one, the canvas matches the screen.
void ParseCanvas(const json& root, Canvas& canvas, std::vector<Issue>& issues)
{
    const auto object = root.find("canvas");
    if (object == root.end() || object->is_null())
        return;
    if (!object->is_object())
    {
        issues.push_back(JsonError("/canvas", "must be an object"));
        return;
    }
    canvas.matchScreen = false;
    ReadField(*object, "width", canvas.width, "/canvas", issues);
    ReadField(*object, "height", canvas.height, "/canvas", issues);
}

/// Where each loaded scene came from, parallel to Performance::scenes (scenes that aren't objects are skipped).
struct SceneSources
{
    std::vector<std::string> paths;       //!< Each scene's JSON path, e.g. "/scenes/3".
    std::vector<ClassicScene> classics;   //!< Formats 1-2: each scene's settings, before they become its graph.
};

/// Reads the show's scenes. False (with an error) when it has no "scenes" array.
auto ParseScenes(const json& root, Performance& performance, SceneSources& sources, std::vector<Issue>& issues) -> bool
{
    const auto scenes = root.find("scenes");
    if (scenes == root.end() || !scenes->is_array())
    {
        issues.push_back(JsonError("/scenes", "missing or not an array"));
        return false;
    }
    for (size_t i = 0; i < scenes->size(); ++i)
    {
        const std::string path = "/scenes/" + std::to_string(i);
        if (!(*scenes)[i].is_object())
        {
            issues.push_back(JsonError(path, "scene must be an object"));
            continue;
        }
        sources.classics.emplace_back();
        sources.paths.push_back(path);
        performance.scenes.push_back(ParseScene((*scenes)[i], path, issues, sources.classics.back()));
    }
    return true;
}

/// The optional "timeline" (format 6 on).
void ParseOptionalTimeline(const json& root, Timeline& timeline, std::vector<Issue>& issues)
{
    const auto object = root.find("timeline");
    if (object == root.end() || object->is_null())
        return;
    if (object->is_object())
        timeline = ParseTimeline(*object, issues);
    else
        issues.push_back(JsonError("/timeline", "must be an object"));
}

void RefreshScenes(Performance& performance)
{
    for (auto& scene : performance.scenes)
        scene.Refresh();
}

/// Clips saved with a relative path, like an example show's music beside it, are found from the
/// show's folder. The app saves full paths, so it only meets these in hand-written shows.
void ResolveClipPaths(Timeline& timeline, const std::filesystem::path& showFolder)
{
    for (auto& track : timeline.tracks)
    {
        for (auto& clip : track.clips)
        {
            const bool relative = !clip.path.empty() && clip.path.is_relative();
            if (relative)
                clip.path = (showFolder / clip.path).lexically_normal();
        }
    }
}

} // namespace

auto LoadResult::HasErrors() const -> bool
{
    for (const auto& issue : issues)
    {
        if (issue.severity == Issue::Severity::Error)
        {
            return true;
        }
    }
    return false;
}

auto ParsePerformance(const std::string& text) -> LoadResult
{
    LoadResult result;
    auto& issues = result.issues;
    const auto root = ParseRootObject(text, issues);
    if (!root)
        return result;
    const int version = ReadFormatVersion(*root, issues);
    if (version == 0)
        return result;

    Performance& performance = result.performance;
    performance.version = kCurrentFormatVersion;
    ReadField(*root, "name", performance.name, "", issues);
    ParseCanvas(*root, performance.canvas, issues);
    const VideoPool pool = version < 7 ? ParseVideoPool(*root, version, issues) : VideoPool{};
    SceneSources sources;
    if (!ParseScenes(*root, performance, sources, issues))
        return result;
    // Older formats, one step per change (FormatMigrations.hpp).
    if (version < 3)
        ConvertClassicScenesToGraphs(performance, sources.classics, sources.paths, issues);
    if (version >= 2 && version < 7)
        MovePoolVideosIntoNodes(performance, pool, sources.paths, issues);
    ParseOptionalTimeline(*root, performance.timeline, issues);
    FollowSceneWires(performance, sources.paths, issues);
    if (version < 4)
        WireUpAudioInScenes(performance);
    RefreshScenes(performance);

    auto validation = Validate(performance);
    issues.insert(issues.end(), validation.begin(), validation.end());
    result.ok = !result.HasErrors();
    return result;
}

auto LoadPerformance(const std::filesystem::path& file) -> LoadResult
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
    {
        LoadResult result;
        result.issues.push_back(JsonError("", "could not open " + file.string()));
        return result;
    }

    std::stringstream buffer;
    buffer << in.rdbuf();
    auto result = ParsePerformance(buffer.str());

    ResolveClipPaths(result.performance.timeline, file.parent_path());
    auto fileIssues = CheckFiles(result.performance);
    result.issues.insert(result.issues.end(), fileIssues.begin(), fileIssues.end());
    return result;
}

auto SerializePerformance(const Performance& performance) -> std::string
{
    json root;
    root["version"] = kCurrentFormatVersion;
    root["name"] = performance.name;
    if (!performance.canvas.matchScreen)
        root["canvas"] = {{"width", performance.canvas.width}, {"height", performance.canvas.height}};
    root["scenes"] = json::array();
    for (const auto& scene : performance.scenes)
        root["scenes"].push_back(SceneJson(scene));
    if (!performance.timeline.Empty())
        root["timeline"] = TimelineJson(performance.timeline);
    return root.dump(2) + "\n";
}

auto BackupOlderFormat(const std::filesystem::path& file) -> std::filesystem::path
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return {};
    int version = 0;
    try
    {
        const json root = json::parse(in);
        if (root.is_object() && root.contains("version") && root["version"].is_number_integer())
            version = root["version"].get<int>();
    }
    catch (const json::exception&)
    {
        return {};
    }
    if (version < 1 || version >= kCurrentFormatVersion)
        return {};
    const auto backup = file.parent_path() / (file.stem().string() + ".v" + std::to_string(version) + "-backup.json");
    std::error_code ec;
    if (std::filesystem::exists(backup, ec) || !std::filesystem::copy_file(file, backup, ec))
        return {};
    return backup;
}

auto SavePerformance(const Performance& performance, const std::filesystem::path& file) -> std::string
{
    const auto temp = std::filesystem::path(file.string() + ".tmp");
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            return "could not write " + temp.string();
        }
        out << SerializePerformance(performance);
        if (!out)
        {
            return "could not write " + temp.string();
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, file, ec);
    if (ec)
    {
        return "could not replace " + file.string() + ": " + ec.message();
    }
    return {};
}

} // namespace gv::model
