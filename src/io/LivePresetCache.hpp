#pragma once

// The live web preview's converted presets: a preset takes a second to convert, and every page and
// every rebuild of the scene asks for it again. LivePreviewServer.cpp keeps one.

#include "model/WebExportFolder.hpp"

#include <filesystem>
#include <map>
#include <mutex>

namespace gv::io {

/// Presets converted for the browser, each once per version of its file (by path and modification
/// time). Safe from several threads: they convert one at a time, as the converter needs.
class LivePresetCache
{
public:
    explicit LivePresetCache(model::ConvertPreset convert);

    auto Convert(const std::filesystem::path& milkFile) -> model::PresetConversion;

private:
    struct Converted {
        std::filesystem::file_time_type modified;
        model::PresetConversion conversion;
    };

    model::ConvertPreset m_convert;
    std::mutex m_mutex;
    std::map<std::filesystem::path, Converted> m_converted;
};

} // namespace gv::io
