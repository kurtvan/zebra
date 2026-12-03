// Show files in older formats (1-6), brought up to the current one while they load: classic scene settings (formats
// 1-2), the video pool (formats 2-6) and one function per format step. Declared in FormatMigrations.hpp; the current
// format's reading is in PerformanceJson.cpp and GraphJson.cpp.

#include "model/FormatMigrations.hpp"

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model {

using nlohmann::json;

namespace {

// --- Formats 1-2: classic scenes ---

auto ParseLook(const json& object, const std::string& path, std::vector<Issue>& issues) -> VideoLook
{
    VideoLook look;
    ReadField(object, "mix", look.mix, path, issues);
    ReadField(object, "lumaMin", look.lumaMin, path, issues);
    ReadField(object, "contrast", look.contrast, path, issues);
    ReadField(object, "saturation", look.saturation, path, issues);
    ReadField(object, "overlay", look.overlay, path, issues);
    ReadField(object, "softness", look.softness, path, issues);
    return look;
}

/// One preset playlist entry: its preset path, and its own look if it has one (older files' entries don't).
auto ParsePlaylistEntry(const json& entry, const std::string& path, std::filesystem::path& preset, std::vector<Issue>& issues)
    -> std::optional<VideoLook>
{
    if (!entry.is_object())
        return std::nullopt;
    std::string presetPath;
    ReadField(entry, "path", presetPath, path, issues);
    preset = presetPath;
    if (auto look = entry.find("look"); look != entry.end() && look->is_object())
        return ParseLook(*look, path + "/look", issues);
    return std::nullopt;
}

/// The scene's preset playlist. Returns each entry's own look, if it has one, in order.
auto ParsePresetPlaylist(const json& object, const std::string& path, ScenePlaylist& playlist, std::vector<Issue>& issues)
    -> std::vector<std::optional<VideoLook>>
{
    std::vector<std::optional<VideoLook>> entryLooks;
    ReadField(object, "enabled", playlist.enabled, path, issues);
    ParseTiming(object, playlist, path, issues);
    if (auto presets = object.find("presets"); presets != object.end() && presets->is_array())
    {
        for (size_t i = 0; i < presets->size(); ++i)
        {
            std::filesystem::path preset;
            entryLooks.push_back(ParsePlaylistEntry((*presets)[i], path + "/presets/" + std::to_string(i), preset, issues));
            playlist.presets.push_back(std::move(preset));
        }
    }
    return entryLooks;
}

void ParseSceneVideo(const json& object, const std::string& path, SceneVideo& video, std::vector<Issue>& issues)
{
    ReadField(object, "enabled", video.enabled, path, issues);
    video.look = ParseLook(object, path, issues);
    ReadField(object, "restartOnEnter", video.restartOnEnter, path, issues);
    ReadField(object, "loop", video.loop, path, issues);
    ReadField(object, "invertLuma", video.invertLuma, path, issues);
    if (auto source = object.find("source"); source != object.end() && source->is_object())
        video.source = ParseVideoSource(*source, path + "/source", issues);
    if (auto playlist = object.find("playlist"); playlist != object.end() && playlist->is_object())
    {
        const std::string playlistPath = path + "/playlist";
        ReadField(*playlist, "enabled", video.playlist.enabled, playlistPath, issues);
        ParseTiming(*playlist, video.playlist, playlistPath, issues);
        ReadField(*playlist, "videos", video.playlist.videos, playlistPath, issues);
    }
}

// --- Formats 2-6: the video pool ---

auto ParsePoolSettings(const json& object, const std::string& path, std::vector<Issue>& issues) -> PoolSettings
{
    PoolSettings settings;
    ReadField(object, "startSeconds", settings.startSeconds, path, issues);
    ReadField(object, "speed", settings.speed, path, issues);
    ReadVideoFit(object, settings.fit, path, issues);
    if (settings.speed < kMinVideoSpeed || settings.speed > kMaxVideoSpeed)
        issues.push_back(JsonError(path + "/speed", "must be between 0.1 and 4"));
    if (settings.startSeconds < 0.0)
        issues.push_back(JsonError(path + "/startSeconds", "can't be negative"));
    return settings;
}

/// Gives a file video source node its pool video's file, name and (formats 2-4) settings. False when the pool
/// doesn't have the node's video.
auto MovePoolVideoIntoNode(VideoSourceParams& params, const VideoPool& pool) -> bool
{
    const auto it = pool.find(params.source.path.string());
    if (it == pool.end())
        return false;
    params.source.path = it->second.path;
    params.source.name = it->second.name;
    if (const auto& settings = it->second.settings)
    {
        params.source.startSeconds = settings->startSeconds;
        params.source.fit = settings->fit;
        params.speed = settings->speed;
    }
    return true;
}

} // namespace

auto ParseClassicScene(const json& object, const std::string& path, std::vector<Issue>& issues) -> ClassicScene
{
    ClassicScene classic;
    std::vector<std::optional<VideoLook>> entryLooks;
    if (auto preset = object.find("preset"); preset != object.end() && preset->is_object())
    {
        std::string presetPath;
        ReadField(*preset, "path", presetPath, path + "/preset", issues);
        classic.presetPath = presetPath;
    }
    if (auto playlist = object.find("playlist"); playlist != object.end() && playlist->is_object())
        entryLooks = ParsePresetPlaylist(*playlist, path + "/playlist", classic.playlist, issues);
    if (auto video = object.find("video"); video != object.end() && video->is_object())
        ParseSceneVideo(*video, path + "/video", classic.video, issues);
    for (const auto& look : entryLooks)
        classic.playlist.looks.push_back(look.value_or(classic.video.look));
    return classic;
}

auto ParseVideoPool(const json& root, int version, std::vector<Issue>& issues) -> VideoPool
{
    VideoPool pool;
    const auto videos = root.find("videos");
    if (videos == root.end() || !videos->is_array())
        return pool;
    for (size_t i = 0; i < videos->size(); ++i)
    {
        const std::string videoPath = "/videos/" + std::to_string(i);
        if (!(*videos)[i].is_object())
        {
            issues.push_back(JsonError(videoPath, "video must be an object"));
            continue;
        }
        PoolVideo video;
        std::string id;
        std::string filePath;
        ReadField((*videos)[i], "id", id, videoPath, issues);
        ReadField((*videos)[i], "name", video.name, videoPath, issues);
        ReadField((*videos)[i], "path", filePath, videoPath, issues);
        video.path = filePath;
        if (version < 5)
            video.settings = ParsePoolSettings((*videos)[i], videoPath, issues);
        if (!filePath.empty())
            pool.emplace(id, std::move(video)); // the first of a repeated id, as before
    }
    return pool;
}

void ConvertClassicScenesToGraphs(Performance& performance, const std::vector<ClassicScene>& classics, const std::vector<std::string>& paths,
                                  std::vector<Issue>& issues)
{
    for (size_t i = 0; i < performance.scenes.size(); ++i)
    {
        const auto& video = classics[i].video;
        if (video.enabled && video.source.type == VideoSourceType::Syphon && video.playlist.enabled && !video.playlist.videos.empty())
            issues.push_back(JsonWarning(paths[i] + "/video/playlist", "a video playlist only works with video files, so it was left out of this Syphon scene"));
        performance.scenes[i].graph = GraphFromClassic(classics[i]);
    }
}

void MovePoolVideosIntoNodes(Performance& performance, const VideoPool& pool, const std::vector<std::string>& paths, std::vector<Issue>& issues)
{
    for (size_t i = 0; i < performance.scenes.size(); ++i)
    {
        for (auto& node : performance.scenes[i].graph.nodes)
        {
            if (node.type != NodeType::VideoSource)
                continue;
            auto& params = ParamsOf<VideoSourceParams>(node);
            if (params.source.type != VideoSourceType::File || params.source.path.empty() || MovePoolVideoIntoNode(params, pool))
                continue;
            issues.push_back(JsonWarning(paths[i] + "/graph", "node \"" + node.id + "\": video \"" + params.source.path.string() +
                                                                  "\" isn't in the show's videos, so it has no video now"));
            params.source.path.clear();
        }
    }
}

void WireUpAudioInScenes(Performance& performance)
{
    for (auto& scene : performance.scenes)
        WireUpAudio(scene.graph); // every preset heard the input: now the wire shows it
}

} // namespace gv::model
