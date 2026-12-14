#pragma once

// What ThumbnailService previews and how each kind of tile behaves. Pure, so it can be tested without GL.

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace gv::thumbnails {

/// How a tile is made.
enum class Preview
{
    Preset, //!< A projectM instance, re-rendered about once a second.
    Video,  //!< A poster frame from a moment in; plays while `playing`.
    Shader, //!< An ISF shader rendered live (filters over a built-in test picture).
};

/// A tile the browser or canvas wants a preview of.
struct Request
{
    std::string id;              //!< Library id.
    std::filesystem::path path;  //!< Absolute file.
    std::string version;         //!< Changes when the file changes (e.g. mtime + size); part of the cache key.
    Preview preview{Preview::Preset};
    bool playing{false}; //!< Videos and stills-only presets: play live (e.g. while hovered).
    bool stillOnly{
        false}; //!< Presets: show one picture, and run only while `playing` (the Library).
};

enum class TileState
{
    Loading, //!< No image yet.
    Cached,  //!< Showing the saved image while the live preview starts.
    Live,    //!< Rendered by a running instance (or a video's poster frame).
    Dark,    //!< Live, but nearly black after warming up (some presets start dark).
    Broken,  //!< The file failed to load, play or compile.
};

/// The preview a Library media type gets (by MediaType id), if any.
inline auto PreviewFor(std::string_view type) -> std::optional<Preview>
{
    if (type == "preset")
        return Preview::Preset;
    if (type == "video")
        return Preview::Video;
    if (type == "shader")
        return Preview::Shader;
    return std::nullopt;
}

/// The request for a Library tile: the item's id (its absolute path), MediaType id and file version. None if its
/// type has no preview or its file is missing. A hovered video or preset plays; other presets stay stills.
inline auto TileRequest(const std::string& id, std::string_view type, std::string version, bool missing, bool hovered) -> std::optional<Request>
{
    const auto preview = PreviewFor(type);
    if (!preview || missing)
        return std::nullopt;
    const bool playsOnHover = *preview == Preview::Video || *preview == Preview::Preset;
    const bool stillOnly = *preview == Preview::Preset;
    return Request{id, id, std::move(version), *preview, hovered && playsOnHover, stillOnly};
}

/// Whether a preset tile needs a running projectM instance: always on the canvas, but in the Library only
/// while it plays or to make its first picture (a cached picture needs none).
inline auto PresetNeedsInstance(bool stillOnly, bool playing, bool hasPicture) -> bool
{
    return !stillOnly || playing || !hasPicture;
}

/// How often a preset tile is redrawn: smoothly while it plays, otherwise about once a second.
inline auto PresetRefresh(bool playing) -> std::chrono::milliseconds
{
    return std::chrono::milliseconds(playing ? 33 : 1000);
}

/// Which of the first `tiles` tiles a scripted tour hovers `seconds` in, one a second.
inline auto TourTileIndex(double seconds, int tiles) -> int
{
    return tiles > 0 ? static_cast<int>(seconds) % tiles : 0;
}

/// Where a video's poster frame comes from: a moment in (a quarter of the way, at most 3 s), since many videos
/// start on black. 1 s when the length isn't known (a video shorter than that shows its first frame).
inline auto PosterSeconds(double durationSeconds) -> double
{
    return durationSeconds > 0.0 ? std::min(durationSeconds * 0.25, 3.0) : 1.0;
}

/// The words a tile shows instead of a picture.
inline auto Placeholder(Preview preview, TileState state) -> const char*
{
    if (state != TileState::Broken)
        return "...";
    switch (preview)
    {
        case Preview::Preset: return "can't load";
        case Preview::Video: return "can't play";
        case Preview::Shader: return "won't compile";
    }
    return "can't load";
}

/// How often a shader tile is redrawn, given how long its last frame took: often when cheap, once a second when
/// it's costly, and never again (it keeps its last picture) when it's too slow for a preview.
inline auto ShaderRefresh(double frameMs) -> std::optional<std::chrono::milliseconds>
{
    if (frameMs >= 40.0)
        return std::nullopt;
    return std::chrono::milliseconds(frameMs >= 5.0 ? 1000 : 100);
}

} // namespace gv::thumbnails
