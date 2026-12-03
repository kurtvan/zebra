#pragma once

#include "library/PresetStepping.hpp"

#include <imgui.h>

#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace gv::app {

// Colours and small widgets shared by the editor panels and the node canvas.

inline const ImVec4 kAccent{0.29f, 0.72f, 0.70f, 1.f};
inline const ImVec4 kGreen{0.36f, 0.82f, 0.48f, 1.f};
inline const ImVec4 kAmber{0.96f, 0.72f, 0.30f, 1.f};
inline const ImVec4 kRed{0.96f, 0.42f, 0.42f, 1.f};
inline const ImVec4 kDim{0.58f, 0.60f, 0.64f, 1.f};

inline constexpr const char* kPresetDragPayload = "GV_PRESET"; //!< Payload: a preset's absolute path (NUL-terminated).
inline constexpr const char* kVideoDragPayload = "GV_VIDEO";   //!< Payload: a video file's absolute path (NUL-terminated).
inline constexpr const char* kShaderDragPayload = "GV_SHADER"; //!< Payload: an ISF shader's absolute path (NUL-terminated).
inline constexpr const char* kSceneDragPayload = "GV_SCENE";   //!< Payload: a scene's index (int), from the Scenes list.
/// The Library's drag payloads, one per media type: where each type can be dropped differs.
inline constexpr const char* kMediaDragPayloads[] = {kPresetDragPayload, kVideoDragPayload, kShaderDragPayload};

inline const std::vector<std::string> kVideoExtensions = {"mp4", "mov", "m4v"};

auto Lower(std::string text) -> std::string;
auto IsVideoFile(const std::filesystem::path& file) -> bool;

/// A small star toggle drawn with the draw list (the UI font has no star glyph).
auto StarButton(const char* id, bool on, float size = 15.f) -> bool;

/// Starts dragging a preset (to drop it on a scene, the preview or the node canvas).
void PresetDragSource(const std::filesystem::path& preset, const std::string& label);
/// Starts dragging a library file of media type `type` (a library::MediaType id).
void MediaDragSource(const std::string& type, const std::filesystem::path& file, const std::string& label);

/// A preset's picture (GL texture `texture`) from `min` to `max`, or `placeholder` centred in `colour` while
/// there's none; outlined in `outline` unless that's 0.
void PresetPicture(ImDrawList* draw, ImVec2 min, ImVec2 max, unsigned int texture, const char* placeholder, ImVec4 colour, ImU32 outline = 0);

/// Rows `first` to `first + count` of the folder tree (library::FolderRows), `width` wide. Clicking one chooses
/// that folder: returns true and sets `category` and `subcategory`. `afterRow` runs after each row's item (for
/// its tooltip). The preset node's browser uses it.
auto FolderTree(std::span<const library::FolderRow> rows, int first, int count, float width, std::string& category, std::string& subcategory,
                const std::function<void(const library::FolderRow&)>& afterRow = {}) -> bool;

/// A list's first row shown, `position`, after scrolling `wheel` steps (up positive), kept so `visible` of its
/// `rows` rows fill the view.
auto ScrollRows(float position, float wheel, int rows, int visible) -> float;

/// A one-line help marker.
void Hint(const char* text);

} // namespace gv::app
