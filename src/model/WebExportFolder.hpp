#pragma once

// What makes a web export folder ready to upload as it is, beside scene.json and the media: each
// preset converted for the browser, the player script and embed.html with the lines to paste.
// WriteWebExport (WebExport.hpp) calls FinishWebFolder; the app supplies the converter.

#include "model/WebImage.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace gv::model {

struct WebExportPlan;

/// A Milkdrop preset converted for the web player: its JSON, or why it couldn't be converted.
struct PresetConversion {
    std::string json;    //!< The player's JSON for the preset; empty if it failed.
    std::string failure; //!< Why it failed, in a sentence; empty if it worked.
};

/// Converts a .milk file's text for the web player.
using ConvertPreset = std::function<PresetConversion(const std::string& milkText)>;

/// What writing an export needs from outside the model.
struct WebExportTools {
    ConvertPreset convertPreset;        //!< Unset: presets aren't converted (says so).
    WriteImageForWeb writeImage;        //!< Unset: pictures are copied as they are.
    std::filesystem::path playerScript; //!< zebra-player.js, as the app build makes it.
};

/// The name the player script has in every export folder.
inline constexpr const char* kWebPlayerScriptName = "zebra-player.js";

/// Each .milk file `plan` copies, by its path in the folder ("media/presets/clock.milk").
auto ListPresetsToConvert(const WebExportPlan& plan) -> std::vector<std::string>;

/// Where a preset's JSON goes: beside its .milk, with the extension changed.
auto PresetJsonPath(const std::string& milkPath) -> std::string;

/// The two lines that show an export folder named `folderName` on a page next to it.
auto MakeEmbedSnippet(const std::string& folderName) -> std::string;

/// embed.html: the lines to paste and a preview of the scene, played from the folder itself.
auto MakeEmbedPage(const std::string& sceneName, const std::string& folderName) -> std::string;

/// Converts the plan's presets, copies the player in and writes embed.html into `folder`, which
/// already holds the media. Carries on past failures; returns one sentence per failure.
auto FinishWebFolder(const WebExportPlan& plan,
                     const std::filesystem::path& folder,
                     const WebExportTools& tools) -> std::vector<std::string>;

} // namespace gv::model
