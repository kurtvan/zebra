#pragma once

// Show files in older formats (1-6), brought up to the current one while they load: the fields only older files have,
// and one step per change of format. ParsePerformance (PerformanceJson.cpp) calls each step for the versions it needs.
// The format history is on kCurrentFormatVersion (Performance.hpp).

#include "model/LegacyScene.hpp"
#include "model/Performance.hpp"
#include "model/PerformanceJson.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gv::model {

/// Formats 1-2: a scene's preset, preset playlist and video, read from the scene's object. Playlist entries without a
/// look of their own take the scene video's.
auto ParseClassicScene(const nlohmann::json& object, const std::string& path, std::vector<Issue>& issues) -> ClassicScene;

/// How a pool video played, in format 4 and earlier: now each video source node's own.
struct PoolSettings
{
    double startSeconds{0.0};
    double speed{1.0};
    VideoFit fit{VideoFit::Fill};
};

/// A video in the show's pool (formats 2-6), which video source nodes named by id.
struct PoolVideo
{
    std::filesystem::path path;
    std::string name;                     //!< Given in the Videos panel; empty: the file name.
    std::optional<PoolSettings> settings; //!< Formats 2-4: how the video played.
};

/// The show's video pool by id.
using VideoPool = std::map<std::string, PoolVideo>;

/// Formats 2-6: reads the show's "videos" array. Videos without a file are left out; of a repeated id, the first counts.
/// From format 4 and earlier, each video's start, speed and fit too (a bad speed or start is an error, as it was).
auto ParseVideoPool(const nlohmann::json& root, int version, std::vector<Issue>& issues) -> VideoPool;

/// Format 1-2 to 3, scenes become node graphs: each scene's graph is made from its classic settings. `classics` and
/// `paths` (each scene's JSON path) run parallel to `performance.scenes`.
void ConvertClassicScenesToGraphs(Performance& performance, const std::vector<ClassicScene>& classics, const std::vector<std::string>& paths,
                                  std::vector<Issue>& issues);

/// Format 2-6 to 7, no video pool: each file video source node gets its pool video's file and name and, from format 4
/// and earlier (to 5), its start, speed and fit. Nodes with the same video get the same file and settings, so they
/// still share one player. A node whose video isn't in the pool is left with no video, with a warning.
void MovePoolVideosIntoNodes(Performance& performance, const VideoPool& pool, const std::vector<std::string>& paths, std::vector<Issue>& issues);

/// Format 1-3 to 4, presets hear only the audio wired to them: every preset heard the input, so each scene gets an
/// Audio In wired to its presets.
void WireUpAudioInScenes(Performance& performance);

} // namespace gv::model
