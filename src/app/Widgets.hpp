#pragma once

#include "app/Help.hpp"
#include "app/Theme.hpp"
#include "library/PresetStepping.hpp"

#include <imgui.h>

#include <initializer_list>

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gv::app {

// Colours and small widgets shared by the editor panels and the node canvas.

// The theme's most used colours by their old names. They follow the theme as it changes.
inline const ImVec4& kAccent = CurrentTheme().accent;
inline const ImVec4& kGreen = CurrentTheme().ok;
inline const ImVec4& kAmber = CurrentTheme().warning;
inline const ImVec4& kRed = CurrentTheme().error;
inline const ImVec4& kDim = CurrentTheme().dimText;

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

/// Starts dragging a preset (to drop it on a scene or the node canvas).
void PresetDragSource(const std::filesystem::path& preset, const std::string& label);
/// Starts dragging a library file of media type `type` (a library::MediaType id).
void MediaDragSource(const std::string& type, const std::filesystem::path& file, const std::string& label);

/// A preset's picture (GL texture `texture`) from `min` to `max`, or `placeholder` centred in `colour` while
/// there's none; outlined in `outline` unless that's 0.
void PresetPicture(ImDrawList* draw, ImVec2 min, ImVec2 max, unsigned int texture, const char* placeholder, ImVec4 colour, ImU32 outline = 0);

/// Rows `first` to `first + count` of the folder tree (library::FolderRows, and a Favourites row), `width`
/// wide, with the row matching `chosen` selected. Returns the other row that was clicked, if any. `afterRow`
/// runs after each row's item (for its tooltip). The preset node's browser uses it.
auto FolderTree(std::span<const library::FolderRow> rows,
                int first,
                int count,
                float width,
                const library::FolderRow& chosen,
                const std::function<void(const library::FolderRow&)>& afterRow = {})
    -> std::optional<library::FolderRow>;

/// A list's first row shown, `position`, after scrolling `wheel` steps (up positive), kept so `visible` of its
/// `rows` rows fill the view.
auto ScrollRows(float position, float wheel, int rows, int visible) -> float;

/// A button that looks like a combo (combos can't open inside the zoomed canvas), `label` then a
/// "v". Returns whether it was pressed.
auto ChoiceButton(const char* id, const std::string& label, float width) -> bool;

/// Keeps a checkbox labelled `label` on the last item's line if it fits there, else it starts the
/// next line, rather than being cut off at the panel's edge.
void SameLineIfCheckboxFits(const char* label);

/// Dim printf-style text that wraps at the panel's edge.
void DimTextWrapped(const char* format, ...) IM_FMTARGS(1);

/// A line of help, dim, after the last item, where all of it fits. Option help says the same and more.
void HelpLine(const char* text);

/// A drop-down of `names`, where each option explains itself with its own `help`, and the list itself
/// with `listHelp`. True when `chosen` changes.
auto ChooseFromList(const char* label,
                    int& chosen,
                    std::span<const char* const> names,
                    std::span<const HelpText> help,
                    const HelpText& listHelp) -> bool;

/// A quiet checkerboard, which shows through a picture's transparent parts, in squares `square` wide.
void DrawCheckerboard(ImDrawList* draw, ImVec2 min, ImVec2 max, float square = 8.f);

/// The header row of the table being drawn, with help for each column in turn.
void DrawTableHeaders(std::initializer_list<HelpText> help);

} // namespace gv::app
