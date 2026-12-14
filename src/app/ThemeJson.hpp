#pragma once

// theme.json: reading a Theme from its text, forgiving each bad key on its own, and writing one
// back with every key. Pure (no files, no ImGui context), so tests can try broken themes.

#include "app/Theme.hpp"

#include <string>
#include <vector>

namespace gv::app {

/// The theme in `text` (theme.json's contents): the default theme, with each key `text` sets
/// well. A key that's unknown or has a bad value adds a line to `problems` and changes nothing
/// else; text that isn't JSON at all gives the default theme and one problem.
auto ReadTheme(const std::string& text, std::vector<std::string>& problems) -> Theme;

/// `theme` as theme.json's text: every key, one per line, grouped as the user docs list them.
auto WriteTheme(const Theme& theme) -> std::string;

/// The index of ImGui's colour called `name` (ImGuiCol_...), or -1 if there's none.
auto ImGuiColourIndex(const std::string& name) -> int;

} // namespace gv::app
