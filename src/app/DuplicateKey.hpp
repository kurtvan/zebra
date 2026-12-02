#pragma once

namespace gv::app {

/// The panel with keyboard focus, as far as Cmd+D cares.
enum class KeyFocus
{
    Other,
    SceneList,
    NodeCanvas
};

/// What Cmd+D duplicates.
enum class DuplicateTarget
{
    None,
    Scene, //!< The selected scene.
    Nodes  //!< The selected nodes.
};

/// Cmd+D duplicates what has focus: the selected nodes in the node canvas, the selected scene in the scene
/// list, and nothing elsewhere or while typing. Shift+Cmd+D is the Scene menu's Duplicate Scene, from anywhere,
/// so it's not Cmd+D here. `command` is Cmd (or Ctrl, which ImGui may report for it).
constexpr auto RouteDuplicateKey(KeyFocus focus, bool command, bool shift, bool alt, bool typing) -> DuplicateTarget
{
    if (!command || shift || alt || typing)
        return DuplicateTarget::None;
    switch (focus)
    {
    case KeyFocus::SceneList:
        return DuplicateTarget::Scene;
    case KeyFocus::NodeCanvas:
        return DuplicateTarget::Nodes;
    case KeyFocus::Other:
        break;
    }
    return DuplicateTarget::None;
}

} // namespace gv::app
