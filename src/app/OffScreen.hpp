#pragma once

// Draws with Dear ImGui where nobody sees it, only to know how big it is.

#include <imgui.h>

#include <functional>

namespace gv::app {

/// How much room what `draw` draws takes. Nothing in it can be used, and what's drawn next goes
/// where it would have gone. Only inside a window.
auto MeasureOffScreen(const std::function<void()>& draw) -> ImVec2;

} // namespace gv::app
