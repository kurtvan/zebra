#pragma once

// Double-clicking a preset with nothing live: a new scene for it, taken live.

#include "model/Document.hpp"

#include <filesystem>
#include <utility>

namespace gv::app {

/// Adds a scene for `preset` after the last, as one undo step, and takes it live. Returns its index,
/// or -1 when the show is full. `Actions` is AppActions (a template so tests can stand in for it).
template<class Actions>
auto AddSceneAndGoLive(const model::Performance& show,
                       Actions& actions,
                       const std::filesystem::path& preset) -> int
{
    auto edited = show;
    const int last = static_cast<int>(edited.scenes.size()) - 1;
    const int index = model::AddScene(edited, last, preset);

    if (index < 0)
        return -1;

    actions.Edit(std::move(edited), "Add Scene");
    actions.EndEdit();
    actions.Trigger(index);

    return index;
}

} // namespace gv::app
