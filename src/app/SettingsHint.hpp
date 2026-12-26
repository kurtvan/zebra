// The line the Node settings pane shows in place of settings, when there isn't one node to show
// (GraphEditorSettings.cpp). Plain text, so it can be tested.
#pragma once

#include <cstddef>
#include <string>

namespace gv::app {

/// What to say with `selected` nodes selected and no settings to show.
inline auto DescribeSettingsSelection(std::size_t selected) -> std::string
{
    if (selected < 2)
        return "Select a node to see its settings here.";

    return std::to_string(selected) + " nodes are selected. Select one to see its settings.";
}

} // namespace gv::app
