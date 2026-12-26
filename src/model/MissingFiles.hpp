#pragma once

// The files a scene draws from that aren't there: found by CheckFiles, kept in the scene
// (Scene::missingFiles) and its graph (Graph::missingFiles). The engine leaves them out of the
// picture and plays the rest.

#include "model/PerformanceJson.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace gv::model {

/// The file `node` draws from: a preset, a shader, an image or a video. Empty for any other node,
/// and with none chosen.
auto PictureFileOf(const Node& node) -> std::filesystem::path;

/// True if `node`'s file isn't there, by the last check.
auto IsFileMissing(const Graph& graph, const Node& node) -> bool;

/// True if `node`, or any node upstream of it, has a missing file. A Switcher upstream skips such
/// inputs itself, so it counts only when it has no other.
auto DrawsFromMissingFile(const Graph& graph, const std::string& node) -> bool;

/// Finds `scene`'s missing files and adds a warning about each to `issues`, for the scene at `path`.
void CheckSceneFiles(Scene& scene, const std::string& path, std::vector<Issue>& issues);

/// The missing files of all `scene`'s entries, each once.
auto MissingFilesOf(const Scene& scene) -> std::vector<std::filesystem::path>;

} // namespace gv::model
