#pragma once

// Converts Milkdrop presets for the web player inside Zebra, with nothing installed: runs the web
// player's own converter (web/scripts/milk-to-json.mjs, bundled as zebra-converter.js by the app
// build) in JavaScriptCore, the system's JavaScript engine. Used by Export Scene for Web.

#include "model/WebExportFolder.hpp"

#include <filesystem>

namespace gv::io {

/// The name of the converter bundle, beside the player in paths::ResourcesDir()/web/.
inline constexpr const char* kWebPresetConverterName = "zebra-converter.js";

/// A converter that runs the bundle at `script`. It loads the bundle once, on the first preset,
/// and keeps it for the presets after. Use it on one thread at a time. If the bundle can't be
/// loaded, every conversion fails and says why.
auto MakeWebPresetConverter(const std::filesystem::path& script) -> model::ConvertPreset;

} // namespace gv::io
