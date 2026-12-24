// Which font files the editor draws with: theme.json's, else the bundled Fira Mono, else Helvetica.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace gv::app {

/// Where Fira Mono sits under the app's resources folder (see src/CMakeLists.txt).
inline constexpr const char* kBundledFont = "fonts/FiraMono-Regular.ttf";

/// On every Mac, for when neither the theme's font nor the bundled one will load.
inline constexpr const char* kLastResortFont = "/System/Library/Fonts/Helvetica.ttc";

/// On every Mac: draws the symbols the chosen font hasn't got (such as the preset stepping arrows).
inline constexpr const char* kSymbolFont = "/System/Library/Fonts/Menlo.ttc";

/// The files to try for the editor's font, best first. An empty `themePath` asks for the bundled one.
inline auto ListFontCandidates(const std::string& themePath, const std::filesystem::path& resources)
    -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> files;
    if (!themePath.empty())
        files.emplace_back(themePath);

    files.push_back(resources / kBundledFont);
    files.emplace_back(kLastResortFont);
    return files;
}

} // namespace gv::app
